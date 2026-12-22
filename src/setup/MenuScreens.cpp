#include "setup/MenuScreens.h"

#include "common/Style.h"
#include "ha/Cards.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

namespace Home
{

void MenuScreens::ShowMenu(SetupView& view)
{
    view.title = "Menu on the left";
    const std::vector<MenuPage> menu = m_State.MenuNow();
    const bool full = menu.size() >= kMaxPages;
    view.note = [full]
    {
        return std::string(full ? "That is all that fits. Hide one to add another."
                                : "Tap a button to change it. The arrows move it.");
    };
    if (!full)
    {
        view.actions[0] = { .text = "Add a page",
                            .run = [this] { m_Screens.Push([this](SetupView& v) { ShowNewPage(v); }); } };
    }
    std::vector<SetupLine> lines;
    for (size_t i = 0; i < menu.size(); ++i)
    {
        const MenuPage shown = Dressed(menu[i]);
        const bool own = shown.kind == MenuPage::Kind::Own;
        lines.push_back({ .row = { .icon = shown.icon,
                                   .name = shown.name,
                                   .value = own ? Counted(shown.devices.size(), "device", "devices") : std::string(),
                                   .end = SetupRow::End::Open,
                                   .up = i > 0,
                                   .down = i + 1 < menu.size() },
                          .tap = [this, i](RowTap where)
                          {
                              if (where == RowTap::Row)
                              {
                                  m_Screens.Push([this, i](SetupView& v) { ShowMenuPage(v, i); });
                                  return;
                              }
                              MoveBy(m_State.Menu(), i, where);
                              m_Screens.Redraw();
                          } });
    }
    if (!m_State.draft.menu.empty())
    {
        lines.push_back(
            { .row = { .icon = "dots", .name = "Start the menu again", .note = "Only Home stays, with More" },
              .tap =
                  [this](RowTap)
              {
                  m_State.draft.menu.clear();
                  m_Screens.Redraw();
              },
              .sure = "Tap again to take your pages off" });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void MenuScreens::ShowMenuPage(SetupView& view, size_t at)
{
    const std::vector<MenuPage> menu = m_State.MenuNow();
    if (at >= menu.size())
    {
        ShowMenu(view);
        return;
    }
    const MenuPage page = Dressed(menu[at]);
    const bool own = page.kind == MenuPage::Kind::Own;
    view.title = page.name;
    std::vector<SetupLine> lines;
    lines.push_back({ .row = { .icon = "pencil", .name = "Name", .value = page.name, .end = SetupRow::End::Open },
                      .tap = [this, at, name = page.name](RowTap)
                      {
                          m_Screens.Type("Name of the button", "Short names fit best",
                                         { .placeholder = "Name",
                                           .text = name,
                                           .capital = true,
                                           .next = "OK",
                                           .done = [this, at](const std::string& typed)
                                           {
                                               m_State.Menu()[at].name = typed;
                                               m_Screens.Pop();
                                           } });
                      } });
    lines.push_back({ .row = { .icon = page.icon, .name = "Icon", .end = SetupRow::End::Open },
                      .tap = [this, at, icon = page.icon](RowTap)
                      {
                          m_Screens.Push(
                              [this, at, icon](SetupView& v)
                              {
                                  v.kind = SetupView::Kind::Icons;
                                  v.title = "Icon";
                                  v.icon = icon;
                                  v.pickIcon = [this, at](const std::string& picked)
                                  { m_State.Menu()[at].icon = picked; };
                              });
                      } });
    if (own)
    {
        lines.push_back(
            { .row = { .icon = "plug",
                       .name = "Devices",
                       .value = m_State.NamesOf(page.devices),
                       .end = SetupRow::End::Open },
              .tap = [this, at](RowTap) { m_Screens.Push([this, at](SetupView& v) { ShowPageDevices(v, at); }); } });
    }
    // A page of a kind keeps up with the home; one somebody arranges keeps what
    // they chose
    if (!own && page.kind != MenuPage::Kind::Home && page.kind != MenuPage::Kind::More)
    {
        lines.push_back({ .row = { .icon = "pencil",
                                   .name = "Choose its devices myself",
                                   .note = "It stops changing with the home" },
                          .tap =
                              [this, at](RowTap)
                          {
                              MenuPage& page = m_State.Menu()[at];
                              page = Arranged(m_State.draft, page);
                              m_Screens.Redraw();
                          },
                          .sure = "Tap again to choose them yourself" });
    }
    // The rooms are what the panel starts with
    if (page.kind != MenuPage::Kind::Home)
    {
        lines.push_back({ .row = { .icon = "close", .name = own ? "Remove this page" : "Hide this button" },
                          .tap =
                              [this, at](RowTap)
                          {
                              std::vector<MenuPage>& pages = m_State.Menu();
                              pages.erase(pages.begin() + static_cast<std::ptrdiff_t>(at));
                              m_Screens.Pop();
                          },
                          .sure = own ? "Tap again to remove this page" : "" });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void MenuScreens::ShowPageDevices(SetupView& view, size_t at)
{
    const size_t count = m_State.MenuNow()[at].devices.size();
    view.title = Dressed(m_State.MenuNow()[at]).name;
    view.note = [count]
    {
        return std::string(count == 0 ? "Nothing here yet. Choose devices for it."
                                      : "Tap a device to replace it. Arrows move it, the cross takes it off.");
    };
    view.actions[0] = { .text = "Choose devices",
                        .run = [this, at]
                        {
                            m_Picker.PickIds("Choose devices", Use::Tile, kMaxPageDevices,
                                             [this, at]() -> std::vector<std::string>&
                                             { return m_State.Menu()[at].devices; });
                        } };
    view.count = static_cast<int>(count);
    view.row = [this, at](int i)
    {
        const std::vector<MenuPage> menu = m_State.MenuNow();
        const std::vector<std::string>& devices = menu[at].devices;
        const std::string& id = devices[static_cast<size_t>(i)];
        const ListedDevice* device = m_State.home.Find(id);
        return SetupRow{ .icon = device ? std::string(KindIcon(id, device->cls)) : std::string(KindIcon(id, {})),
                         .name = m_State.NameOf(id),
                         .note = device ? m_State.NoteOf(*device) : std::string(),
                         .end = SetupRow::End::Remove,
                         .up = i > 0,
                         .down = static_cast<size_t>(i) + 1 < devices.size() };
    };
    view.tap = [this, at](int i, RowTap where)
    {
        std::vector<std::string>& devices = m_State.Menu()[at].devices;
        if (where == RowTap::Row)
        {
            ReplaceDevice(at, static_cast<size_t>(i));
            return;
        }
        if (where == RowTap::Remove)
        {
            devices.erase(devices.begin() + i);
        }
        MoveBy(devices, static_cast<size_t>(i), where);
        m_Screens.Redraw();
    };
}

// Another device where this one is on the page: its tile keeps its place.
void MenuScreens::ReplaceDevice(size_t at, size_t which)
{
    const std::vector<std::string> now = m_State.MenuNow()[at].devices;
    if (which >= now.size())
    {
        return;
    }
    m_Picker.PickOne("Replace it with", Use::Tile, now[which], "Nothing: take it off the page",
                     [this, at, which](std::string id, std::string)
                     {
                         // Asked for once: each asking makes the list anew
                         MenuPage& page = m_State.Menu()[at];
                         std::vector<std::string>& devices = page.devices;
                         if (which >= devices.size() || id == devices[which])
                         {
                             return;
                         }
                         if (id.empty())
                         {
                             devices.erase(devices.begin() + static_cast<std::ptrdiff_t>(which));
                             return;
                         }
                         // As large as the one it replaces
                         auto& sizes = page.sizes;
                         if (const auto size = sizes.find(devices[which]); size != sizes.end())
                         {
                             const TileSize kept = size->second;
                             sizes.erase(size);
                             sizes[id] = kept;
                         }
                         devices[which] = std::move(id);
                         // Once on the page: where it was is free again
                         for (size_t d = devices.size(); d-- > 0;)
                         {
                             if (d != which && devices[d] == devices[which])
                             {
                                 devices.erase(devices.begin() + static_cast<std::ptrdiff_t>(d));
                             }
                         }
                     });
}

void MenuScreens::ShowNewPage(SetupView& view)
{
    view.title = "Add a page";
    const std::vector<MenuPage> menu = m_State.MenuNow();
    if (menu.size() >= kMaxPages)
    {
        view.note = [] { return std::string("The menu is full. Take a page off to add another."); };
        m_Screens.LinesOf(view, {});
        return;
    }
    view.note = [] { return std::string("It gets a button on the left. You can change it later."); };
    std::vector<SetupLine> lines;
    lines.push_back({ .row = { .icon = "plus",
                               .name = "A page of your own",
                               .note = "Name it, then choose what goes on it",
                               .end = SetupRow::End::Open },
                      .tap = [this](RowTap)
                      {
                          AddPage(
                              [this](size_t page)
                              {
                                  m_Screens.Swap([this, page](SetupView& v) { ShowPageDevices(v, page); });
                                  m_Picker.PickIds("Choose what goes on it", Use::Tile, kMaxPageDevices,
                                                   [this, page]() -> std::vector<std::string>&
                                                   { return m_State.Menu()[page].devices; });
                              });
                      } });
    // Ready made: every one of a kind, kept up to date as the home changes
    for (const MenuPage& page : KindPages(m_State.draft))
    {
        if (std::ranges::contains(menu, page.kind, &MenuPage::kind))
        {
            continue;
        }
        const MenuPage shown = Dressed(page);
        lines.push_back({ .row = { .icon = shown.icon,
                                   .name = shown.name,
                                   .note = "All of them, kept up to date",
                                   .value = std::format("{}", CountOf(m_State.draft, page.kind)) },
                          .tap = [this, page](RowTap)
                          {
                              AddToMenu(page);
                              m_Screens.Leave();
                          } });
    }
    // The cameras, when no page shows them yet
    const bool shown = std::ranges::any_of(
        menu, [](const MenuPage& page)
        { return std::ranges::any_of(page.devices, [](const std::string& id) { return DomainOf(id) == "camera"; }); });
    if (const std::vector<uint16_t> cameras = m_State.home.Pick(Use::Camera, {}); !shown && !cameras.empty())
    {
        lines.push_back({ .row = { .icon = "camera",
                                   .name = "Cameras",
                                   .note = "Each camera's picture",
                                   .value = std::format("{}", cameras.size()) },
                          .tap = [this, cameras](RowTap)
                          {
                              MenuPage page{ .kind = MenuPage::Kind::Own, .name = "Cameras", .icon = "camera" };
                              for (const uint16_t i : cameras)
                              {
                                  if (page.devices.size() < kMaxPageDevices)
                                  {
                                      page.devices.emplace_back(m_State.home.Devices()[i].id);
                                  }
                              }
                              AddToMenu(std::move(page));
                              m_Screens.Leave();
                          } });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

size_t MenuScreens::AddToMenu(MenuPage page)
{
    std::vector<MenuPage>& pages = m_State.Menu();
    // Over "More", which is best last
    const bool more = !pages.empty() && pages.back().kind == MenuPage::Kind::More;
    return static_cast<size_t>(pages.insert(pages.end() - (more ? 1 : 0), std::move(page)) - pages.begin());
}

void MenuScreens::AddPage(std::function<void(size_t)> then)
{
    m_Screens.Type("Name of the page", "Such as Garden or Laundry",
                   { .placeholder = "Garden",
                     .capital = true,
                     .done = [this, then = std::move(then)](const std::string& typed)
                     {
                         const size_t page = AddToMenu({ .kind = MenuPage::Kind::Own, .name = typed, .icon = "star" });
                         if (then)
                         {
                             then(page);
                             return;
                         }
                         m_Screens.Swap([this, page](SetupView& v) { ShowMenuPage(v, page); });
                     } });
}

}
