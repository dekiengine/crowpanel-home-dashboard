#include "common/Compact.h"

#include "setup/PlaceScreens.h"

#include "common/Style.h"
#include "ha/HomeSync.h"
#include "ha/NewDevices.h"
#include "ha/Places.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

namespace Home
{

void PlaceScreens::Place(const ListedDevice& device, size_t screens)
{
    const auto picked = std::make_shared<const ListedDevice>(device);
    m_Screens.Push([this, picked, screens](SetupView& v) { ShowPlaces(v, *picked, screens); });
}

void PlaceScreens::ShowPlaces(SetupView& view, const ListedDevice& device, size_t screens)
{
    const std::string name(device.name);
    const std::string id(device.id);
    view.title = "Where should it show?";
    view.leaves = true;
    view.live = true;
    view.note = [this, name] { return m_Screens.Trouble().empty() ? name : m_Screens.Trouble(); };

    std::vector<SetupLine> lines;
    if (m_State.rename)
    {
        lines.push_back({ .row = { .icon = "pencil",
                                   .name = "Name",
                                   .note = m_State.RenameNote(),
                                   .value = name,
                                   .end = m_State.away ? SetupRow::End::None : SetupRow::End::Open },
                          .tap = [this, id, name](RowTap) { m_State.rename(id, name); } });
    }
    // `add` puts it there; without one there is a reason in `value`
    const auto place = [&](std::string icon, std::string where, std::string value, std::function<void()> add)
    {
        SetupRow row{ .icon = std::move(icon), .name = where, .value = std::move(value) };
        if (!add)
        {
            lines.push_back({ .row = std::move(row) });
            return;
        }
        row.end = SetupRow::End::Open;
        lines.push_back({ .row = std::move(row),
                          .tap = [this, name, where, screens, add = std::move(add)](RowTap)
                          {
                              add();
                              m_State.added = std::format("{} now shows in {}.", name, where);
                              m_Screens.LeaveTo(screens);
                          } });
    };
    // In place of the only one
    const auto only = [&](std::string icon, std::string where, const std::string& now, auto into)
    {
        const bool there = now == id;
        place(
            std::move(icon), std::move(where),
            there         ? "Already there"
            : now.empty() ? std::string()
                          : "Instead of " + m_State.NameOf(now),
            there ? std::function<void()>() : [into, id] { into() = id; });
    };

    // Its room is its area in Home Assistant: here it only shows, or not
    const bool arrives = CanArrive(device) || Fits(device, Use::Temperature) || Fits(device, Use::Humidity);
    if (arrives)
    {
        const std::string_view own = m_State.home.RoomOf(device);
        const std::string where = own.empty() ? std::string("no room") : std::string(own);
        if (Shows(m_State.draft, id))
        {
            const std::string page = PageWith(m_State.draft, m_State.MenuNow(), id);
            const std::string loose =
                page.empty() ? std::string("On no page yet: pick one below") : std::format("On the page {}", page);
            lines.push_back(
                { .row = { .icon = "house",
                           .name = "In " + where,
                           .note = own.empty() ? loose + ". For a room, give it an area in Home Assistant"
                                               : std::string("Its area in Home Assistant: move it there") } });
            lines.push_back({ .row = { .icon = "close", .name = "Hide it" },
                              .tap =
                                  [this, name, id, screens](RowTap)
                              {
                                  HideDevice(m_State.draft, id);
                                  m_State.added = std::format("{} is hidden.", name);
                                  m_Screens.LeaveTo(screens);
                              },
                              .sure = "Tap again to hide it" });
        }
        else
        {
            lines.push_back({ .row = { .icon = "house",
                                       .name = own.empty() ? std::string("Show it") : "Show it in " + where,
                                       .note = own.empty() ? "On the page of its kind" : "Its area in Home Assistant",
                                       .end = SetupRow::End::Open },
                              .tap = [this, name, id, screens](RowTap)
                              {
                                  ShowDevice(m_State.draft, m_State.home, id);
                                  m_State.added = std::format("{} is on the panel now.", name);
                                  m_Screens.LeaveTo(screens);
                              } });
        }
    }
    if (Fits(device, Use::Scene))
    {
        const bool there = std::ranges::contains(m_State.draft.scenes, id, &ScenePlan::entity);
        const bool full = m_State.draft.scenes.size() >= kMaxScenes;
        place(
            "spark", "the scene buttons",
            there  ? "Already there"
            : full ? "Full"
                   : "",
            there || full ? std::function<void()>() : [this, name, id]
                { m_State.draft.scenes.push_back({ .name = name, .entity = id }); });
    }
    struct Single
    {
        Use use;
        std::string_view icon;
        std::string_view where;
        std::string HomeSetup::* field;
    };
    for (const Single& single : { Single{ Use::Weather, "cloud_sun", "the top of the screen", &HomeSetup::weather },
                                  Single{ Use::Vacuum, "vacuum", "the top of the screen", &HomeSetup::vacuum },
                                  Single{ Use::Lock, "lock", "the top of the screen", &HomeSetup::lock } })
    {
        if (Fits(device, single.use))
        {
            only(std::string(single.icon), std::string(single.where), m_State.draft.*single.field,
                 [this, field = single.field]() -> std::string& { return m_State.draft.*field; });
        }
    }

    // Home and somebody's own pages take anything
    std::vector<MenuPage> menu = m_State.MenuNow();
    for (size_t p = 0; p < menu.size(); ++p)
    {
        if (menu[p].IsBoard())
        {
            const MenuPage page = HomePage(m_State.draft, Dressed(menu[p]));
            const bool there = std::ranges::contains(page.devices, id);
            const bool full = page.devices.size() >= kMaxPageDevices;
            place(
                page.icon, page.name,
                there  ? "Already there"
                : full ? "Full"
                       : "",
                there || full ? std::function<void()>() : [this, p, id]
                    {
                        m_State.Menu();
                        PutOn(m_State.draft, p, id);
                    });
        }
    }
    if (menu.size() < kMaxPages)
    {
        lines.push_back({ .row = { .icon = "plus", .name = "A new page", .end = SetupRow::End::Open },
                          .tap = [this, name, id, screens](RowTap)
                          {
                              m_Menu.AddPage(
                                  [this, name, id, screens](size_t page)
                                  {
                                      PutOn(m_State.draft, page, id);
                                      m_State.added =
                                          std::format("{} now shows in {}.", name, m_State.Menu()[page].name);
                                      m_Screens.LeaveTo(screens);
                                  });
                          } });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

}
