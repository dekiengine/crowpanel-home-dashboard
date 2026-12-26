#include "common/Compact.h"

#include "setup/SetupPage.h"

#include "common/Style.h"
#include "ha/NewDevices.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "ha/Warnings.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <optional>
#include <utility>

namespace Home
{

namespace
{
constexpr std::string_view kNotReached = "Can't reach your home right now";
}

void SetupPage::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, HomeLink& link,
                     const HomeSetup& setup, Gallery& gallery, ArtSettings& artSettings, HomePhotos& photos,
                     ScreenSettings& screen, ThemeChoice& colours, Events events)
{
    m_Link = &link;
    m_Setup = &setup;
    m_Events = std::move(events);
    m_Screens.Wire(parts, art, touch,
                   { .close = [this] { m_State.draft.Configured() ? Save() : Close(); },
                     .save = [this] { Save(); },
                     .dress = [this](SetupView& view) { Dress(view); },
                     .shows =
                         [this](SetupView::Kind kind)
                     {
                         m_Art.Shows(kind);
                         m_Colours.Shows(kind);
                         m_Code.Shows(kind);
                         m_SignIn.Shows(kind);
                     },
                     .popped = [this] { m_SignIn.Popped(); },
                     .typed = [this] { m_Code.Touched(); } });
    m_SignIn.Wire(parts, link, [this] { m_Screens.Restart([this](SetupView& view) { ShowMain(view); }); });
    m_Art.Wire(parts, gallery, artSettings, photos, [this] { m_Events.art(); });
    m_Screen.Wire(screen, [this] { m_Events.dark(); });
    m_Colours.Wire(parts, colours, [this] { m_Events.colours(); });
    m_Code.Wire(parts, [this] { Close(); });
    m_Item.Wire(link, [this] { Close(); });

    m_Status = parts.Get<Deki2D::TextComponent>("Home status");
    m_OpenButton = ObjectOf(parts.Button("Home open", [this] { Open(At::Main); }));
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
        if (m_Link->State() != LinkState::Online)
        {
            m_Screens.Trouble() = kNotReached;
            m_Screens.Redraw();
            return;
        }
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
    else if (where.at != At::Settings && where.at != At::Connection && where.at != At::Notices)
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
        case At::Connection:
        case At::Help:
            // The settings are behind it
            m_Screens.Push([this](SetupView& view) { ShowSettings(view); });
            m_Screens.Push([this, at = where.at](SetupView& view)
                           { at == At::Help ? ShowHelp(view) : ShowConnection(view); });
            break;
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
        case At::Notices: m_Screens.Push([this](SetupView& view) { ShowNotices(view); }); break;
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
    const LinkState link = m_Link->State();
    const bool linked = std::exchange(m_LinkWas, link) != link;
    if (linked && link == LinkState::Online && m_Screens.Trouble() == kNotReached)
    {
        m_Screens.Trouble().clear();
    }
    const bool away = m_Events.rests && m_Events.rests();
    const bool rests = std::exchange(m_State.away, away) != away;
    const size_t warnings = m_Events.warnings().size();
    const bool warned = std::exchange(m_WarningsWere, warnings) != warnings;
    if ((changed && m_Screens.AtFirst()) || ((changed || linked || warned || rests) && m_Screens.Shown().live))
    {
        m_Screens.Redraw();
    }
    m_Screens.Update(seconds);
    m_Art.Update();
    m_Colours.Update();
}

void SetupPage::ShowMain(SetupView& view)
{
    const bool isNew = !m_State.kept.Configured();
    view.title = isNew ? "Your home is connected" : "Pages and rooms";
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this, isNew]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : isNew ? std::string("Tap Done to see it. Later, hold the menu on the left to change what you see.")
               : m_SignIn.Busy() ? std::string("Getting your devices...")
                                 : std::string("What shows on the panel, and where.");
    };
    CloseButtons(view);
    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    const auto open =
        [&lines](std::string icon, std::string name, std::string note, std::string value, std::function<void()> run)
    {
        lines.push_back({ .row = { .icon = std::move(icon),
                                   .name = std::move(name),
                                   .note = std::move(note),
                                   .value = std::move(value),
                                   .end = End::Open },
                          .tap = [run = std::move(run)](RowTap) { run(); } });
    };
    if (!m_Screens.Trouble().empty())
    {
        lines.push_back(SignInLine());
    }
    open("dots", "Pages", "The buttons on the left", std::format("{}", m_State.MenuNow().size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Menu.ShowMenu(v); }); });
    open("house", "Rooms", "How each looks, and their order", std::format("{}", m_State.draft.rooms.size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Rooms.ShowRooms(v); }); });
    open("spark", "Scene buttons", "On Home and under your rooms", std::format("{}", m_State.draft.scenes.size()),
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowScenes(v); }); });
    open("cloud_sun", "Top of the screen", "Weather, lock and vacuum", {},
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowTop(v); }); });
    open("blinds", "Blinds", "Which ones show", std::format("{}", m_State.draft.blinds.size()),
         [this] { m_Cards.PickBlinds(); });
    open("bolt", "Energy", "Which meters count", {},
         [this] { m_Screens.Push([this](SetupView& v) { m_Cards.ShowEnergy(v); }); });
    m_Screens.LinesOf(view, std::move(lines));
}

