#include "common/Compact.h"

#include "setup/DevicePicker.h"

#include "common/Style.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "ha/Words.h"

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <utility>

namespace Home
{

namespace
{
// About what the screen has at once: more than this is a list to scroll
constexpr size_t kShortList = 8;

// The kinds as somebody fills a page: what has more to show than a name first,
// and what it shows then
struct PageGroup
{
    Group group;
    std::string_view says{};
};
constexpr std::array<PageGroup, kGroups> kPageGroups{ {
    { Group::Media, "The cover, the title and the buttons" },
    { Group::Cameras, "What they see now" },
    { Group::Energy, "Energy today, power now and other meters" },
    { Group::Lights },
    { Group::Blinds },
    { Group::Switches },
    { Group::Climate },
    { Group::Locks },
    { Group::Helpers },
    { Group::Openings },
    { Group::Rooms },
    { Group::Scenes },
    { Group::Rest },
} };
}

std::vector<uint16_t> DevicePicker::Those(Use use, const std::optional<std::string>& area, std::optional<Group> group,
                                          std::string_view search) const
{
    const std::vector<ListedDevice>& devices = m_State.home.Devices();
    std::vector<uint16_t> order = m_State.home.Pick(use, search);
    std::erase_if(order, [&](uint16_t i)
                  { return (area && devices[i].room != *area) || (group && GroupOf(devices[i]) != *group); });
    std::ranges::stable_sort(order, {}, [&devices](uint16_t i) { return GroupOf(devices[i]); });
    return order;
}

std::vector<uint16_t> DevicePicker::Those(const Many& many, std::optional<Group> group, std::string_view search) const
{
    const std::vector<ListedDevice>& devices = m_State.home.Devices();
    std::vector<uint16_t> order = Those(many.use, many.area, group, search);
    if (!many.only.empty())
    {
        std::erase_if(order, [&](uint16_t i) { return !std::ranges::contains(many.only, devices[i].id); });
    }
    if (many.page)
    {
        // What is large on a page, over the other meters
        std::ranges::stable_partition(order, [&](uint16_t i) { return devices[i].id == m_State.draft.power; });
        std::ranges::stable_partition(order, [&](uint16_t i) { return IsOurs(devices[i].id); });
    }
    return order;
}

std::vector<SetupLine> DevicePicker::KindLines(const std::vector<uint16_t>& order,
                                               const std::function<bool(std::string_view)>& has,
                                               const std::function<void(Group)>& open, bool page) const
{
    struct Count
    {
        size_t all = 0;
        size_t ticked = 0;
    };
    std::array<Count, kGroups> counts{};
    for (const uint16_t i : order)
    {
        const ListedDevice& device = m_State.home.Devices()[i];
        Count& count = counts[static_cast<size_t>(GroupOf(device))];
        ++count.all;
        count.ticked += has && has(device.id) ? 1 : 0;
    }
    std::vector<SetupLine> lines;
    if (order.size() <= kShortList)
    {
        return lines;
    }
    for (size_t g = 0; g < counts.size(); ++g)
    {
        const PageGroup& shown = page ? kPageGroups[g] : PageGroup{ .group = static_cast<Group>(g) };
        const Group group = shown.group;
        const Count& count = counts[static_cast<size_t>(group)];
        if (count.all == 0)
        {
            continue;
        }
        const std::string many = Counted(count.all, "device", "devices");
        lines.push_back({ .row = { .icon = std::string(GroupIcon(group)),
                                   .name = std::string(GroupName(group)),
                                   .note = shown.says.empty() ? many : std::string(shown.says),
                                   .value = count.ticked == 0 ? std::string()
                                            : page            ? std::format("{} here", count.ticked)
                                                              : std::format("{} picked", count.ticked),
                                   .end = SetupRow::End::Open },
                          .tap = [open, group](RowTap) { open(group); } });
    }
    if (lines.size() < 2)
    {
        lines.clear();
    }
    return lines;
}

void DevicePicker::PickMany(Many many)
{
    ShowMany(std::move(many), {});
}

void DevicePicker::PickForPage(size_t page)
{
    // Worked out once for each change: the list asks for every device
    const auto now = std::make_shared<std::vector<std::string>>(DevicesOn(m_State.draft, m_State.MenuNow()[page]));
    PickMany({ .title = "Show on " + Dressed(m_State.MenuNow()[page]).name,
               .use = Use::Tile,
               .most = kMaxPageDevices,
               .count = [now] { return now->size(); },
               .has = [now](std::string_view id) { return std::ranges::contains(*now, id); },
               .flip =
                   [this, page, now](const ListedDevice& device)
               {
                   m_State.Menu();
                   std::ranges::contains(*now, device.id) ? TakeOff(m_State.draft, page, device.id)
                                                          : PutOn(m_State.draft, page, device.id);
                   *now = DevicesOn(m_State.draft, m_State.draft.menu[page]);
               },
               .page = true });
}

void DevicePicker::AddFreshLine(std::vector<SetupLine>& lines, const Many& many)
{
    std::vector<std::string> fresh;
    std::ranges::copy_if(m_State.fresh, std::back_inserter(fresh),
                         [this](const std::string& id) { return m_State.home.Find(id) != nullptr; });
    if (fresh.empty())
    {
        return;
    }
    const std::string count = Counted(fresh.size(), "device", "devices");
    lines.insert(
        lines.begin(),
        { .row = { .icon = "star", .name = "New in Home Assistant", .note = count, .end = SetupRow::End::Open },
          .tap = [this, many, fresh](RowTap)
          {
              m_State.freshSeen = true;
              Many those = many;
              those.title = "New in Home Assistant";
              those.only = fresh;
              those.page = false;
              ShowMany(std::move(those), {});
          } });
}

// Until the home's devices are here; never without a way out.
void DevicePicker::ShowWait(SetupView& view)
{
    view.kind = SetupView::Kind::Message;
    view.leaves = true;
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this]
    { return m_Screens.Trouble().empty() ? std::string("Getting your devices...") : m_Screens.Trouble(); };
    if (view.warns)
    {
        // A screen that waits asks for them (SignInScreens::Shows)
        view.actions[0] = { .text = "Try again",
                            .run = [this]
                            {
                                m_Screens.Trouble().clear();
                                m_Screens.Redraw();
                            } };
    }
}

