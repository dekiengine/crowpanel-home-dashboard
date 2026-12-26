#include "SmartHome.h"

#include "CameraComponent.h"
#include "DekiInput.h"
#include "common/CeramicComponent.h"
#include "common/Parts.h"
#include "common/Store.h"
#include "ha/Places.h"
#include "ha/HomeStore.h"
#include "ha/HomeSync.h"
#include "ha/Words.h"

#include <deki/assets/AssetManager.h>
#include <deki/Scene.h>
#include <deki/Time.h>

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <utility>

using namespace Home;

namespace
{
constexpr const char* kArtFile = "art.json";
constexpr const char* kScreenFile = "screen.json";
constexpr const char* kColourFile = "colours.json";
// There once the guide to changing the panel was read
constexpr const char* kGuideFile = "edit-guide.txt";
// The ceramic that was painted, to have it ready after the next start
constexpr const char* kPiecesFile = "ceramic.bin";
// Nobody is at the panel, and will not see it stand still while it is written
constexpr float kAwaySeconds = 45.0f;
// assets/scenes/home.scene
constexpr const char* kScene = "d37a380b-71d5-3484-6194-6f6ff0beb651";

// Somebody who leaves it like that finds the panel as it was
constexpr float kEditSeconds = 120.0f;

// Where the panel was before it started anew with what somebody changed
struct Return
{
    bool editing = false;
    // It is their first look at their home
    bool isNew = false;
    int page = 0;
    // The one they were in
    int room = -1;
};
std::optional<Return> s_Return;

RoomBoard::View ViewOf(MenuPage::Kind kind)
{
    switch (kind)
    {
        case MenuPage::Kind::Lights: return RoomBoard::View::Lights;
        case MenuPage::Kind::Heating: return RoomBoard::View::Heating;
        case MenuPage::Kind::Blinds: return RoomBoard::View::Blinds;
        case MenuPage::Kind::Plugs: return RoomBoard::View::Others;
        case MenuPage::Kind::Security: return RoomBoard::View::Security;
        case MenuPage::Kind::Media: return RoomBoard::View::Media;
        case MenuPage::Kind::Own: return RoomBoard::View::Own;
        case MenuPage::Kind::Home: return RoomBoard::View::Home;
        default: return RoomBoard::View::Rooms;
    }
}
}

// ---------------------------------------------------------------------------
// Start and end

Home::HomeLink& SmartHome::Link()
{
    static HomeLink link;
    return link;
}

SmartHome::~SmartHome()
{
    if (m_Listener)
    {
        DekiInput::DekiInput::UnregisterEventCallback(m_Listener);
    }
    // Only when the screen starts anew for another setup does the link go on
    if (!s_Return)
    {
        m_Link.Stop();
    }
#ifndef DEKI_EDITOR
    // Each scroll reads the scene of its rows anew when the screen starts, and
    // the engine keeps them all: a fifth of a megabyte at every change of the
    // setup. The scene on screen is not among them. In the editor its panels'
    // own scenes are.
    if (auto* assets = Deki::AssetManager::Get())
    {
        assets->ClearCache(Deki::Scene::kAssetTypeName);
    }
#endif
}

void SmartHome::Start()
{
    PrepareCameraMemory();
    m_Clock.Start();
    m_Setup = HomeStore::Load();
    m_HasHome = m_Setup.Configured();
    ReadArt();
    Wire();
    m_Listener = DekiInput::DekiInput::RegisterEventCallback([this](const DekiInput::InputEvent& e) { OnInput(e); });
    if (m_HasHome)
    {
        m_Link.Change(m_Setup);
        m_Photos.Start(m_Link, m_Gallery, m_Setup);
        m_Watch.Start(m_Link, m_Setup, { .save = [this](const HomeSetup& setup) { return ChangeSetup(setup); } });
        m_Live.SetWaiting(m_Watch.Waiting().size());
        const Return back = std::exchange(s_Return, std::nullopt).value_or(Return{});
        ShowPage(std::clamp(back.page, 0, static_cast<int>(m_Menu.Size()) - 1));
        if (back.room >= 0 && back.room < m_House.Count())
        {
            m_Room = back.room;
            ShowBoard();
        }
        SetEditing(back.editing);
        if (back.isNew)
        {
            m_Edit.ShowTip();
        }
    }
    else
    {
        // The home was let go: nothing of it is asked any more
        m_Link.Stop();
    }
    m_WifiPage.Start();
    m_Header.Update(0.0f, m_Clock, m_WifiPage);
}

