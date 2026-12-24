#include "setup/RoomScreens.h"

#include "common/Style.h"
#include "ha/Places.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

namespace Home
{

// Only those of the room's area; all of them where the panel does not follow
// the home yet
std::optional<std::string> RoomScreens::AreaOf(size_t at) const
{
    const std::string& area = m_State.draft.rooms[at].area;
    return area.empty() ? std::nullopt : std::optional(area);
}

void RoomScreens::ShowRooms(SetupView& view)
{
    view.title = "Rooms";
    view.note = []
    { return std::string("The areas of Home Assistant. Tap one for how it shows; the arrows move it."); };
    view.count = static_cast<int>(m_State.draft.rooms.size());
    view.row = [this](int i)
    {
        const RoomPlan& room = m_State.draft.rooms[static_cast<size_t>(i)];
        const size_t others = room.devices.size() + (room.climate.empty() ? 0 : 1);
        const std::string lights = room.lights.empty() ? std::string() : Counted(room.lights.size(), "light", "lights");
        const std::string rest =
            lights.empty() ? Counted(others, "device", "devices") : Counted(others, "other device", "other devices");
        return SetupRow{ .name = room.name,
                         .note =
                             others == 0 && !lights.empty() ? lights : lights + (lights.empty() ? "" : " · ") + rest,
                         .value = room.floor,
                         .end = SetupRow::End::Open,
                         .up = i > 0,
                         .down = i + 1 < static_cast<int>(m_State.draft.rooms.size()) };
    };
    view.tap = [this](int i, RowTap where)
    {
        const auto room = static_cast<size_t>(i);
        if (where == RowTap::Row)
        {
            m_Screens.Push([this, room](SetupView& v) { ShowRoom(v, room); });
            return;
        }
        MoveBy(m_State.draft.rooms, room, where);
        m_Screens.Refresh();
    };
}

void RoomScreens::ShowRoom(SetupView& view, size_t at)
{
    if (at >= m_State.draft.rooms.size())
    {
        ShowRooms(view);
        return;
    }
    const RoomPlan& room = m_State.draft.rooms[at];
    view.title = room.name;
    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    const auto open = [&lines](std::string icon, std::string name, std::string value, std::function<void()> run)
    {
        lines.push_back(
            { .row = { .icon = std::move(icon), .name = std::move(name), .value = std::move(value), .end = End::Open },
              .tap = [run = std::move(run)](RowTap) { run(); } });
    };
    // Its name, its level and what is in it are Home Assistant's
    lines.push_back({ .row = { .icon = "house",
                               .name = room.floor.empty() ? room.name : room.name + " · " + room.floor,
                               .note = "An area of Home Assistant: name it, and move devices in or out, there" } });
    open("picture", "Picture", std::string(PictureName(room.picture)),
         [this, at]
         {
             m_Screens.Push(
                 [this, at](SetupView& v)
                 {
                     v.kind = SetupView::Kind::RoomPictures;
                     v.title = "Picture";
                     v.icon = m_State.draft.rooms[at].picture;
                     v.pickIcon = [this, at](const std::string& picked) { m_State.draft.rooms[at].picture = picked; };
                 });
         });
    // Those of this area, to show or not
    open("bulb", "Lights shown", m_State.NamesOf(room.lights),
         [this, at]
         {
             m_Picker.PickIds(
                 "Lights shown", Use::Light, kMaxRoomLights,
                 [this, at]() -> std::vector<std::string>& { return m_State.draft.rooms[at].lights; }, AreaOf(at));
         });
    open("plug", "Other devices shown", m_State.NamesOf(room.devices),
         [this, at]
         {
             m_Picker.PickIds(
                 "Other devices shown", Use::InRoom, kMaxRoomDevices,
                 [this, at]() -> std::vector<std::string>& { return m_State.draft.rooms[at].devices; }, AreaOf(at));
         });
    const auto one = [&](std::string icon, std::string name, Use use, std::string RoomPlan::* field, std::string none)
    {
        open(std::move(icon), name, (room.*field).empty() ? none : m_State.NameOf(room.*field),
             [this, at, name, use, field, none]
             {
                 m_Picker.PickOne(
                     name, use, m_State.draft.rooms[at].*field, none,
                     [this, at, field, use](std::string id, std::string)
                     {
                         RoomPlan& plan = m_State.draft.rooms[at];
                         // A thermostat that is the room's no more is one of its devices
                         if (use == Use::Climate)
                         {
                             std::erase(plan.devices, id);
                             if (!id.empty() && !(plan.*field).empty() && plan.*field != id &&
                                 plan.devices.size() < kMaxRoomDevices)
                             {
                                 plan.devices.push_back(plan.*field);
                             }
                         }
                         plan.*field = std::move(id);
                     },
                     AreaOf(at));
             });
    };
    one("flame", "Thermostat on its tile", Use::Climate, &RoomPlan::climate, "None");
    const std::string own = room.climate.empty() ? "None" : "The thermostat's own";
    one("thermo", "Temperature sensor", Use::Temperature, &RoomPlan::temperature, own);
    one("drop", "Humidity sensor", Use::Humidity, &RoomPlan::humidity, own);
    m_Screens.LinesOf(view, std::move(lines));
}

}
