#include "setup/DevicePicker.h"

#include "common/Style.h"
#include "ha/Cards.h"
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

std::vector<SetupLine> DevicePicker::KindLines(const std::vector<uint16_t>& order,
                                               const std::function<bool(std::string_view)>& has,
                                               const std::function<void(Group)>& open) const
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
        if (counts[g].all == 0)
        {
            continue;
        }
        const Group group = static_cast<Group>(g);
        lines.push_back({ .row = { .icon = std::string(GroupIcon(group)),
                                   .name = std::string(GroupName(group)),
                                   .note = Counted(counts[g].all, "device", "devices"),
                                   .value = counts[g].ticked > 0 ? std::format("{} picked", counts[g].ticked) : "",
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
            // Tapping one goes on by itself
            view.leaves = state->many.one;
            if (m_State.home.Empty())
            {
                view.kind = SetupView::Kind::Message;
                view.warns = !m_Screens.Trouble().empty();
                view.note = [this]
                { return m_Screens.Trouble().empty() ? std::string("Getting your devices...") : m_Screens.Trouble(); };
                return;
            }
            if (!state->sorted)
            {
                state->sorted = true;
                state->order = Those(state->many.use, state->many.area, group, state->search);
                // Those picked first; they stay where they are while somebody taps
                std::ranges::stable_partition(
                    state->order,
                    [&](uint16_t i) { return state->many.has(m_State.home.Devices()[i].id) != state->many.one; });
            }
            view.note = [this, state]
            {
                if (state->order.empty())
                {
                    return state->search.empty() ? std::string("Home Assistant has none.")
                                                 : std::string("Nothing found.");
                }
                if (state->many.one)
                {
                    // Those it does not show yet are first
                    const bool all = state->many.has(m_State.home.Devices()[state->order.front()].id);
                    return all ? std::string("All of them are on the panel. A new one goes in Home Assistant first.")
                               : state->many.note;
                }
                const size_t n = state->many.count();
                return n >= state->many.most ? std::format("{} picked, and that is all that fit", n)
                                             : std::format("{} picked", n);
            };
            // Those that fit what is typed, of this list
            const auto found = [this, state, group](const std::string& typed)
            { return Those(state->many.use, state->many.area, group, typed); };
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
                // Ticked is what somebody picks here, not what the panel has
                std::vector<SetupLine> kinds = KindLines(state->order, state->many.one ? nullptr : state->many.has,
                                                         [this, state](Group kind) { ShowMany(state->many, kind); });
                if (!kinds.empty())
                {
                    m_Screens.LinesOf(view, std::move(kinds));
                    return;
                }
            }
            view.count = static_cast<int>(state->order.size());
            view.row = [this, state](int i)
            {
                const ListedDevice& device = m_State.home.Devices()[state->order[static_cast<size_t>(i)]];
                if (state->many.one)
                {
                    return SetupRow{ .icon = std::string(KindIcon(device.id, device.cls)),
                                     .name = m_State.NameOf(device),
                                     .note = m_State.NoteOf(device),
                                     .value = state->many.has(device.id) ? "On the panel" : "",
                                     .end = SetupRow::End::Open };
                }
                return SetupRow{ .icon = std::string(KindIcon(device.id, device.cls)),
                                 .name = m_State.NameOf(device),
                                 .note = m_State.NoteOf(device),
                                 .end = SetupRow::End::Tick,
                                 .ticked = state->many.has(device.id) };
            };
            view.tap = [this, state](int i, RowTap)
            {
                const ListedDevice& device = m_State.home.Devices()[state->order[static_cast<size_t>(i)]];
                if (state->many.one)
                {
                    // A copy: it can take this screen away
                    const auto flip = state->many.flip;
                    flip(device);
                    return;
                }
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
               .one = false,
               .note = {},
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
                view.kind = SetupView::Kind::Message;
                view.warns = !m_Screens.Trouble().empty();
                view.note = [this]
                { return m_Screens.Trouble().empty() ? std::string("Getting your devices...") : m_Screens.Trouble(); };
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