void SmartHome::Wire()
{
    const Parts parts(GetOwner()->GetOwnerScene(), m_Gate,
                      [this](Deki2D::ButtonComponent* button, Deki2D::ShapeComponent* shape)
                      { m_Touch.AddPress(button, shape); });

    m_Art.Wire(parts);
    m_Header.Wire(parts, m_HasHome,
                  { .wifiChip = [this] { m_Pages.ShowWifi(!m_Pages.WifiWanted()); },
                    .settings = [this] { m_SetupPage.Open(SetupPage::At::Settings); },
                    .bell = [this] { m_SetupPage.Open(SetupPage::At::Notices); },
                    .notice =
                        [this]
                    {
                        if (m_Live.Warned().GoesOn())
                        {
                            m_Live.Warned().ShowAgain();
                            return;
                        }
                        m_SetupPage.Open(SetupPage::At::New);
                    },
                    .weather = [this] { m_WeatherPage.Open(m_Live.WeatherId()); } });
    m_WeatherPage.Wire(parts, m_Art, m_Link);
    m_WarningPage.Wire(parts, [this] { m_Live.Warned().See(); });
    WireEdit(parts);
    m_Pages.Wire(parts, m_HasHome, [this] { m_WifiPage.Opened(); });
    m_WifiPage.Wire(parts);
    m_Touch.Wire(parts);
    m_Camera = parts.Get<DekiRendering::CameraComponent>("Camera");
    m_ArtScreen.Wire(parts, m_Gallery);
    m_SetupPage.Wire(parts, m_Art, m_Touch, m_Link, m_Setup, m_Gallery, m_ArtSettings, m_Photos, m_ScreenSettings,
                     m_Colours,
                     { .save =
                           [this](const HomeSetup& setup)
                       {
                           // What somebody took off in Edit stays off
                           HomeSetup next = setup;
                           if (m_Setup.follows && next.server == m_Setup.server)
                           {
                               KeepHidden(m_Setup, next);
                               JoinPages(m_Setup, next);
                           }
                           m_Watch.LookAgain();
                           return ChangeSetup(next);
                       },
                       .show =
                           [this](bool show)
                       {
                           m_Pages.ShowSetup(show);
                           KeepArt();
                       },
                       .wifi = [this] { m_Pages.OpenWifi([this] { m_SetupPage.Open(SetupPage::At::Connection); }); },
                       .guide = [this] { m_Edit.ReadGuide(); },
                       .waiting = [this]() -> const std::vector<std::string>& { return m_Watch.Waiting(); },
                       .seen =
                           [this]
                       {
                           m_Watch.Forget();
                           m_Live.SetWaiting(0);
                       },
                       .rests = [this] { return m_Live.Rests(); },
                       .warnings = [this] { return m_Live.Warned().Ongoing(); },
                       .warn = [this] { m_Live.Warned().ShowAgain(); },
                       .reset = [this](const HomeSetup& setup) { return Reset(setup); },
                       .art = [this] { m_ArtScreen.ShowNow(); },
                       .dark = [this] { m_DarkNow = true; },
                       .colours = [this] { ShowColours(); } });
    m_HasHome ? WireHome(parts) : WireWelcome(parts);
}

void SmartHome::WireWelcome(const Parts& parts)
{
    m_Header.HideWeather();
    m_Welcome.Wire(parts, [this] { m_Pages.ShowWifi(true); }, [this] { m_SetupPage.Open(SetupPage::At::Main); });
}

