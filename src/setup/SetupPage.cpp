#include "setup/SetupPage.h"

#include "common/Style.h"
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
    m_Item.Wire(link, [this] { Close(); });

    m_Status = parts.Get<Deki2D::TextComponent>("Home status");
    m_OpenText = parts.Get<Deki2D::TextComponent>("Home open text");
    parts.Button("Home open", [this] { Open(At::Main); });
}

void SetupPage::Begin()
{
    m_Open = true;
    m_State.kept = *m_Setup;
    m_State.draft = m_State.kept;
    m_State.added.clear();
    m_State.fresh = m_Events.waiting ? m_Events.waiting() : std::vector<std::string>();
    m_State.freshSeen = false;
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
        // That needs nothing but the list itself
        if (where.at != At::Item)
        {
            m_SignIn.ReadHome();
        }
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
        case At::Add: m_Picker.PickForPage(m_State.PlaceInMenu(where.page)); break;
        case At::New: m_Screens.Push([this](SetupView& view) { ShowNew(view); }); break;
        case At::Room: m_Screens.Push([this, index](SetupView& view) { m_Rooms.ShowRoom(view, index); }); break;
        case At::Blinds: m_Cards.PickBlinds(); break;
        case At::Blind: m_Screens.Push([this, index](SetupView& view) { m_Cards.ShowBlind(view, index); }); break;
        case At::ReplaceDevice: m_Menu.ReplaceDevice(m_State.PlaceInMenu(where.page), index); break;
        case At::Rename: m_State.rename(where.device, where.name); break;
        case At::Item: m_Item.Start(where.device, where.name); break;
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
    m_Item.Forget();
    m_Screens.Clear();
    m_State.Clear();
    m_Events.show(false);
}

void SetupPage::Save()
{
    // The new devices were there to be placed: they are not asked about again
    if (std::exchange(m_State.freshSeen, false) && m_Events.seen)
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

void SetupPage::Take(const std::vector<CallAnswer>& answers)
{
    if (m_Open)
    {
        m_Item.Take(answers);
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
               : isNew ? std::string("Tap Done to see it. Later, hold the menu on the left to change what you see.")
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
    open("house", "Rooms", std::format("{}", m_State.draft.rooms.size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Rooms.ShowRooms(v); }); });
    open("dots", "Pages", std::format("{}", m_State.MenuNow().size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Menu.ShowMenu(v); }); });
    open("spark", "Scene buttons", std::format("{}", m_State.draft.scenes.size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowScenes(v); }); });
    open("blinds", "Blinds", std::format("{}", m_State.draft.blinds.size()), [this] { m_Cards.PickBlinds(); });
    lines.push_back(m_Cards.SingleLine("cloud_sun", "Weather at the top", Use::Weather, &HomeSetup::weather));
    lines.push_back(m_Cards.SingleLine("lock", "Lock at the top", Use::Lock, &HomeSetup::lock));
    lines.push_back(m_Cards.SingleLine("vacuum", "Vacuum at the top", Use::Vacuum, &HomeSetup::vacuum));
    open("bolt", "Energy meters", "Grid, solar, power now",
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

std::vector<SetupLine> SetupPage::NewLines()
{
    std::vector<SetupLine> lines;
    const size_t screens = m_Screens.Depth();
    for (const std::string& id : m_State.fresh)
    {
        const ListedDevice* device = m_State.home.Find(id);
        if (!device)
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
    std::vector<SetupLine> lines = NewLines();
    // Once the home is there to list them, also when one of them left it
    m_State.freshSeen = m_State.freshSeen || !m_State.home.Empty();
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

void SetupPage::ShowSettings(SetupView& view)
{
    view.title = "Settings";
    view.leaves = !m_State.Changed();
    view.note = [this]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
                                            : std::string(m_State.Changed() ? "Tap Done to keep what you changed."
                                                                            : "What would you like to change?");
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
                                   .note = "Rooms, pages, scene buttons",
                                   .end = End::Open },
                          .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { ShowMain(v); }); } });
        // Not while there is something to keep first
        if (!m_State.Changed())
        {
            lines.push_back({ .row = { .icon = "pencil",
                                       .name = "Change the page you were on",
                                       .note = "Holding the menu on the left does the same",
                                       .end = End::Open },
                              .tap = [this](RowTap)
                              {
                                  const auto change = m_Events.change;
                                  Close();
                                  change();
                              } });
        }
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
    lines.push_back({ .row = { .icon = "wifi", .name = "Wi-Fi", .end = End::Open },
                      .tap = [this](RowTap)
                      {
                          const auto wifi = m_Events.wifi;
                          Close();
                          wifi();
                      } });
    if (m_State.draft.Configured())
    {
        // It is made of what the home has, all of it
        const bool ready = !m_State.home.Empty() && m_State.home.IsWhole();
        lines.push_back({ .row = { .icon = "back",
                                   .name = "Reset to default",
                                   .note = ready ? "Pages, tiles and settings of the panel as on the first day"
                                                 : "As soon as Home Assistant has answered" },
                          .tap = [this, ready](RowTap)
                          {
                              if (ready)
                              {
                                  m_Screens.Confirm("Reset the panel to default?",
                                                    "Your pages, tile sizes and order, room pictures, hidden devices, "
                                                    "scene buttons, Art and screen settings go back to how they came. "
                                                    "This can't be undone.\nWi-Fi and your sign-in stay, and nothing "
                                                    "changes in Home Assistant.",
                                                    "Reset", [this] { Reset(); });
                              }
                          } });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::Reset()
{
    if (!m_Events.reset(FirstSetup(m_State.home, m_State.kept.server, m_State.kept.token)))
    {
        m_Screens.Trouble() = "That could not be kept on the panel. Try again.";
        m_Screens.RefreshNote();
        return;
    }
    Close();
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
