#include "common/Compact.h"

#include "ha/HomeSync.h"

#include "ha/NewDevices.h"
#include "ha/Places.h"
#include "ha/Warnings.h"

#include <algorithm>
#include <utility>

namespace Home
{

namespace
{
char Small(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
}

bool SameName(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, {}, Small, Small);
}

bool In(const std::vector<std::string>& ids, std::string_view id)
{
    return std::ranges::find(ids, id) != ids.end();
}

// A garage door is no blind: opening all the blinds must leave it shut
bool IsBlind(const ListedDevice& device)
{
    return Fits(device, Use::Blind) && device.cls != "garage" && device.cls != "gate" && device.cls != "door";
}

// `now` in the order `before` had them; those it had not, after them
std::vector<std::string> InOrder(const std::vector<std::string>& before, std::vector<std::string> now, size_t most)
{
    std::vector<std::string> out;
    for (const std::string& id : before)
    {
        if (In(now, id) && !In(out, id))
        {
            out.push_back(id);
        }
    }
    for (std::string& id : now)
    {
        if (!In(out, id))
        {
            out.push_back(std::move(id));
        }
    }
    if (out.size() > most)
    {
        out.resize(most);
    }
    return out;
}

// What a room, the blinds or the loose ones show of the home's devices
std::vector<std::string> Shown(const HomeSetup& setup)
{
    std::vector<std::string> out;
    for (const RoomPlan& room : setup.rooms)
    {
        out.insert(out.end(), room.lights.begin(), room.lights.end());
        out.insert(out.end(), room.devices.begin(), room.devices.end());
        // The sensors of its tile too: "None" hides one
        for (const std::string* id : { &room.climate, &room.temperature, &room.humidity })
        {
            if (!id->empty())
            {
                out.push_back(*id);
            }
        }
    }
    for (const NamedEntity& blind : setup.blinds)
    {
        out.push_back(blind.entity);
    }
    out.insert(out.end(), setup.loose.begin(), setup.loose.end());
    return out;
}

// The room of `setup` that is the area `room`: by its id, or by its name where
// the panel never followed the home
const RoomPlan* RoomOf(const HomeSetup& setup, const ListedRoom& room)
{
    const auto byId = std::ranges::find(setup.rooms, room.id, &RoomPlan::area);
    if (byId != setup.rooms.end())
    {
        return &*byId;
    }
    const auto byName = std::ranges::find_if(setup.rooms, [&](const RoomPlan& plan)
                                             { return plan.area.empty() && SameName(plan.name, room.name); });
    return byName != setup.rooms.end() ? &*byName : nullptr;
}
}