void SmartHome::WireHome(const Parts& parts)
{
    m_Scenes.Wire(parts, [this](int button) { m_Live.RunScene(button); });
    m_InspectorCard = parts.Find("Group inspector");
    m_SceneButtons = parts.Find("Group scenes");
    // Before the scenes are put on their buttons
    m_SceneKeeper.Wire(parts, m_Scenes, m_Live, m_Setup,
                       [this](bool open)
                       {
                           // It is beside the rooms, which make room for it
                           SetShown(m_InspectorCard, !open);
                           ShowBoard();
                       });
    m_Live.Start(parts, { .house = m_House, .scenes = m_Scenes, .header = m_Header, .art = m_Art, .touch = m_Touch, .gate = m_Gate },
                 m_Link, m_Setup,
                 { .ask = [this](LiveLocks::Pad::Ask ask) { m_SetupPage.AskLockCode(std::move(ask)); },
                   .again = [this](std::string_view why) { m_SetupPage.CodeWrong(why); },
                   .done = [this] { m_SetupPage.CodeRight(); } },
                 [this](int room) { m_Board.ShowStatus(room); });
    m_Side.Wire(parts, m_Art, m_Touch);
    WireBoard(parts);
}

// The tiles, and the menu of what they show. The rooms are there.
void SmartHome::WireBoard(const Parts& parts)
{
    m_Live.OnTiles(
        [this]
        {
            m_Board.RefreshThings();
            m_Side.Refresh();
        });
    m_Live.OnMoved([this] { m_Side.Renew(); });
    m_Board.Wire(
        parts, { .house = m_House, .setup = m_Setup, .things = m_Live.Tiles(), .art = m_Art, .faces = m_Live.Faces() },
        m_Touch,
        { .shows = [this](std::vector<Spot> spots) { m_Live.ShowTiles(std::move(spots)); },
          .enter =
              [this](int room, const std::string& device)
          {
              m_Room = room;
              ShowBoard();
              if (!device.empty())
              {
                  m_Board.PickDevice(device);
              }
          },
          .back =
              [this]
          {
              m_Room = -1;
              ShowBoard();
          },
          .light =
              [this](int room)
          {
              if (m_House[room].lightKnown)
              {
                  m_Live.SwitchLights(room, !m_House[room].on);
              }
          },
          .tap = [this](int tile) { m_Live.TapTile(tile); },
          .watch = [this](int tile) { m_Side.Watch(tile); },
          .weather = [this] { m_WeatherPage.Open(m_Live.WeatherId()); },
          .picked = [this](int tile) { m_Side.Inspect(tile); },
          .lightsOff =
              [this](const std::vector<int>& rooms)
          {
              for (const int room : rooms)
              {
                  if (m_House[room].on)
                  {
                      m_Live.SwitchLights(room, false);
                  }
              }
          },
          .blinds = [this](bool open) { m_Live.MoveBlinds(open); },
          .edit = [this](const RoomBoard::Edited& edited) { EditTile(edited); },
          // Not with the guide over the tile that is held
          .hold = [this] { SetEditing(true, false); },
          .arrange = [this](const std::vector<RoomBoard::Placed>& tiles) { Arrange(tiles); } });
    m_Menu.Build();
    m_Rail.Wire(parts, m_Art, m_Touch, m_Menu.Pages(),
                { .picked = [this](int page) { ShowPage(page); },
                  .edit =
                      [this](int page)
                  {
                      // The rooms have their own settings
                      if (m_Menu[page].kind == MenuPage::Kind::Rooms)
                      {
                          m_SetupPage.Open(SetupPage::At::Rooms);
                          return;
                      }
                      m_SetupPage.Open({ .at = SetupPage::At::Page, .page = m_Menu[page] });
                  },
                  .add = [this] { m_SetupPage.Open(SetupPage::At::NewPage); },
                  .hold =
                      [this](int page)
                  {
                      // The page whose button it is, to be changed
                      if (page >= 0 && page != m_Page)
                      {
                          ShowPage(page);
                      }
                      SetEditing(true);
                  } });
}