void DevicePicker::ShowMany(Many many, std::optional<Group> group)
{
    // The same for as long as the screen is open
    struct State
    {
        Many many;
        std::string search;
        std::vector<uint16_t> order;
        bool sorted = false;
    };
    const auto state = std::make_shared<State>(State{ .many = std::move(many), .search = {}, .order = {} });
    m_Screens.Push(
        [this, state, group](SetupView& view)
        {
            view.title = group ? std::string(GroupName(*group)) : state->many.title;
            if (m_State.home.Empty())
            {
                ShowWait(view);
                return;
            }
            if (!state->sorted)
            {
                state->sorted = true;
                state->order = Those(state->many, group, state->search);
                // Those picked first; they stay where they are while somebody taps
                std::ranges::stable_partition(state->order, [&](uint16_t i)
                                              { return state->many.has(m_State.home.Devices()[i].id); });
            }
            view.note = [state]
            {
                if (state->order.empty())
                {
                    return state->search.empty() ? std::string("Home Assistant has none.")
                                                 : std::string("Nothing found.");
                }
                const size_t n = state->many.count();
                if (state->many.page && n < state->many.most)
                {
                    return std::format("Tick what you want to see here. {} so far.", n);
                }
                return n >= state->many.most ? std::format("{} picked, and that is all that fit", n)
                                             : std::format("{} picked", n);
            };
            // Those that fit what is typed, of this list
            const auto found = [this, state, group](const std::string& typed)
            { return Those(state->many, group, typed); };
            view.search =
                SetupSearch{ .text = state->search,
                             .hint = group ? "Search these" : "Search devices",
                             .open =
                                 [this, state, found]
                             {
                                 m_Screens.Type("Search devices", "Part of its name, or its room",
                                                { .placeholder = "Lamp, window, kitchen",
                                                  .text = state->search,
                                                  .mayBeEmpty = true,
                                                  .next = "Show",
                                                  .done =
                                                      [this, state](const std::string& typed)
                                                  {
                                                      state->search = typed;
                                                      state->sorted = false;
                                                      m_Screens.Pop();
                                                      m_Screens.RedrawFromTop();
                                                  },
                                                  // The list narrows with every letter
                                                  .says =
                                                      [this, found](const std::string& typed)
                                                  {
                                                      if (typed.empty())
                                                      {
                                                          return std::string("Part of its name, or its room");
                                                      }
                                                      const std::vector<uint16_t> order = found(typed);
                                                      if (order.empty())
                                                      {
                                                          return std::string("Nothing found");
                                                      }
                                                      std::string says = std::format("{} found: ", order.size());
                                                      for (size_t i = 0; i < order.size() && i < 3; ++i)
                                                      {
                                                          says += (i > 0 ? ", " : "") +
                                                                  m_State.NameOf(m_State.home.Devices()[order[i]]);
                                                      }
                                                      return says + (order.size() > 3 ? "..." : "");
                                                  } });
                             },
                             .clear =
                                 [this, state]
                             {
                                 state->search.clear();
                                 state->sorted = false;
                                 m_Screens.RedrawFromTop();
                             } };
            if (!group && state->search.empty())
            {
                std::vector<SetupLine> kinds = KindLines(
                    state->order, state->many.has, [this, state](Group kind) { ShowMany(state->many, kind); },
                    state->many.page);
                if (!kinds.empty())
                {
                    if (state->many.page)
                    {
                        AddFreshLine(kinds, state->many);
                    }
                    m_Screens.LinesOf(view, std::move(kinds));
                    return;
                }
            }
            view.count = static_cast<int>(state->order.size());
            view.row = [this, state](int i)
            {
                const ListedDevice& device = m_State.home.Devices()[state->order[static_cast<size_t>(i)]];
                return SetupRow{ .icon = std::string(KindIcon(device.id, device.cls)),
                                 .name = m_State.NameOf(device),
                                 .note = m_State.NoteOf(device),
                                 .end = SetupRow::End::Tick,
                                 .ticked = state->many.has(device.id) };
            };
            view.tap = [this, state](int i, RowTap)
            {
                const ListedDevice& device = m_State.home.Devices()[state->order[static_cast<size_t>(i)]];
                if (state->many.has(device.id) || state->many.count() < state->many.most)
                {
                    state->many.flip(device);
                    m_Screens.Refresh();
                    m_Screens.RefreshNote();
                }
            };
        });
}