HomeSetup Follow(const HomeSetup& setup, const HomeList& list)
{
    HomeSetup next = setup;
    next.follows = true;
    const std::vector<ListedDevice>& devices = list.Devices();
    const bool whole = list.IsWhole();
    const auto gone = [&](const std::string& id) { return whole && !id.empty() && !list.Find(id); };

    // What is hidden stays so while the home has it
    std::erase_if(next.hidden, gone);
    // The first time, what is in no area and was not on the panel stays off:
    // a home can have a lot that nobody ever gave a place. It comes by itself
    // once Home Assistant has it in an area
    std::erase_if(next.parked,
                  [&](const std::string& id)
                  {
                      const ListedDevice* device = list.Find(id);
                      return device ? !device->room.empty() : whole;
                  });
    if (!setup.follows)
    {
        const std::vector<std::string> had = setup.Entities();
        for (const ListedDevice& d : devices)
        {
            if (d.room.empty() && CanArrive(d) && !std::ranges::binary_search(had, d.id) && !In(next.parked, d.id) &&
                next.parked.size() < kMaxHidden)
            {
                next.parked.emplace_back(d.id);
            }
        }
    }
    const auto hidden = [&](std::string_view id) { return In(next.hidden, id) || In(next.parked, id); };

    // A level's name is worth its place only where there are several
    const bool levels = std::ranges::any_of(list.Rooms(), [&](const ListedRoom& r)
                                            { return !r.floor.empty() && r.floor != list.Rooms().front().floor; });
    std::vector<std::pair<const RoomPlan*, RoomPlan>> rooms;
    for (const ListedRoom& r : list.Rooms())
    {
        const RoomPlan* before = RoomOf(setup, r);
        RoomPlan room;
        room.area = std::string(r.id);
        room.name = std::string(r.name);
        room.floor = levels ? std::string(r.floor) : std::string();
        if (before)
        {
            room.size = before->size;
            room.order = before->order;
            room.sizes = before->sizes;
        }
        // The one on the room's tile: theirs while it is in the room, or the first
        const auto one = [&](Use use, const std::string& theirs)
        {
            const auto fits = [&](const ListedDevice& d) { return d.room == r.id && Fits(d, use) && !hidden(d.id); };
            const ListedDevice* kept = theirs.empty() ? nullptr : list.Find(theirs);
            if (kept && fits(*kept))
            {
                return theirs;
            }
            const auto found = std::ranges::find_if(devices, fits);
            return found != devices.end() ? std::string(found->id) : std::string();
        };
        room.climate = one(Use::Climate, before ? before->climate : std::string());
        room.temperature = one(Use::Temperature, before ? before->temperature : std::string());
        room.humidity = one(Use::Humidity, before ? before->humidity : std::string());
        std::vector<std::string> lights;
        std::vector<std::string> others;
        for (const ListedDevice& d : devices)
        {
            if (d.room != r.id || d.id == room.climate || hidden(d.id))
            {
                continue;
            }
            if (Fits(d, Use::Light))
            {
                lights.emplace_back(d.id);
            }
            else if (Fits(d, Use::InRoom))
            {
                others.emplace_back(d.id);
            }
        }
        room.lights = InOrder(before ? before->lights : std::vector<std::string>(), std::move(lights), kMaxRoomLights);
        room.devices =
            InOrder(before ? before->devices : std::vector<std::string>(), std::move(others), kMaxRoomDevices);
        const bool empty =
            room.lights.empty() && room.climate.empty() && room.temperature.empty() && room.devices.empty();
        if (!empty)
        {
            rooms.emplace_back(before, std::move(room));
        }
    }
    // As somebody ordered them; a new one after them
    next.rooms.clear();
    for (const RoomPlan& before : setup.rooms)
    {
        const auto found = std::ranges::find(rooms, &before, &std::pair<const RoomPlan*, RoomPlan>::first);
        if (found != rooms.end() && next.rooms.size() < kMaxRooms)
        {
            next.rooms.push_back(found->second);
        }
    }
    for (const auto& [before, room] : rooms)
    {
        if (!before && next.rooms.size() < kMaxRooms)
        {
            next.rooms.push_back(room);
        }
    }

    // In no area: on the page of their kind. A blind is on the blinds' page
    // wherever it is
    std::vector<std::string> loose;
    std::vector<NamedEntity> blinds;
    for (const NamedEntity& blind : setup.blinds)
    {
        const ListedDevice* device = list.Find(blind.entity);
        // Also a garage door somebody put with the blinds
        if (device && Fits(*device, Use::Blind) && !hidden(device->id) && blinds.size() < kMaxBlinds)
        {
            blinds.push_back({ .name = std::string(device->name), .entity = blind.entity });
        }
    }
    for (const ListedDevice& d : devices)
    {
        if (hidden(d.id))
        {
            continue;
        }
        const bool has = std::ranges::find(blinds, d.id, &NamedEntity::entity) != blinds.end();
        if (IsBlind(d) && !has && blinds.size() < kMaxBlinds)
        {
            blinds.push_back({ .name = std::string(d.name), .entity = std::string(d.id) });
        }
        const bool placed =
            !d.room.empty() && std::ranges::find(next.rooms, d.room, &RoomPlan::area) != next.rooms.end();
        if (!placed && CanArrive(d) && !IsBlind(d))
        {
            loose.emplace_back(d.id);
        }
    }
    next.blinds = std::move(blinds);
    next.loose = InOrder(setup.loose, std::move(loose), kMaxLoose);
    // Nobody has put this home's devices in areas: one room to begin with
    if (next.rooms.empty())
    {
        const auto before = std::ranges::find_if(setup.rooms, [](const RoomPlan& room) { return room.area.empty(); });
        RoomPlan room;
        room.name = "Home";
        if (before != setup.rooms.end())
        {
            room.size = before->size;
            room.order = before->order;
            room.sizes = before->sizes;
        }
        std::vector<std::string> rest;
        for (std::string& id : next.loose)
        {
            const std::string_view domain = DomainOf(id);
            if (domain == "light" && room.lights.size() < kMaxRoomLights)
            {
                room.lights.push_back(std::move(id));
            }
            else if (domain == "climate" && room.climate.empty())
            {
                room.climate = std::move(id);
            }
            else
            {
                rest.push_back(std::move(id));
            }
        }
        if (!room.lights.empty() || !room.climate.empty())
        {
            next.rooms.push_back(std::move(room));
            next.loose = std::move(rest);
        }
    }

    // Hidden or not: that a tile is not wanted says nothing of a leak
    std::vector<NamedEntity> alarms;
    for (const ListedDevice& d : devices)
    {
        if (DangerOf(d.id, d.cls) && alarms.size() < kMaxAlarms)
        {
            alarms.push_back({ .name = std::string(list.RoomOf(d)), .entity = std::string(d.id) });
        }
    }
    if (whole || !alarms.empty())
    {
        next.alarms = std::move(alarms);
    }
    std::erase_if(next.muted, gone);

    // What the home has no more leaves the pages and the buttons. Not what the
    // house draws or used today: the energy page can name what the list has not
    const auto left = [&](const std::string& id) { return !IsOurs(id) && id != next.power && gone(id); };
    for (MenuPage& page : next.menu)
    {
        std::erase_if(page.devices, left);
        std::erase_if(page.sizes, [&](const auto& size) { return left(size.first); });
    }
    std::erase_if(next.scenes, [&](const ScenePlan& scene) { return gone(scene.entity); });
    for (ScenePlan& scene : next.scenes)
    {
        const ListedDevice* device = scene.entity.empty() ? nullptr : list.Find(scene.entity);
        if (device)
        {
            scene.name = std::string(device->name);
        }
    }
    for (std::string* id :
         { &next.media, &next.weather, &next.vacuum, &next.lock, &next.doorbell, &next.camera, &next.todo })
    {
        if (gone(*id))
        {
            id->clear();
        }
    }
    if (const auto todo = std::ranges::find_if(devices, [](const ListedDevice& d) { return DomainOf(d.id) == "todo"; });
        next.todo.empty() && todo != devices.end())
    {
        next.todo = todo->id;
    }
    JoinPages(setup, next);
    return next;
}