void SmartHome::ReadArt()
{
    // Until there is a home the panel shows how to get there
    const ArtSettings usual{ .on = m_HasHome };
    const std::string text = Store::Read(kArtFile);
    m_ArtSettings = ArtFromJson(JsonView::Parse(text), usual);
    m_KeptArt = m_ArtSettings;
    // What to do at night was set with the art once
    const ScreenSettings before{ .night = ScreenFromJson(JsonView::Parse(text), {}).night };
    const std::string screen = Store::Read(kScreenFile);
    m_ScreenSettings = ScreenFromJson(JsonView::Parse(screen), before);
    m_KeptScreen = screen.empty() ? ScreenSettings{} : m_ScreenSettings;
    m_Colours = ThemeFromJson(JsonView::Parse(Store::Read(kColourFile)), {});
    m_KeptColours = m_Colours;
    StartLook(GetOwner()->GetOwnerScene(), PaletteOf(m_Colours));
    CeramicComponent::Remember(Store::Read(kPiecesFile));
}

void SmartHome::KeepArt()
{
    if (m_ScreenSettings != m_KeptScreen && Store::Write(kScreenFile, ToJson(m_ScreenSettings)))
    {
        m_KeptScreen = m_ScreenSettings;
    }
    if (m_ArtSettings != m_KeptArt && Store::Write(kArtFile, ToJson(m_ArtSettings)))
    {
        m_KeptArt = m_ArtSettings;
    }
    if (m_Colours != m_KeptColours && Store::Write(kColourFile, ToJson(m_Colours)))
    {
        m_KeptColours = m_Colours;
    }
}

// All of the panel, as it is, in the colours that are picked.
void SmartHome::ShowColours()
{
    ChangeLook(GetOwner()->GetOwnerScene(), PaletteOf(m_Colours));
    CeramicComponent::ForgetLearned();
    if (m_HasHome)
    {
        m_Board.Recolour();
    }
}

bool SmartHome::ChangeSetup(const HomeSetup& setup)
{
    const bool kept = setup.Configured() ? HomeStore::Save(setup) : HomeStore::Forget();
    if (kept)
    {
        m_Refresh = m_HasHome && SameTop(m_Setup, setup);
        if (!m_Refresh)
        {
            // Once the page is away
            m_RestartIn = 0.4f;
            s_Return = Return{ .editing = m_Edit.On(), .isNew = !m_HasHome, .page = m_Page, .room = m_Room };
        }
    }
    return kept;
}

// `setup`: the one the panel comes with. The art and the screen are kept when
// the setup page closes.
bool SmartHome::Reset(const HomeSetup& setup)
{
    // The one they are on may be gone
    ShowPage(0);
    if (!ChangeSetup(setup))
    {
        return false;
    }
    m_ArtSettings = ArtSettings{ .on = true };
    m_ScreenSettings = ScreenSettings{};
    m_Colours = ThemeChoice{};
    ShowColours();
    m_Watch.Forget();
    m_Live.SetWaiting(0);
    m_Watch.LookAgain();
    return true;
}

// The rooms, the menu and the devices as they are kept now, under the screen
// as it is: at the same page, in the same room.
void SmartHome::Refresh()
{
    const MenuPage page = m_Menu[m_Page];
    const RoomPlan room = m_Room >= 0 ? m_Setup.rooms[static_cast<size_t>(m_Room)] : RoomPlan{};
    const std::vector<MenuPage> before = m_Menu.Pages();
    m_Setup = HomeStore::Load();
    m_Live.Change(m_Setup);
    m_Menu.Build();
    const std::vector<MenuPage>& pages = m_Menu.Pages();
    auto at =
        std::ranges::find_if(pages, [&](const MenuPage& p) { return p.kind == page.kind && p.name == page.name; });
    // One of a kind that somebody just made their own, or gave a name
    m_Page = at != pages.end() ? static_cast<int>(at - pages.begin())
                               : std::clamp(m_Page, 0, static_cast<int>(pages.size()) - 1);
    if (m_Edit.On() && pages.size() > before.size())
    {
        // One somebody just made: they want to see it
        const auto made =
            std::ranges::find_if(pages,
                                 [&](const MenuPage& p)
                                 {
                                     return std::ranges::none_of(before, [&](const MenuPage& b)
                                                                 { return b.kind == p.kind && b.name == p.name; });
                                 });
        if (made != pages.end())
        {
            m_Page = static_cast<int>(made - pages.begin());
            m_Room = -1;
        }
    }
    if (m_Room >= 0)
    {
        const auto same =
            std::ranges::find_if(m_Setup.rooms, [&](const RoomPlan& r)
                                 { return room.area.empty() ? r.name == room.name : r.area == room.area; });
        m_Room = same != m_Setup.rooms.end() ? static_cast<int>(same - m_Setup.rooms.begin()) : -1;
    }
    m_Rail.SetMenu(pages, m_Page);
    m_Board.Reload();
    m_Link.Refresh(m_Setup);
    ShowBoard();
}

