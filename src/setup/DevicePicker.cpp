#include "setup/DevicePicker.h"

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

void DevicePicker::PickMany(Many many)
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
        [this, state](SetupView& view)
        {
            view.title = state->many.title;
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
                state->order = m_State.home.Pick(state->many.use, state->search);
                if (state->many.area)
                {
                    std::erase_if(state->order,
                                  [&](uint16_t i) { return m_State.home.Devices()[i].room != *state->many.area; });
                }
                // What somebody can use comes before what only tells something
                std::ranges::stable_partition(state->order,
                                              [&](uint16_t i) { return !OnlyTells(m_State.home.Devices()[i]); });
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
            const auto found = [this, state](const std::string& typed)
            {
                std::vector<uint16_t> order = m_State.home.Pick(state->many.use, typed);
                if (state->many.area)
                {
                    std::erase_if(order,
                                  [&](uint16_t i) { return m_State.home.Devices()[i].room != *state->many.area; });
                }
                return order;
            };
            view.search = SetupSearch{ .text = state->search,
                                       .hint = "Search devices",
                                       .open = [this, state, found]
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
                                       .clear = [this, state]
                                       {
                                           state->search.clear();
                                           state->sorted = false;
                                           m_Screens.RedrawFromTop();
                                       } };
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
    m_Screens.Push(
        [=, this](SetupView& view)
        {
            view.title = title;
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
            const auto order = std::make_shared<std::vector<uint16_t>>(m_State.home.Pick(use, {}));
            if (area)
            {
                std::erase_if(*order, [&](uint16_t i) { return m_State.home.Devices()[i].room != *area; });
            }
            // The one picked now first
            std::ranges::stable_partition(*order, [&](uint16_t i) { return m_State.home.Devices()[i].id == now; });
            if (order->empty())
            {
                view.note = [] { return std::string("Home Assistant has none."); };
            }
            view.count = static_cast<int>(order->size()) + 1;
            view.row = [this, order, now, none](int i)
            {
                if (i == 0)
                {
                    return SetupRow{ .icon = "close", .name = none, .end = SetupRow::End::Tick, .ticked = now.empty() };
                }
                const ListedDevice& device = m_State.home.Devices()[(*order)[static_cast<size_t>(i - 1)]];
                return SetupRow{ .icon = std::string(KindIcon(device.id, device.cls)),
                                 .name = m_State.NameOf(device),
                                 .note = m_State.NoteOf(device),
                                 .end = SetupRow::End::Tick,
                                 .ticked = device.id == now };
            };
            view.tap = [this, order, picked](int i, RowTap)
            {
                if (i == 0)
                {
                    picked({}, {});
                }
                else
                {
                    const ListedDevice& device = m_State.home.Devices()[(*order)[static_cast<size_t>(i - 1)]];
                    picked(std::string(device.id), m_State.NameOf(device));
                }
                m_Screens.Leave();
            };
        });
}

}