void KeepHidden(const HomeSetup& before, HomeSetup& after)
{
    const std::vector<std::string> now = Shown(after);
    for (const std::string& id : Shown(before))
    {
        if (!In(now, id) && !In(after.hidden, id) && after.hidden.size() < kMaxHidden)
        {
            after.hidden.push_back(id);
        }
    }
    std::erase_if(after.hidden, [&](const std::string& id) { return In(now, id); });
    std::erase_if(after.parked, [&](const std::string& id) { return In(now, id); });
}

void HideDevice(HomeSetup& setup, std::string_view id)
{
    for (RoomPlan& room : setup.rooms)
    {
        std::erase(room.lights, id);
        std::erase(room.devices, id);
        for (std::string* one : { &room.climate, &room.temperature, &room.humidity })
        {
            if (*one == id)
            {
                one->clear();
            }
        }
    }
    std::erase_if(setup.blinds, [id](const NamedEntity& blind) { return blind.entity == id; });
    std::erase(setup.loose, id);
    std::erase(setup.parked, id);
    if (!In(setup.hidden, id) && setup.hidden.size() < kMaxHidden)
    {
        setup.hidden.emplace_back(id);
    }
}

void ShowDevice(HomeSetup& setup, const HomeList& list, std::string_view id)
{
    std::erase(setup.hidden, id);
    std::erase(setup.parked, id);
    const ListedDevice* device = list.Find(id);
    if (!device || Shows(setup, id))
    {
        return;
    }
    if (IsBlind(*device) && setup.blinds.size() < kMaxBlinds)
    {
        setup.blinds.push_back({ .name = std::string(device->name), .entity = std::string(id) });
    }
    const auto area = std::ranges::find(list.Rooms(), device->room, &ListedRoom::id);
    if (device->room.empty() || area == list.Rooms().end())
    {
        if (CanArrive(*device) && !IsBlind(*device) && setup.loose.size() < kMaxLoose)
        {
            setup.loose.emplace_back(id);
        }
        return;
    }
    auto room = std::ranges::find(setup.rooms, device->room, &RoomPlan::area);
    if (room == setup.rooms.end())
    {
        // All of that area was hidden: it is a room again
        if (setup.rooms.size() >= kMaxRooms)
        {
            return;
        }
        RoomPlan plan;
        plan.area = std::string(area->id);
        plan.name = std::string(area->name);
        setup.rooms.push_back(std::move(plan));
        room = setup.rooms.end() - 1;
    }
    if (Fits(*device, Use::Light) && room->lights.size() < kMaxRoomLights)
    {
        room->lights.emplace_back(id);
    }
    else if (Fits(*device, Use::Temperature) || Fits(*device, Use::Humidity))
    {
        (Fits(*device, Use::Temperature) ? room->temperature : room->humidity) = std::string(id);
    }
    else if (Fits(*device, Use::InRoom) && room->devices.size() < kMaxRoomDevices)
    {
        room->devices.emplace_back(id);
    }
}