// ---------------------------------------------------------------------------
// Touch

bool SmartHome::TilesFree() const
{
    return m_HasHome && !m_SetupPage.IsOpen() && !m_Pages.SetupWanted() && !m_Pages.WifiWanted() &&
           !m_ArtScreen.IsUp() && !m_ArtScreen.IsDark() && !m_Edit.Guiding() && !m_WeatherPage.IsOpen() &&
           !m_WarningPage.IsOpen() && !m_SceneKeeper.IsOpen() && !m_Side.LiesOver();
}

// Any touch (or click, or key) wakes the panel, and a touch ripples where it
// lands. The tiles see where it goes from there.
void SmartHome::OnInput(const DekiInput::InputEvent& event)
{
    using Type = DekiInput::InputEventType;
    const bool pointer = event.type == Type::TouchDown || event.type == Type::MouseButtonDown;
    const bool moves = event.type == Type::TouchMove || event.type == Type::MouseMove;
    const bool lifts = event.type == Type::TouchUp || event.type == Type::MouseButtonUp;
    m_Touching = pointer || (m_Touching && !lifts);
    if (lifts)
    {
        m_Board.TouchUp();
        m_Rail.TouchUp();
        return;
    }
    if (moves && !m_Board.Holding() && !m_Rail.Waiting())
    {
        return;
    }
    if (!pointer && !moves && event.type != Type::KeyDown)
    {
        return;
    }
    const bool free = TilesFree();
    m_Idle = 0.0f;
    m_DarkNow = false;
    m_ArtScreen.Touched();
    if ((pointer || moves) && m_Camera)
    {
        const Deki::Engine& engine = Deki::Engine::GetInstance();
        Point at;
        m_Camera->ScreenToWorld(static_cast<float>(event.x), static_cast<float>(event.y), engine.GetScreenWidth(),
                                engine.GetScreenHeight(), at.x, at.y);
        if (moves)
        {
            if (m_Board.Holding())
            {
                m_Board.TouchMove(at);
            }
            if (m_Rail.Waiting())
            {
                m_Rail.TouchMove(at);
            }
            return;
        }
        m_Touch.Ripple(at);
        if (free)
        {
            m_Board.TouchDown(at);
            m_Rail.TouchDown(at);
        }
    }
}

// ---------------------------------------------------------------------------
// What a touch does

void SmartHome::ShowPage(int page)
{
    // Its tiles settle in from below when it is further down the menu than
    // the page shown, and from above when it is further up
    const int from = page < m_Page ? -1 : 1;
    m_Page = page;
    m_Room = -1;
    m_SceneKeeper.Close();
    m_Rail.Show(page);
    m_Board.SettleIn(from);
    ShowBoard();
}

void SmartHome::ShowBoard()
{
    using View = RoomBoard::View;
    const MenuPage& shown = m_Menu[m_Page];
    const View view = m_Room >= 0 ? View::Room : ViewOf(shown.kind);
    const bool editing = m_Edit.On();
    const bool own = shown.IsBoard() && view != View::Room;
    // Every page but the rooms is somebody's to arrange
    const bool arranges = view != View::Rooms && view != View::Room;
    m_Side.ShowTiles();
    m_Board.Show({ .view = view,
                   .title = view == View::Room ? m_House[m_Room].name : Drawable(shown.name),
                   .from = view == View::Room ? Drawable(shown.name) : std::string(),
                   .room = m_Room,
                   .own = own ? shown : MenuPage{},
                   .narrow = view == View::Rooms  ? m_SceneKeeper.IsOpen()
                             : view == View::Room ? true
                                                  : !own && !editing,
                   .low = view == View::Rooms || (arranges && editing),
                   .editing = editing });
    SetShown(m_SceneButtons, view == View::Rooms);
    m_Edit.ShowPage(arranges);
    m_Edit.ShowRoom(view == View::Room && editing, view == View::Room ? m_House[m_Room].name : std::string());
}

