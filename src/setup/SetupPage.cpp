#include "setup/SetupPage.h"

#include "common/Style.h"
#include "ha/Cards.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

void SetupPage::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, HomeLink& link,
                     const HomeSetup& setup, Gallery& gallery, ArtSettings& artSettings, HomePhotos& photos,
                     ScreenSettings& screen, Events events)
{
    m_Link = &link;
    m_Setup = &setup;
    m_Events = std::move(events);
    m_Screens.Wire(parts, art, touch,
                   { .close = [this] { Close(); },
                     .save = [this] { Save(); },
                     .configured = [this] { return m_State.draft.Configured(); },
                     .dress = [this](SetupView& view) { Dress(view); },
                     .shows =
                         [this](SetupView::Kind kind)
                     {
                         m_Art.Shows(kind);
                         m_Code.Shows(kind);
                         m_SignIn.Shows(kind);
                     },
                     .popped = [this] { m_SignIn.Popped(); },
                     .typed = [this] { m_Code.Touched(); } });
    m_SignIn.Wire(parts, link, [this] { m_Screens.Restart([this](SetupView& view) { ShowMain(view); }); });
    m_Art.Wire(parts, gallery, artSettings, photos, [this] { m_Events.art(); });
    m_Screen.Wire(screen, [this] { m_Events.dark(); });
    m_Code.Wire(parts, [this] { Close(); });

    m_Status = parts.Get<Deki2D::TextComponent>("Home status");
    m_OpenText = parts.Get<Deki2D::TextComponent>("Home open text");
    parts.Button("Home open", [this] { Open(At::Main); });
}

void SetupPage::Begin()
{
    m_Open = true;
    m_NewSeen = false;
    m_State.kept = *m_Setup;
    m_State.draft = m_State.kept;
    m_State.added.clear();
    m_State.rename = [this](std::string entity, std::string now)
    {
        m_Screens.Trouble().clear();
        m_Screens.Type("Name", "Changes its name in Home Assistant",
                       { .text = std::move(now),
                         .capital = true,
                         .next = "Rename",
                         .done = [this, entity](const std::string& typed)
                         {
                             m_Screens.Wait("Renaming", "Asking Home Assistant");
                             m_SignIn.Rename(entity, typed,
                                             [this](const std::string& why) -> bool
                                             {
                                                 // Back to the name, which says why not
                                                 m_Screens.Pop();
                                                 if (!why.empty())
                                                 {
                                                     m_Screens.Trouble() = why;
                                                     m_Screens.Redraw();
                                                     return true;
                                                 }
                                                 if (m_Screens.AtFirst())
                                                 {
                                                     Close();
                                                     return false;
                                                 }
                                                 m_Screens.Pop();
                                                 return true;
                                             });
                         } });
    };
    m_Screens.Trouble().clear();
    m_SignIn.Stop();
    m_Events.show(true);
}

void SetupPage::Open(Where where)
{
    if (m_Open)
    {
        return;
    }
    Begin();
    if (m_State.draft.Configured())
    {
        m_SignIn.ReadHome();
    }
    else if (where.at != At::Settings)
    {
        m_SignIn.Find();
        return;
    }
    m_Screens.Clear();
    GoTo(where);
}

void SetupPage::AskLockCode(LiveLocks::Pad::Ask ask)
{
    if (m_Open)
    {
        ask.left();
        return;
    }
    Begin();
    m_Code.Start(std::move(ask));
}