bool Shows(const HomeSetup& setup, std::string_view id)
{
    return In(Shown(setup), id);
}

std::vector<std::string> Differences(const HomeSetup& before, const HomeSetup& after, const HomeList& list)
{
    std::vector<std::string> out;
    const auto name = [&](const std::string& id)
    {
        const ListedDevice* device = list.Find(id);
        return device ? std::string(device->name) : id;
    };
    // The room a device is in: its name; empty for none
    const auto roomOf = [](const HomeSetup& setup, const std::string& id)
    {
        for (const RoomPlan& room : setup.rooms)
        {
            if (In(room.lights, id) || In(room.devices, id) || room.climate == id)
            {
                return room.name;
            }
        }
        return std::string();
    };
    const auto has = [](const HomeSetup& setup, std::string_view room)
    { return std::ranges::any_of(setup.rooms, [&](const RoomPlan& plan) { return SameName(plan.name, room); }); };
    for (const RoomPlan& room : before.rooms)
    {
        const auto same = std::ranges::find_if(after.rooms, [&](const RoomPlan& plan)
                                               { return !plan.area.empty() && plan.area == room.area; });
        if (same != after.rooms.end() && same->name != room.name)
        {
            out.push_back("Room named anew: " + room.name + " is " + same->name);
        }
        else if (same == after.rooms.end() && !has(after, room.name))
        {
            out.push_back("Room gone: " + room.name);
        }
    }
    for (const RoomPlan& room : after.rooms)
    {
        const bool was = std::ranges::any_of(
            before.rooms, [&](const RoomPlan& plan)
            { return (!plan.area.empty() && plan.area == room.area) || SameName(plan.name, room.name); });
        if (!was)
        {
            out.push_back("New room: " + room.name);
        }
    }
    const std::vector<std::string> shown = Shown(before);
    const std::vector<std::string> now = Shown(after);
    for (const std::string& id : now)
    {
        const std::string room = roomOf(after, id);
        if (!In(shown, id))
        {
            out.push_back("New" + (room.empty() ? std::string() : " in " + room) + ": " + name(id));
        }
        else if (!SameName(roomOf(before, id), room) && !roomOf(before, id).empty())
        {
            out.push_back((room.empty() ? "In no room now: " : "Now in " + room + ": ") + name(id) + " (was in " +
                          roomOf(before, id) + ")");
        }
    }
    for (const std::string& id : shown)
    {
        if (!In(now, id))
        {
            out.push_back("Gone: " + name(id));
        }
    }
    for (const NamedEntity& blind : after.blinds)
    {
        const auto was = std::ranges::find(before.blinds, blind.entity, &NamedEntity::entity);
        if (was != before.blinds.end() && was->name != blind.name)
        {
            out.push_back("Blind named anew: " + was->name + " is " + blind.name);
        }
    }
    std::ranges::sort(out);
    const auto twice = std::ranges::unique(out);
    out.erase(twice.begin(), twice.end());
    return out;
}

}