// ---------------------------------------------------------------------------
// Changing the panel

void SmartHome::WireEdit(const Parts& parts)
{
    m_Edit.Wire(parts, !Store::Read(kGuideFile).empty(),
                { .done = [this] { SetEditing(false); },
                  .add = [this] { m_SetupPage.Open({ .at = SetupPage::At::Add, .page = m_Menu[m_Page] }); },
                  .room = [this] { m_SetupPage.Open({ .at = SetupPage::At::Room, .index = m_Room }); },
                  .guided = [] { Store::Write(kGuideFile, "read"); },
                  .read = [this] { m_SetupPage.Open(SetupPage::At::Help); } });
}

void SmartHome::SetEditing(bool on, bool guide)
{
    m_Edit.Set(on, guide);
    m_SceneKeeper.Close();
    m_Scenes.ShowEdit(on);
    m_Rail.ShowEdit(on);
    ShowBoard();
}

void SmartHome::Arrange(const std::vector<RoomBoard::Placed>& tiles)
{
    const auto page = static_cast<size_t>(m_Page);
    if (m_Room >= 0 || m_Menu[page].kind == MenuPage::Kind::Rooms)
    {
        HomeSetup next = m_Setup;
        if (m_Room >= 0)
        {
            RoomPlan& room = next.rooms[static_cast<size_t>(m_Room)];
            room.order.clear();
            room.sizes.clear();
            for (const RoomBoard::Placed& tile : tiles)
            {
                room.order.push_back(tile.key);
                if (tile.size != TileSize::Small)
                {
                    room.sizes[tile.key] = tile.size;
                }
            }
        }
        else
        {
            std::vector<size_t> order;
            for (const RoomBoard::Placed& tile : tiles)
            {
                order.push_back(static_cast<size_t>(tile.room));
                next.rooms[order.back()].size = tile.size;
            }
            Reorder(next.rooms, std::move(order));
        }
        if (!ChangeSetup(next))
        {
            ShowBoard();
        }
        return;
    }

    const int was = m_Board.Picked();
    const std::string picked = was >= 0 ? m_Live.Spots()[static_cast<size_t>(was)].ids.front() : std::string();
    m_Menu.MakeOwn(page);
    m_Menu.Change(page,
                  [&tiles](MenuPage& own)
                  {
                      std::vector<size_t> order;
                      for (const RoomBoard::Placed& tile : tiles)
                      {
                          const auto at = std::ranges::find(own.devices, tile.key);
                          if (at == own.devices.end())
                          {
                              continue;
                          }
                          order.push_back(static_cast<size_t>(at - own.devices.begin()));
                          // A camera is large there unless it is said not to be
                          if (SizeOn(own, tile.key) != tile.size)
                          {
                              own.sizes[tile.key] = tile.size;
                          }
                      }
                      Reorder(own.devices, std::move(order));
                  });
    ShowBoard();
    const std::vector<Spot>& spots = m_Live.Spots();
    const auto now = std::ranges::find_if(spots, [&](const Spot& spot) { return spot.ids.front() == picked; });
    m_Board.Pick(picked.empty() || now == spots.end() ? -1 : static_cast<int>(now - spots.begin()));
}

void SmartHome::EditTile(const RoomBoard::Edited& edited)
{
    using At = SetupPage::At;
    using View = RoomBoard::View;
    const auto blind = std::ranges::find(m_Setup.blinds, edited.device, &NamedEntity::entity);
    if (!edited.device.empty() && blind != m_Setup.blinds.end())
    {
        m_SetupPage.Open({ .at = At::Blind, .index = static_cast<int>(blind - m_Setup.blinds.begin()) });
        return;
    }
    if (edited.room >= 0 || edited.view == View::Room)
    {
        m_SetupPage.Open({ .at = At::Room, .index = edited.room >= 0 ? edited.room : m_Room });
        return;
    }
    // The last tile: more on this page
    m_SetupPage.Open({ .at = At::Add, .page = m_Menu[m_Page] });
}