void SetupPage::GoTo(const Where& where)
{
    const auto index = static_cast<size_t>(where.index);
    switch (where.at)
    {
        case At::Main: m_Screens.Push([this](SetupView& view) { ShowMain(view); }); break;
        case At::Settings: m_Screens.Push([this](SetupView& view) { ShowSettings(view); }); break;
        case At::Menu: m_Screens.Push([this](SetupView& view) { m_Menu.ShowMenu(view); }); break;
        case At::Page:
            // The menu is behind it, to put its buttons in another order
            m_Screens.Push([this](SetupView& view) { m_Menu.ShowMenu(view); });
            m_Screens.Push([this, page = m_State.PlaceInMenu(where.page)](SetupView& view)
                           { m_Menu.ShowMenuPage(view, page); });
            break;
        case At::NewPage: m_Screens.Push([this](SetupView& view) { m_Menu.ShowNewPage(view); }); break;
        case At::Rooms: m_Screens.Push([this](SetupView& view) { m_Rooms.ShowRooms(view); }); break;
        case At::Add: m_Screens.Push([this](SetupView& view) { ShowAdd(view); }); break;
        case At::New: m_Screens.Push([this](SetupView& view) { ShowNew(view); }); break;
        case At::AddLight: m_Places.PickToAdd(0, Use::Light); break;
        case At::AddHeating: m_Places.PickToAdd(0, Use::Climate); break;
        case At::AddPlug: m_Places.PickToAdd(0, Use::Other); break;
        case At::Room: m_Screens.Push([this, index](SetupView& view) { m_Rooms.ShowRoom(view, index); }); break;
        case At::Blinds: m_Cards.PickBlinds(); break;
        case At::Blind: m_Screens.Push([this, index](SetupView& view) { m_Cards.ShowBlind(view, index); }); break;
        case At::PageDevices:
            m_Screens.Push([this, page = m_State.PlaceInMenu(where.page)](SetupView& view)
                           { m_Menu.ShowPageDevices(view, page); });
            break;
        case At::ReplaceDevice: m_Menu.ReplaceDevice(m_State.PlaceInMenu(where.page), index); break;
        case At::Rename: m_State.rename(where.device, where.name); break;
        case At::Door: m_Screens.Push([this](SetupView& view) { m_Cards.ShowDoor(view); }); break;
        case At::Media: m_Cards.PickSingle("Music player", Use::Media, &HomeSetup::media); break;
        case At::Vacuum: m_Cards.PickSingle("Vacuum", Use::Vacuum, &HomeSetup::vacuum); break;
        case At::Energy: m_Screens.Push([this](SetupView& view) { m_Cards.ShowEnergy(view); }); break;
    }
}

void SetupPage::Close()
{
    if (!std::exchange(m_Open, false))
    {
        return;
    }
    m_SignIn.Stop();
    m_Code.Forget();
    m_Screens.Clear();
    m_State.Clear();
    m_Events.show(false);
}

void SetupPage::Save()
{
    // The new devices were there to be placed: they are not asked about again
    if (std::exchange(m_NewSeen, false) && m_Events.seen)
    {
        m_Events.seen();
    }
    if (m_State.Changed() && !m_Events.save(m_State.draft))
    {
        m_Screens.Trouble() = "That could not be kept on the panel. Try again.";
        m_Screens.Redraw();
        return;
    }
    Close();
}

void SetupPage::Dress(SetupView& view)
{
    if (view.kind != SetupView::Kind::List || !m_State.draft.Configured() || view.closes || view.leaves)
    {
        return;
    }
    // "Done" is at the same place on every list: nobody has to find the way
    // back first
    SetupAction own = std::exchange(view.actions[0], {});
    if (!own.run && m_Screens.AtFirst())
    {
        CloseButtons(view);
    }
    else
    {
        view.actions[0] = { .text = "Done", .run = [this] { Save(); } };
        view.actions[1] = std::move(own);
    }
}

void SetupPage::Take(SetupAnswer answer)
{
    if (m_Open)
    {
        m_SignIn.Take(std::move(answer));
    }
}

void SetupPage::Update(float seconds, bool network)
{
    ShowStatus();
    const bool changed = network != m_SignIn.Network();
    m_SignIn.SetNetwork(network);
    if (!m_Open)
    {
        return;
    }
    if (m_Code.Asking())
    {
        m_Code.Update(seconds);
        return;
    }
    if (changed && m_Screens.AtFirst())
    {
        m_Screens.Redraw();
    }
    m_Screens.Update(seconds);
    m_Art.Update();
}