void DevicePicker::PickIds(std::string title, Use use, size_t most, std::function<std::vector<std::string>&()> ids,
                           std::optional<std::string> area)
{
    PickMany({ .title = std::move(title),
               .use = use,
               .most = most,
               .count = [ids] { return ids().size(); },
               .has = [ids](std::string_view id) { return std::ranges::contains(ids(), id); },
               .flip =
                   [ids](const ListedDevice& device)
               {
                   std::vector<std::string>& list = ids();
                   if (std::erase(list, device.id) == 0)
                   {
                       list.emplace_back(device.id);
                   }
               },
               .area = std::move(area) });
}

void DevicePicker::PickOne(std::string title, Use use, std::string now, std::string none,
                           std::function<void(std::string id, std::string name)> picked,
                           std::optional<std::string> area)
{
    ShowOne({ .title = std::move(title),
              .use = use,
              .now = std::move(now),
              .none = std::move(none),
              .picked = std::move(picked),
              .area = std::move(area),
              .under = m_Screens.Depth() },
            {});
}

void DevicePicker::ShowOne(One one, std::optional<Group> group)
{
    m_Screens.Push(
        [this, one = std::move(one), group](SetupView& view)
        {
            view.title = group ? std::string(GroupName(*group)) : one.title;
            // Tapping one is all there is to it
            view.leaves = m_Screens.AtFirst();
            if (m_State.home.Empty())
            {
                ShowWait(view);
                return;
            }
            const auto order = std::make_shared<std::vector<uint16_t>>(Those(one.use, one.area, group, {}));
            const auto take = [this, picked = one.picked, under = one.under](std::string id, std::string name)
            {
                // Copies: picking can take this screen away
                SetupScreens& screens = m_Screens;
                const size_t left = under;
                picked(std::move(id), std::move(name));
                screens.LeaveTo(left);
            };
            const SetupRow nothing{
                .icon = "close", .name = one.none, .end = SetupRow::End::Tick, .ticked = one.now.empty()
            };
            if (!group)
            {
                std::vector<SetupLine> kinds = KindLines(
                    *order, [now = one.now](std::string_view id) { return id == now; },
                    [this, one](Group kind) { ShowOne(one, kind); });
                if (!kinds.empty())
                {
                    kinds.insert(kinds.begin(), { .row = nothing, .tap = [take](RowTap) { take({}, {}); } });
                    m_Screens.LinesOf(view, std::move(kinds));
                    return;
                }
            }
            // The one picked now first
            std::ranges::stable_partition(*order, [&](uint16_t i) { return m_State.home.Devices()[i].id == one.now; });
            if (order->empty())
            {
                view.note = [] { return std::string("Home Assistant has none."); };
            }
            view.count = static_cast<int>(order->size()) + 1;
            view.row = [this, order, now = one.now, nothing](int i)
            {
                if (i == 0)
                {
                    return nothing;
                }
                const ListedDevice& device = m_State.home.Devices()[(*order)[static_cast<size_t>(i - 1)]];
                return SetupRow{ .icon = std::string(KindIcon(device.id, device.cls)),
                                 .name = m_State.NameOf(device),
                                 .note = m_State.NoteOf(device),
                                 .end = SetupRow::End::Tick,
                                 .ticked = device.id == now };
            };
            view.tap = [this, order, take](int i, RowTap)
            {
                if (i == 0)
                {
                    take({}, {});
                    return;
                }
                const ListedDevice& device = m_State.home.Devices()[(*order)[static_cast<size_t>(i - 1)]];
                take(std::string(device.id), m_State.NameOf(device));
            };
        });
}

}
