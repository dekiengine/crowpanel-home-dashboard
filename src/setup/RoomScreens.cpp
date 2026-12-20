#include "setup/RoomScreens.h"

#include "common/Style.h"
#include "ha/Cards.h"
#include "ha/Places.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

namespace Home
{

void RoomScreens::ShowRooms(SetupView& view)
{
    view.title = "Rooms";
    view.note = [] { return std::string("Tap a room to change what is in it. The arrows move it."); };
    if (m_State.draft.rooms.size() < kMaxRooms)
    {
        view.actions[0] = { .text = "Add a room", .run = [this] { AddRoom(); } };
    }
    view.count = static_cast<int>(m_State.draft.rooms.size());
    view.row = [this](int i)
    {
        const RoomPlan& room = m_State.draft.rooms[static_cast<size_t>(i)];
        const size_t others = room.devices.size() + (room.climate.empty() ? 0 : 1);
        return SetupRow{ .name = room.name,
                         .note = Counted(room.lights.size(), "light", "lights") + " · " +
                                 Counted(others, "other device", "other devices"),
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
    open("pencil", "Name", room.name,
         [this, at]
         {
             m_Screens.Type("Name of the room", "",
                            { .placeholder = "Kitchen",
                              .text = m_State.draft.rooms[at].name,
                              .capital = true,
                              .next = "OK",
                              .done = [this, at](const std::string& typed)
                              {
                                  m_State.draft.rooms[at].name = typed;
                                  m_Screens.Pop();
                              } });
         });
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
    open("bulb", "Lights", m_State.NamesOf(room.lights),
         [this, at]
         {
             m_Picker.PickIds("Lights", Use::Light, kMaxRoomLights,
                              [this, at]() -> std::vector<std::string>& { return m_State.draft.rooms[at].lights; });
         });
    open("plug", "Other devices", m_State.NamesOf(room.devices),
         [this, at]
         {
             m_Picker.PickIds("Other devices", Use::Tile, kMaxRoomDevices,
                              [this, at]() -> std::vector<std::string>& { return m_State.draft.rooms[at].devices; });
         });
    const auto one = [&](std::string icon, std::string name, Use use, std::string RoomPlan::* field, std::string none)
    {
        open(std::move(icon), name, (room.*field).empty() ? none : m_State.NameOf(room.*field),
             [this, at, name, use, field, none]
             {
                 m_Picker.PickOne(name, use, m_State.draft.rooms[at].*field, none,
                                  [this, at, field](std::string id, std::string)
                                  { m_State.draft.rooms[at].*field = std::move(id); });
             });
    };
    one("flame", "Thermostat", Use::Climate, &RoomPlan::climate, "None");
    const std::string own = room.climate.empty() ? "None" : "The thermostat's own";
    one("thermo", "Temperature sensor", Use::Temperature, &RoomPlan::temperature, own);
    one("drop", "Humidity sensor", Use::Humidity, &RoomPlan::humidity, own);
    open("house", "Level", room.floor.empty() ? "None" : room.floor,
         [this, at] { m_Screens.Push([this, at](SetupView& v) { ShowLevels(v, at); }); });
    lines.push_back({ .row = { .icon = "close", .name = "Remove this room" },
                      .tap =
                          [this, at](RowTap)
                      {
                          m_State.draft.rooms.erase(m_State.draft.rooms.begin() + static_cast<std::ptrdiff_t>(at));
                          m_Screens.Leave();
                      },
                      .sure = "Tap again to remove this room" });
    m_Screens.LinesOf(view, std::move(lines));
}

void RoomScreens::ShowLevels(SetupView& view, size_t at)
{
    view.title = "Level";
    view.note = [] { return std::string("Only if your home has several, such as Upstairs"); };
    std::vector<std::string> levels{ "" };
    for (const RoomPlan& room : m_State.draft.rooms)
    {
        if (!std::ranges::contains(levels, room.floor))
        {
            levels.push_back(room.floor);
        }
    }
    std::vector<SetupLine> lines;
    for (const std::string& level : levels)
    {
        lines.push_back({ .row = { .name = level.empty() ? "None" : level,
                                   .end = SetupRow::End::Tick,
                                   .ticked = level == m_State.draft.rooms[at].floor },
                          .tap = [this, at, level](RowTap)
                          {
                              m_State.draft.rooms[at].floor = level;
                              m_Screens.Pop();
                          } });
    }
    lines.push_back({ .row = { .icon = {}, .name = "Another one", .end = SetupRow::End::Open },
                      .tap = [this, at](RowTap)
                      {
                          m_Screens.Type("Name of the level", "Such as Upstairs",
                                         { .placeholder = "Upstairs",
                                           .capital = true,
                                           .next = "OK",
                                           .done = [this, at](const std::string& typed)
                                           {
                                               m_State.draft.rooms[at].floor = typed;
                                               m_Screens.Pop();
                                               m_Screens.Pop();
                                           } });
                      } });
    m_Screens.LinesOf(view, std::move(lines));
}

void RoomScreens::AddRoom(const std::string& floor)
{
    m_Screens.Type(
        "Name of the room", "Such as Kitchen",
        { .placeholder = "Kitchen",
          .capital = true,
          .done = [this, floor](const std::string& typed)
          {
              m_State.draft.rooms.push_back(
                  { .name = typed, .floor = floor, .lights = {}, .climate = {}, .temperature = {}, .humidity = {} });
              const size_t room = m_State.draft.rooms.size() - 1;
              m_Screens.Swap([this, room](SetupView& v) { ShowRoom(v, room); });
          } });
}

}