void SetupPage::ShowMain(SetupView& view)
{
    const bool isNew = !m_State.kept.Configured();
    view.title = isNew ? "Your home is connected" : "Everything on the panel";
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this, isNew]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : isNew           ? std::string("Tap Done to see it. Later, Edit at the top changes anything you see.")
               : m_SignIn.Busy() ? std::string("Getting your devices...")
                                 : std::string("What the panel shows. Only a new name changes Home Assistant.");
    };
    CloseButtons(view);
    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    const auto open = [&lines](std::string icon, std::string name, std::string value, std::function<void()> run)
    {
        lines.push_back(
            { .row = { .icon = std::move(icon), .name = std::move(name), .value = std::move(value), .end = End::Open },
              .tap = [run = std::move(run)](RowTap) { run(); } });
    };
    if (!m_Screens.Trouble().empty())
    {
        open("person", "Sign in again", "", [this] { m_SignIn.SignInTo(m_State.draft.server); });
    }
    open("plus", "Show more on the panel", "", [this] { m_Screens.Push([this](SetupView& v) { ShowAdd(v); }); });
    open("house", "Rooms", std::format("{}", m_State.draft.rooms.size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Rooms.ShowRooms(v); }); });
    open("dots", "Menu on the left", Counted(m_State.MenuNow().size(), "button", "buttons"),
         [this] { m_Screens.Push([this](SetupView& v) { m_Menu.ShowMenu(v); }); });
    open("spark", "Scene buttons", std::format("{}", m_State.draft.scenes.size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowScenes(v); }); });
    open("blinds", "Blinds", std::format("{}", m_State.draft.blinds.size()), [this] { m_Cards.PickBlinds(); });
    open("door", "Front door", "Lock, doorbell, camera",
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowDoor(v); }); });
    lines.push_back(m_Cards.SingleLine("play", "Music player", Use::Media, &HomeSetup::media));
    lines.push_back(m_Cards.SingleLine("cloud_sun", "Weather", Use::Weather, &HomeSetup::weather));
    lines.push_back(m_Cards.SingleLine("vacuum", "Vacuum", Use::Vacuum, &HomeSetup::vacuum));
    open("bolt", "Energy", "Grid, solar, power now",
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowEnergy(v); }); });
    if (!m_State.home.Empty())
    {
        lines.push_back({ .row = { .icon = "star",
                                   .name = "Fill in rooms and devices again",
                                   .note = "As Home Assistant has them now. Your menu and scene buttons stay." },
                          .tap =
                              [this](RowTap)
                          {
                              HomeSetup again = Suggest(m_State.home);
                              again.server = m_State.draft.server;
                              again.token = m_State.draft.token;
                              again.menu = m_State.draft.menu;
                              again.scenes = m_State.draft.scenes.empty() ? again.scenes : m_State.draft.scenes;
                              m_State.draft = std::move(again);
                              m_Screens.Redraw();
                          },
                          .sure = "Tap again to replace your rooms" });
    }
    lines.push_back(
        { .row = { .icon = "close", .name = "Disconnect from Home Assistant", .note = m_State.draft.server },
          .tap =
              [this](RowTap)
          {
              m_Events.save({});
              Close();
          },
          .sure = "Tap again to disconnect and forget all this" });
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::CloseButtons(SetupView& view)
{
    view.closes = true;
    view.actions[0] = { .text = "Done", .run = [this] { Save(); } };
    if (m_State.Changed())
    {
        view.actions[1] = { .text = "Cancel", .run = [this] { Close(); } };
    }
}