void SmartHome::ReplaceTile(int place)
{
    m_SetupPage.Open({ .at = SetupPage::At::ReplaceDevice, .index = place, .page = m_Menu[m_Page] });
}

// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Every frame

void SmartHome::Update()
{
    const float seconds = std::min(0.1f, Deki::Time::GetDeltaTimeF() * 0.001f);
    m_Clock.Update(seconds);
    m_Idle += seconds;
    m_WifiPage.Update(seconds, m_Link.State() == LinkState::Online);
    if (!m_ArtScreen.IsUp())
    {
        // They switch on and off what the picture has put away
        m_Pages.Update(seconds);
    }
    m_Gallery.Update();
    const std::string outside = m_Header.Outside();
    const std::string time = m_Clock.Text();
    m_ArtScreen.Update(seconds, m_Idle, m_ArtSettings,
                       time + (time.empty() || outside.empty() ? "" : "  ·  ") + outside,
                       ScreenTarget() <= 0.0f && m_Screen.IsOff());
    m_Link.SetNetwork(m_WifiPage.IsJoined());
    std::optional<HomeLink::News> news = m_Link.TakeNews();
    if (news && news->setup && news->setup->id == HomeWatch::kJob)
    {
        if (m_HasHome)
        {
            m_Watch.Take(*std::move(news->setup));
            m_Live.SetWaiting(m_Watch.Waiting().size());
        }
    }
    else if (news && news->setup)
    {
        m_SetupPage.Take(*std::move(news->setup));
    }
    if (news)
    {
        m_SetupPage.Take(news->answers);
    }
    if (news && news->time)
    {
        m_Clock.SetServer(*news->time);
    }
    m_Photos.Update(seconds, news ? &*news : nullptr, m_ArtSettings,
                    (m_ArtScreen.IsUp() && !m_ArtScreen.IsDark()) || m_SetupPage.IsOpen());
    m_SetupPage.Update(seconds, m_WifiPage.IsOnline());
    // Home has the whole screen: the line at the top is for the other pages
    const bool whole = m_HasHome && m_Pages.HomeShows() && m_Board.Shown().view == RoomBoard::View::Home &&
                       !m_Edit.On() && !m_Side.Watching();
    m_Edit.Say(m_Live.Refusal());
    m_Edit.Update(seconds, m_HasHome && !m_Pages.SetupWanted() && !m_Pages.WifiWanted(), !whole);
    m_Header.ShowPill(whole);
    if (std::exchange(m_Refresh, false) && m_RestartIn <= 0.0f)
    {
        Refresh();
    }
    if (m_RestartIn > 0.0f)
    {
        m_RestartIn -= seconds;
        if (m_RestartIn <= 0.0f)
        {
            Deki::Engine::GetInstance().OpenScene(std::string(kScene));
        }
    }

    if (m_HasHome)
    {
        UpdateHome(seconds, news ? &*news : nullptr);
    }
    else
    {
        UpdateWelcome(seconds);
    }

    const float target = ScreenTarget();
    // Not in the dark, nor when the camera may be wanted for a code
    m_RoomLight.Update(m_ScreenSettings.light == ScreenSettings::Light::Room && target > 0.0f && !m_Pages.WifiWanted());
    m_Screen.Update(seconds, target);
    m_Header.Update(Deki::Time::GetDeltaTimeF() * 0.001f, m_Clock, m_WifiPage);
    // Last: it lights what is held over the colours set this frame
    m_Touch.Update(seconds);
    CeramicComponent::LookAround();
    // One at a time while nobody is at the panel: a large one takes a few frames
    m_AheadIn -= seconds;
    if (m_HasHome && m_Idle > 1.5f && !m_Touching && m_AheadIn <= 0.0f)
    {
        m_AheadIn = CeramicComponent::PaintAhead() ? 0.05f : 5.0f;
    }
    if (m_HasHome && m_Idle > kAwaySeconds)
    {
        if (const std::optional<std::string> pieces = CeramicComponent::Learned())
        {
            Store::Write(kPiecesFile, *pieces);
        }
    }
}