SetupLine SetupPage::SignInLine()
{
    return { .row = { .icon = "person", .name = "Sign in again", .end = SetupRow::End::Open },
             .tap = [this](RowTap) { m_SignIn.SignInTo(m_State.draft.server); } };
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

// Only what is so now: each is gone from here once it is seen to.
void SetupPage::ShowNotices(SetupView& view)
{
    view.title = "Notifications";
    view.live = true;
    view.leaves = !m_State.Changed();
    if (m_State.Changed())
    {
        CloseButtons(view);
    }
    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    for (const Warning& warning : m_Events.warnings())
    {
        std::string note = warning.room.empty() ? warning.name : warning.room;
        if (!warning.since.empty())
        {
            note += (note.empty() ? "Since " : " · since ") + warning.since;
        }
        lines.push_back({ .row = { .icon = std::string(DangerIcon(warning.danger)),
                                   .name = std::string(DangerWord(warning.danger)),
                                   .note = std::move(note),
                                   .end = End::Open,
                                   .warns = true },
                          .tap = [this](RowTap) { GoOn(m_Events.warn); } });
    }
    if (m_Link->State() == LinkState::BadToken)
    {
        SetupLine line = SignInLine();
        line.row.note = "Home Assistant does not know the panel any more";
        lines.push_back(std::move(line));
    }
    if (!m_State.fresh.empty() && !m_State.freshSeen)
    {
        lines.push_back({ .row = { .icon = "plus",
                                   .name = NewDevicesText(m_State.fresh.size()),
                                   .note = "In Home Assistant. Choose where it shows",
                                   .end = End::Open },
                          .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { ShowNew(v); }); } });
    }
    view.note = [this, any = !lines.empty()]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : any                        ? std::string("Tap one to see to it.")
               : m_Link->State() == LinkState::Online
                   ? std::string("Nothing right now.")
                   : std::string("Your home does not answer right now, so the panel can't tell.");
    };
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
    std::vector<SetupLine> lines;
    const auto part =
        [this, &lines](std::string icon, std::string name, std::string note, void (SetupPage::*show)(SetupView&))
    {
        lines.push_back(
            { .row = { .icon = std::move(icon),
                       .name = std::move(name),
                       .note = std::move(note),
                       .end = SetupRow::End::Open },
              .tap = [this, show](RowTap) { m_Screens.Push([this, show](SetupView& v) { (this->*show)(v); }); } });
    };
    const bool home = m_State.draft.Configured();
    if (home)
    {
        part("house", "Pages and rooms", "Also scene buttons, weather, blinds and energy", &SetupPage::ShowMain);
    }
    lines.push_back({ .row = { .icon = "brush",
                               .name = "Colours",
                               .note = "Of the tiles and the buttons",
                               .end = SetupRow::End::Open },
                      .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { m_Colours.Show(v); }); } });
    part("sun", "Screen", "Brightness, night and art", &SetupPage::ShowScreen);
    if (home)
    {
        part("shield", "Warnings", "Water, smoke and gas", &SetupPage::ShowWarnings);
    }
    part("wifi", "Connection", "Wi-Fi and Home Assistant", &SetupPage::ShowConnection);
    if (home)
    {
        part("help", "Help and reset", "A short guide, and back to how it came", &SetupPage::ShowHelp);
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::ShowScreen(SetupView& view)
{
    m_Screen.Show(view, { .row = { .icon = "picture",
                                   .name = "Art",
                                   .note = "A picture on the wall while nobody uses the panel",
                                   .value = m_Art.Summary(),
                                   .end = SetupRow::End::Open },
                          .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { m_Art.ShowArt(v); }); } });
}