std::vector<SetupLine> SetupPage::NewLines(size_t screens, bool all)
{
    std::vector<SetupLine> lines;
    if (!m_Events.waiting)
    {
        return lines;
    }
    const std::vector<std::string> has = m_State.draft.Entities();
    for (const std::string& id : m_Events.waiting())
    {
        const ListedDevice* device = m_State.home.Find(id);
        if (!device || (!all && std::ranges::contains(has, id)))
        {
            continue;
        }
        const std::string page = PageWith(m_State.draft, m_State.MenuNow(), id);
        lines.push_back({ .row = { .icon = std::string(KindIcon(device->id, device->cls)),
                                   .name = m_State.NameOf(*device),
                                   .note = std::format("{} · {}", m_State.NoteOf(*device),
                                                       page.empty() ? "on no page yet" : "on the page " + page),
                                   .end = SetupRow::End::Open },
                          .tap = [this, screens, picked = *device](RowTap)
                          {
                              m_State.added.clear();
                              m_Places.Place(picked, screens);
                          } });
    }
    return lines;
}

void SetupPage::ShowNew(SetupView& view)
{
    view.title = "New in Home Assistant";
    view.warns = !m_Screens.Trouble().empty();
    std::vector<SetupLine> lines = NewLines(m_Screens.Depth(), true);
    // Once the home is there to list them, also when one of them left it
    m_NewSeen = m_NewSeen || !m_State.home.Empty();
    view.note = [this, any = !lines.empty()]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : m_SignIn.Busy()            ? std::string("Getting your devices...")
               : !m_State.added.empty()     ? m_State.added + " Tap Done to keep it."
               : any ? std::string("Tap one to choose where it shows on the panel, or to hide it.")
                     : std::string("Nothing new any more. Tap Done.");
    };
    CloseButtons(view);
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::ShowAdd(SetupView& view)
{
    view.title = "Show more on the panel";
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : !m_State.added.empty()
                   ? m_State.added + " Pick more, or tap Done."
                   : std::string("What Home Assistant has. A new device is added there, not here.");
    };
    CloseButtons(view);
    const size_t screens = m_Screens.Depth();
    // What came to the home and is in no area there, first
    std::vector<SetupLine> lines = NewLines(screens, false);
    m_NewSeen = m_NewSeen || !lines.empty();
    const auto open = [this, &lines](std::string icon, std::string name, std::string note, std::function<void()> run)
    {
        lines.push_back({ .row = { .icon = std::move(icon),
                                   .name = std::move(name),
                                   .note = std::move(note),
                                   .end = SetupRow::End::Open },
                          .tap = [this, run = std::move(run)](RowTap)
                          {
                              m_State.added.clear();
                              run();
                          } });
    };
    open("plug", "A device", "One you have in Home Assistant: a light, plug, blind, lock...",
         [this, screens] { m_Places.PickToAdd(screens); });
    if (m_State.MenuNow().size() < kMaxPages)
    {
        open("star", "A page on the menu", "Your own, or one ready made, such as all the lights",
             [this] { m_Screens.Push([this](SetupView& v) { m_Menu.ShowNewPage(v); }); });
    }
    else
    {
        open("star", "A page on the menu", "The menu is full: hide a button first",
             [this] { m_Screens.Push([this](SetupView& v) { m_Menu.ShowMenu(v); }); });
    }
    // What "More" has no card for yet, of what the home has
    const auto card = [&](Card which, std::initializer_list<Use> uses, const char* icon, const char* name, At at)
    {
        if (!HasCard(m_State.draft, which) &&
            std::ranges::any_of(uses, [this](Use use) { return !m_State.home.Pick(use, {}).empty(); }))
        {
            open(icon, name, "A card under More", [this, at] { GoTo({ .at = at }); });
        }
    };
    card(Card::Door, { Use::Camera, Use::Doorbell, Use::Lock }, "door", "The front door", At::Door);
    card(Card::Media, { Use::Media }, "play", "The music player", At::Media);
    card(Card::Vacuum, { Use::Vacuum }, "vacuum", "The vacuum", At::Vacuum);
    card(Card::Energy, { Use::Energy }, "solar", "The energy today", At::Energy);
    card(Card::Power, { Use::Power }, "bolt", "The power you use now", At::Energy);
    open("spark", "A scene button", "Under your rooms, four at most",
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowScenes(v); }); });
    if (m_Screens.Depth() == 1)
    {
        open("dots", "Change or take something out", "Everything the panel shows",
             [this] { m_Screens.Push([this](SetupView& v) { ShowMain(v); }); });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::ShowSettings(SetupView& view)
{
    view.title = "Settings";
    view.leaves = !m_State.Changed();
    view.note = [this]
    {
        return std::string(m_State.Changed() ? "Tap Done to keep what you changed." : "What would you like to change?");
    };
    if (m_State.Changed())
    {
        CloseButtons(view);
    }
    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    if (m_State.draft.Configured())
    {
        lines.push_back({ .row = { .icon = "house",
                                   .name = "Everything on the panel",
                                   .note = "Rooms, devices, menu, scene buttons",
                                   .end = End::Open },
                          .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { ShowMain(v); }); } });
    }
    else if (m_SignIn.Network())
    {
        lines.push_back({ .row = { .icon = "house",
                                   .name = "Connect your home",
                                   .note = "Sign in to your Home Assistant",
                                   .end = End::Open },
                          .tap = [this](RowTap) { m_SignIn.Find(); } });
    }
    lines.push_back({ .row = { .icon = "picture",
                               .name = "Art",
                               .note = "A picture on the wall while nobody uses the panel",
                               .value = m_Art.Summary(),
                               .end = End::Open },
                      .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { m_Art.ShowArt(v); }); } });
    lines.push_back({ .row = { .icon = "moon",
                               .name = "Screen and night",
                               .note = "How bright it is, and when it dims or goes off",
                               .value = m_Screen.Summary(),
                               .end = End::Open },
                      .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { m_Screen.Show(v); }); } });
    // The way back from following the home, and the way there again
    if (m_Events.before && m_Events.before())
    {
        lines.push_back({ .row = { .icon = "house",
                                   .name = "Rooms as before",
                                   .note = "As you had set them up by hand, before the panel followed Home Assistant" },
                          .tap =
                              [this](RowTap)
                          {
                              const auto back = m_Events.goBack;
                              Close();
                              back();
                          },
                          .sure = "Tap again to go back" });
    }
    else if (m_Events.followsOff && m_Events.followsOff())
    {
        lines.push_back({ .row = { .icon = "house",
                                   .name = "Follow Home Assistant",
                                   .note = "Rooms, names and devices as Home Assistant has them" },
                          .tap =
                              [this](RowTap)
                          {
                              const auto follow = m_Events.followAgain;
                              Close();
                              follow();
                          },
                          .sure = "Tap again to follow it" });
    }
    lines.push_back({ .row = { .icon = "wifi", .name = "Wi-Fi", .end = End::Open },
                      .tap = [this](RowTap)
                      {
                          const auto wifi = m_Events.wifi;
                          Close();
                          wifi();
                      } });
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::ShowStatus()
{
    if (!m_Status || !m_Status->GetOwner()->IsActiveInHierarchy())
    {
        return;
    }
    const std::string& server = m_Setup->server;
    std::string text;
    Deki::Color colour = kDim;
    // Off, or only started to look around
    const LinkState state = m_Setup->Configured() ? m_Link->State() : LinkState::Off;
    switch (state)
    {
        case LinkState::Off: text = "Not connected to a home yet."; break;
        case LinkState::Connecting: text = std::format("Connecting to {}...", server); break;
        case LinkState::Online:
            text = std::format("Connected to {}", server);
            colour = kGreen;
            break;
        case LinkState::Unreachable:
            text = std::format("{} does not answer. It keeps trying.", server);
            colour = kWarm;
            break;
        case LinkState::BadToken:
            text = "Home Assistant does not let this panel in any more. Sign in again.";
            colour = kWarm;
            break;
    }
    SetText(m_Status, text);
    m_Status->SetColor(colour);
    SetText(m_OpenText, m_Setup->Configured() ? "Change what it shows" : "Connect your home");
}

}