void SmartHome::UpdateHome(float seconds, const HomeLink::News* news)
{
    m_Side.Ask();
    if (m_Board.Holding())
    {
        m_Idle = 0.0f;
    }
    // Not while somebody is at it: three seconds after the last touch
    m_Watch.Update(seconds, news, m_SetupPage.IsOpen() || m_SceneKeeper.IsOpen() || m_Idle < 3.0f);
    // Nor under the weather page, which moves itself
    m_Live.Stills().Hold(m_Edit.On() || m_Touching || m_WeatherPage.IsOpen());
    m_Live.Update(seconds, news, m_WifiPage.IsOnline(), m_Clock);
    m_Board.Rest(m_Live.Rests());
    if (m_ArtScreen.IsUp() || m_Pages.SetupWanted() || m_Pages.WifiWanted())
    {
        m_WeatherPage.Close();
    }
    m_WeatherPage.Update(seconds, news, m_Live.Weather(), m_Live.Rests(), m_Clock);
    const std::vector<Warning> warnings = m_Live.Warned().ToShow();
    if (!warnings.empty())
    {
        // Out of the dark and the art, and over what somebody was at
        m_WeatherPage.Close();
        m_Idle = 0.0f;
        m_DarkNow = false;
        m_ArtScreen.Touched();
    }
    m_WarningPage.Update(seconds, warnings);
    m_SceneKeeper.Update(seconds);
    m_Rail.Update(seconds);
    const int hour = m_Clock.Now().hour;
    m_Side.Update(seconds, m_Clock.IsReal() ? std::optional(hour >= 20 || hour < 7) : std::nullopt);
    m_Board.Update(seconds, fadeSpeed);
    // All stands still while it is written: not under a finger, nor while what it
    // let go of still moves
    if (m_Menu.Due(seconds, m_Touching || m_Board.Holding() || m_Idle < 1.0f))
    {
        HomeStore::Save(m_Setup);
    }
    m_Scenes.Update(seconds);
    if (m_Edit.On() && m_Idle > kEditSeconds && !m_SetupPage.IsOpen())
    {
        SetEditing(false);
    }
}

void SmartHome::UpdateWelcome(float seconds)
{
    m_Welcome.Update(m_WifiPage);
    // In the network: a moment to read so, and on to the next step
    constexpr float kReadSeconds = 1.5f;
    if (!m_Pages.WifiWanted() || !m_WifiPage.HasJoined())
    {
        m_JoinedFor = 0.0f;
        return;
    }
    m_JoinedFor += seconds;
    if (m_JoinedFor >= kReadSeconds)
    {
        m_Pages.ShowWifi(false);
    }
}

// As it was set, with less under a picture; and at night dim or off once nobody
// has touched it for a while.
float SmartHome::ScreenTarget() const
{
    using Light = ScreenSettings::Light;
    using Night = ScreenSettings::Night;
    const ScreenSettings& set = m_ScreenSettings;
    const bool night = m_Clock.IsReal() && set.IsNight(m_Clock.Now().hour) && m_Idle >= dimAfterSeconds;
    if (m_DarkNow || (night && set.night == Night::Off))
    {
        return 0.0f;
    }
    if (m_WarningPage.IsOpen())
    {
        return 1.0f;
    }
    float light = 1.0f;
    if (set.light == Light::Room)
    {
        const std::optional<float> stops = m_RoomLight.Stops();
        light = stops ? ScreenInRoom(*stops) : 1.0f;
    }
    else
    {
        constexpr std::array kLights{ 1.0f, 0.65f, 0.35f };
        light = kLights[static_cast<size_t>(set.light)];
    }
    if (m_ArtScreen.IsUp())
    {
        constexpr std::array kArtLights{ 0.35f, 0.65f, 1.0f };
        light *= kArtLights[static_cast<size_t>(m_ArtSettings.light)];
    }
    return night && set.night == Night::Dim ? std::min(light, nightBrightness) : light;
}