// The sensors that light the panel up when they go off.
void SetupPage::ShowWarnings(SetupView& view)
{
    view.title = "Warnings";
    const bool any = !m_State.draft.alarms.empty();
    view.note = [any]
    {
        return std::string(any ? "When one of these goes off, the panel lights up and says so. It makes no sound."
                               : "Home Assistant has no leak, smoke or gas sensor yet. One you add there comes here.");
    };
    CloseButtons(view);
    std::vector<SetupLine> lines;
    for (const NamedEntity& alarm : m_State.draft.alarms)
    {
        const ListedDevice* device = m_State.home.Find(alarm.entity);
        const std::optional<Danger> danger = device ? DangerOf(device->id, device->cls) : std::nullopt;
        std::vector<std::string>& muted = m_State.draft.muted;
        const auto off = std::ranges::find(muted, alarm.entity);
        lines.push_back({ .row = { .icon = std::string(danger ? DangerIcon(*danger) : "bell"),
                                   .name = m_State.NameOf(alarm.entity),
                                   .note = !alarm.name.empty() ? alarm.name
                                           : danger            ? std::string(DangerWord(*danger))
                                                               : std::string(),
                                   .end = SetupRow::End::Tick,
                                   .ticked = off == muted.end() },
                          .tap = [this, id = alarm.entity](RowTap)
                          {
                              if (std::erase(m_State.draft.muted, id) == 0)
                              {
                                  m_State.draft.muted.push_back(id);
                              }
                              m_Screens.Redraw();
                          } });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

// Out of the settings to something else on the panel; not while there is
// something to keep first.
void SetupPage::GoOn(std::function<void()> to)
{
    if (m_State.Changed())
    {
        m_Screens.Trouble() = "Tap Done first, to keep what you changed.";
        m_Screens.RefreshNote();
        return;
    }
    Close();
    to();
}

void SetupPage::ShowConnection(SetupView& view)
{
    view.title = "Connection";
    view.live = true;
    view.note = [this]
    { return !m_Screens.Trouble().empty() ? m_Screens.Trouble() : std::string("Wi-Fi and Home Assistant"); };
    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    lines.push_back({ .row = { .icon = "wifi",
                               .name = "Wi-Fi",
                               .value = m_SignIn.Network() ? "Connected" : "Not connected",
                               .end = End::Open },
                      .tap = [this](RowTap) { GoOn(m_Events.wifi); } });
    if (!m_State.draft.Configured())
    {
        if (m_SignIn.Network())
        {
            lines.push_back({ .row = { .icon = "house",
                                       .name = "Connect your home",
                                       .note = "Sign in to your Home Assistant",
                                       .end = End::Open },
                              .tap = [this](RowTap) { m_SignIn.Find(); } });
        }
        m_Screens.LinesOf(view, std::move(lines));
        return;
    }
    const LinkState state = m_Link->State();
    lines.push_back({ .row = { .icon = "house",
                               .name = "Home Assistant",
                               .note = m_State.draft.server,
                               .value = state == LinkState::Online     ? "Connected"
                                        : state == LinkState::BadToken ? "Sign in again"
                                                                       : "Does not answer" } });
    if (state == LinkState::BadToken)
    {
        lines.push_back(SignInLine());
    }
    lines.push_back({ .row = { .icon = "close",
                               .name = "Disconnect from Home Assistant",
                               .note = "The panel forgets your home, and starts anew" },
                      .tap =
                          [this](RowTap)
                      {
                          m_Events.save({});
                          Close();
                      },
                      .sure = "Tap again to disconnect and forget all this" });
    m_Screens.LinesOf(view, std::move(lines));
}

void SetupPage::ShowHelp(SetupView& view)
{
    view.title = "Help and reset";
    view.note = [this] { return m_Screens.Trouble(); };
    std::vector<SetupLine> lines;
    lines.push_back({ .row = { .icon = "pencil",
                               .name = "How to change your panel",
                               .note = "A short guide",
                               .end = SetupRow::End::Open },
                      .tap = [this](RowTap) { GoOn(m_Events.guide); } });
    // It is made of what the home has, all of it
    const bool ready = !m_State.home.Empty() && m_State.home.IsWhole();
    lines.push_back({ .row = { .icon = "again",
                               .name = "Reset to default",
                               .note = ready ? "Pages, tiles and settings of the panel as on the first day"
                                             : "As soon as Home Assistant has answered" },
                      .tap = [this, ready](RowTap)
                      {
                          if (ready)
                          {
                              m_Screens.Confirm("Reset the panel to default?",
                                                "Your pages, tile sizes and order, colours, hidden devices, "
                                                "scene buttons, Art and screen settings go back to how they came. "
                                                "This can't be undone.\nWi-Fi and your sign-in stay, and nothing "
                                                "changes in Home Assistant.",
                                                "Reset", [this] { Reset(); });
                          }
                      } });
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
    // What it shows is in the settings
    SetShown(m_OpenButton, !m_Setup->Configured());
}

}
