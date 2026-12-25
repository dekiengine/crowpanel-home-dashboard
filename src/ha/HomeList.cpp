#include "common/Compact.h"

#include "ha/HomeList.h"

#include "ha/HomeRename.h"

#include "ha/HomeSync.h"

#include "ha/Messages.h"
#include "net/WebSocket.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <thread>
#include <utility>

namespace Home
{

namespace
{
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

char Low(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
}

// `text` as somebody types it without looking for the right key: small
// letters, and the accents of the western languages off, so that "lampara"
// finds "Lámpara". Into `out`, which holds `most`; the count written.
size_t Plain(std::string_view text, char* out, size_t most)
{
    // The letters from U+00C0 on, by their second byte less 0x80; a blank for
    // those that are no letter with an accent
    static constexpr std::string_view kBase = "aaaaaa ceeeeiiii nooooo ouuuuy  aaaaaa ceeeeiiii nooooo ouuuuy y";
    size_t count = 0;
    for (size_t i = 0; i < text.size() && count < most; ++i)
    {
        const auto c = static_cast<unsigned char>(text[i]);
        const unsigned next = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : 0u;
        if (c == 0xC3 && next >= 0x80 && next <= 0xBF && kBase[next - 0x80] != ' ')
        {
            out[count++] = kBase[next - 0x80];
            ++i;
        }
        else
        {
            out[count++] = Low(text[i]);
        }
    }
    return count;
}

bool Has(std::string_view text, std::string_view word)
{
    // Longer than any name the panel shows; no memory is asked for, as a
    // large home is looked through at every letter typed
    char a[160];
    char b[64];
    const std::string_view plain(a, Plain(text, a, sizeof(a)));
    const std::string_view wanted(b, Plain(word, b, sizeof(b)));
    return plain.find(wanted) != std::string_view::npos;
}

bool HasAny(const ListedDevice& device, std::initializer_list<std::string_view> words)
{
    return std::ranges::any_of(words, [&](std::string_view w) { return Has(device.name, w) || Has(device.id, w); });
}

// Cuts the next part off `left`, up to `end`.
std::string_view Cut(std::string_view& left, char end)
{
    const size_t at = left.find(end);
    const std::string_view part = left.substr(0, at);
    left.remove_prefix(at == std::string_view::npos ? left.size() : at + 1);
    return part;
}
}

HomeList::HomeList(std::string text)
    : m_Text(std::make_unique<const std::string>(std::move(text)))
{
    std::string_view left = *m_Text;
    m_Devices.reserve(static_cast<size_t>(std::ranges::count(left, '\n')));
    std::vector<std::pair<std::string_view, std::string_view>> floors;
    // Each room with a floor, and that one's id
    std::vector<std::pair<std::string_view, std::string_view>> onFloor;
    while (!left.empty())
    {
        std::string_view line = Cut(left, '\n');
        const std::string_view kind = Cut(line, '\t');
        const std::string_view id = Cut(line, '\t');
        const std::string_view name = Cut(line, '\t');
        const std::string_view third = Cut(line, '\t');
        if (kind == "F")
        {
            floors.emplace_back(id, name);
        }
        else if (kind == "A")
        {
            const auto there = std::ranges::find(onFloor, id, &std::pair<std::string_view, std::string_view>::first);
            const std::string_view floorId = there != onFloor.end() ? there->second : std::string_view();
            const auto floor =
                std::ranges::find(floors, floorId, &std::pair<std::string_view, std::string_view>::first);
            m_Rooms.push_back(
                { .id = id, .name = name, .floor = floor != floors.end() ? floor->second : std::string_view() });
        }
        else if (kind == "L")
        {
            onFloor.emplace_back(id, name);
        }
        else if (kind == "M")
        {
            m_Meters.emplace_back(id, name);
        }
        else if (kind == "S")
        {
            m_Whole = false;
        }
        // Places in the list are 16 bits wide
        else if (kind == "E" && IsEntityId(id) && m_Devices.size() < 0xFFFF)
        {
            const std::string_view cls = Cut(line, '\t');
            m_Devices.push_back({ .id = id,
                                  .name = name.empty() ? id : WithoutKind(name, id),
                                  .room = third,
                                  .cls = cls,
                                  .pauses = Cut(line, '\t') == "pauses" });
        }
    }
    std::ranges::sort(m_Devices,
                      [](const ListedDevice& a, const ListedDevice& b)
                      {
                          // Two of one name: always in the same order
                          const auto less = [](char x, char y) { return Low(x) < Low(y); };
                          return std::ranges::lexicographical_compare(a.name, b.name, less) ||
                                 (!std::ranges::lexicographical_compare(b.name, a.name, less) && a.id < b.id);
                      });
}

std::string HomeList::Meters(std::string_view what) const
{
    std::string out;
    for (const auto& [use, meter] : m_Meters)
    {
        if (use == what)
        {
            out += (out.empty() ? "" : " ") + std::string(meter);
        }
    }
    return out;
}

const ListedDevice* HomeList::Find(std::string_view id) const
{
    const auto found = std::ranges::find(m_Devices, id, &ListedDevice::id);
    return found != m_Devices.end() ? &*found : nullptr;
}

std::string_view HomeList::RoomOf(const ListedDevice& device) const
{
    const auto room = std::ranges::find(m_Rooms, device.room, &ListedRoom::id);
    return device.room.empty() || room == m_Rooms.end() ? std::string_view() : room->name;
}

std::vector<uint16_t> HomeList::Pick(Use use, std::string_view search) const
{
    std::vector<uint16_t> out;
    for (size_t i = 0; i < m_Devices.size(); ++i)
    {
        const ListedDevice& device = m_Devices[i];
        bool fits = Fits(device, use);
        std::string_view left = search;
        while (fits && !left.empty())
        {
            const std::string_view word = Cut(left, ' ');
            fits = word.empty() || Has(device.name, word) || Has(device.id, word) || Has(RoomOf(device), word);
        }
        if (fits)
        {
            out.push_back(static_cast<uint16_t>(i));
        }
    }
    return out;
}

Group GroupOf(const ListedDevice& device)
{
    struct Pair
    {
        std::string_view domain;
        Group group;
    };
    static constexpr std::array kPairs{
        Pair{ "light", Group::Lights },
        Pair{ "cover", Group::Blinds },
        Pair{ "switch", Group::Switches },
        Pair{ "input_boolean", Group::Switches },
        Pair{ "fan", Group::Switches },
        Pair{ "humidifier", Group::Switches },
        Pair{ "climate", Group::Climate },
        Pair{ "water_heater", Group::Climate },
        Pair{ "media_player", Group::Media },
        Pair{ "remote", Group::Media },
        Pair{ "camera", Group::Cameras },
        Pair{ "lock", Group::Locks },
        Pair{ "alarm_control_panel", Group::Locks },
        Pair{ "siren", Group::Locks },
        Pair{ "vacuum", Group::Helpers },
        Pair{ "lawn_mower", Group::Helpers },
        Pair{ "valve", Group::Helpers },
        Pair{ "scene", Group::Scenes },
        Pair{ "script", Group::Scenes },
        Pair{ "automation", Group::Scenes },
        Pair{ "button", Group::Scenes },
        Pair{ "input_button", Group::Scenes },
        Pair{ "binary_sensor", Group::Openings },
        Pair{ "event", Group::Openings },
        // The panel's own (IsOurs)
        Pair{ "energy", Group::Energy },
        Pair{ "scenes", Group::Scenes },
    };
    const std::string_view domain = DomainOf(device.id);
    if (domain == "sensor")
    {
        const auto is = [&device](std::initializer_list<std::string_view> all)
        { return std::ranges::find(all, device.cls) != all.end(); };
        return is({ "temperature", "humidity" })                 ? Group::Rooms
               : is({ "power", "energy", "voltage", "current" }) ? Group::Energy
                                                                 : Group::Rest;
    }
    const auto found = std::ranges::find(kPairs, domain, &Pair::domain);
    return found != kPairs.end() ? found->group : Group::Rest;
}

namespace
{
struct GroupLook
{
    std::string_view name;
    std::string_view icon;
};
// In the order of Group
constexpr std::array<GroupLook, kGroups> kGroupLooks{ {
    { "Lights", "bulb" },
    { "Blinds and gates", "blinds" },
    { "Switches and fans", "plug" },
    { "Climate", "flame" },
    { "Music and TV", "play" },
    { "Cameras", "camera" },
    { "Locks and alarms", "lock" },
    { "Vacuums and garden", "vacuum" },
    { "Scenes and buttons", "spark" },
    { "Temperature and humidity", "thermo" },
    { "Doors, windows and motion", "door" },
    { "Power and energy", "bolt" },
    { "Everything else", "dots" },
} };
static_assert(static_cast<size_t>(Group::Rest) + 1 == kGroups);
}

std::string_view GroupName(Group group)
{
    return kGroupLooks[static_cast<size_t>(group)].name;
}

std::string_view GroupIcon(Group group)
{
    return kGroupLooks[static_cast<size_t>(group)].icon;
}

bool Fits(const ListedDevice& device, Use use)
{
    const std::string_view domain = DomainOf(device.id);
    const auto is = [domain](std::initializer_list<std::string_view> domains)
    { return std::ranges::find(domains, domain) != domains.end(); };
    const bool sensor = domain == "sensor";
    switch (use)
    {
        case Use::Light: return domain == "light";
        case Use::Other: return is({ "switch", "fan", "climate", "humidifier", "water_heater", "input_boolean" });
        case Use::InRoom:
            return Fits(device, Use::Other) ||
                   is({ "cover", "media_player", "vacuum", "lock", "camera", "valve", "lawn_mower",
                        "alarm_control_panel", "siren" });
        case Use::Climate: return domain == "climate";
        case Use::Temperature: return sensor && device.cls == "temperature";
        case Use::Humidity: return sensor && device.cls == "humidity";
        case Use::Blind: return domain == "cover";
        case Use::Scene: return is({ "scene", "script" });
        case Use::Media: return domain == "media_player";
        case Use::Weather: return domain == "weather";
        case Use::Vacuum: return domain == "vacuum";
        case Use::Lock: return domain == "lock";
        case Use::Doorbell:
            return domain == "event" ||
                   (domain == "binary_sensor" && (device.cls.empty() || device.cls == "occupancy" ||
                                                  device.cls == "motion" || device.cls == "sound"));
        case Use::Camera: return domain == "camera";
        case Use::Power: return sensor && device.cls == "power";
        case Use::Energy: return sensor && device.cls == "energy";
        case Use::Tile: return true;
        case Use::Any: return true;
    }
    return false;
}

namespace
{
// The devices, as Suggest has them, without a menu
HomeSetup SuggestDevices(const HomeList& list)
{
    HomeSetup setup;
    const std::vector<ListedDevice>& devices = list.Devices();
    const auto first = [&](Use use, std::optional<std::string_view> room = {})
    {
        const auto found = std::ranges::find_if(devices, [&](const ListedDevice& d)
                                                { return Fits(d, use) && (!room || d.room == *room); });
        return found != devices.end() ? std::string(found->id) : std::string();
    };
    const auto named = [&](Use use, std::initializer_list<std::string_view> words)
    {
        const auto found =
            std::ranges::find_if(devices, [&](const ListedDevice& d) { return Fits(d, use) && HasAny(d, words); });
        return found != devices.end() ? std::string(found->id) : std::string();
    };

    // A level's name is worth its place only where there are several
    const bool levels = std::ranges::any_of(list.Rooms(), [&](const ListedRoom& r)
                                            { return !r.floor.empty() && r.floor != list.Rooms().front().floor; });
    for (const ListedRoom& r : list.Rooms())
    {
        RoomPlan room{ .name = std::string(r.name),
                       .floor = levels ? std::string(r.floor) : std::string(),
                       .lights = {},
                       .climate = first(Use::Climate, r.id),
                       .temperature = first(Use::Temperature, r.id),
                       .humidity = first(Use::Humidity, r.id) };
        for (const ListedDevice& d : devices)
        {
            if (d.room != r.id || d.id == room.climate)
            {
                continue;
            }
            if (Fits(d, Use::Light) && room.lights.size() < kMaxRoomLights)
            {
                room.lights.emplace_back(d.id);
            }
            else if (Fits(d, Use::InRoom) && room.devices.size() < kMaxRoomDevices)
            {
                room.devices.emplace_back(d.id);
            }
        }
        const bool empty =
            room.lights.empty() && room.climate.empty() && room.temperature.empty() && room.devices.empty();
        if (!empty && setup.rooms.size() < kMaxRooms)
        {
            setup.rooms.push_back(std::move(room));
        }
    }
    // Nobody has put this home's devices in rooms: one to begin with
    if (setup.rooms.empty())
    {
        RoomPlan room{
            .name = "Home", .floor = {}, .lights = {}, .climate = first(Use::Climate), .temperature = {}, .humidity = {}
        };
        for (const uint16_t i : list.Pick(Use::Light, {}))
        {
            if (room.lights.size() < kMaxRoomLights)
            {
                room.lights.emplace_back(devices[i].id);
            }
        }
        if (!room.lights.empty() || !room.climate.empty())
        {
            setup.rooms.push_back(std::move(room));
        }
    }
    for (const ListedDevice& d : devices)
    {
        // A garage door is no blind: opening all the blinds must leave it shut
        const bool blind = Fits(d, Use::Blind) && d.cls != "garage" && d.cls != "gate" && d.cls != "door";
        if (blind && setup.blinds.size() < kMaxBlinds)
        {
            setup.blinds.push_back({ .name = std::string(d.name), .entity = std::string(d.id) });
        }
    }
    for (const std::string_view domain : { "scene", "script" })
    {
        for (const ListedDevice& d : devices)
        {
            if (DomainOf(d.id) == domain && setup.scenes.size() < kMaxScenes)
            {
                setup.scenes.push_back({ .name = std::string(d.name), .entity = std::string(d.id) });
            }
        }
    }
    // One that only lists what there is to play is no use on the music card
    const auto player = std::ranges::find_if(devices, [](const ListedDevice& d)
                                             { return Fits(d, Use::Media) && d.pauses; });
    setup.media = player != devices.end() ? std::string(player->id) : first(Use::Media);
    // Their own, as Home Assistant or somebody named it, before any other: a
    // home can have the weather of several places, or a made-up one to try
    setup.weather = named(Use::Weather, { "home", "casa", "forecast" });
    if (setup.weather.empty())
    {
        const auto real = std::ranges::find_if(devices, [](const ListedDevice& d)
                                               { return Fits(d, Use::Weather) && !HasAny(d, { "demo" }); });
        setup.weather = real != devices.end() ? std::string(real->id) : first(Use::Weather);
    }
    setup.vacuum = first(Use::Vacuum);
    setup.lock = named(Use::Lock, { "front", "entrance", "main", "door" });
    setup.lock = setup.lock.empty() ? first(Use::Lock) : setup.lock;
    setup.doorbell = named(Use::Doorbell, { "doorbell", "door bell", "door_bell" });
    setup.camera = named(Use::Camera, { "doorbell", "door bell", "front", "door", "entrance", "porch" });
    // What they picked there themselves; else by the names
    setup.power = list.Meters("power");
    setup.power =
        IsEntityId(setup.power) ? setup.power : named(Use::Power, { "house", "home", "total", "grid", "main" });
    if (list.HasMeters())
    {
        setup.grid = list.Meters("grid");
        setup.solar = list.Meters("solar");
        setup.returned = list.Meters("returned");
        return setup;
    }
    setup.grid = named(Use::Energy, { "grid", "import", "consum", "total" });
    setup.solar = named(Use::Energy, { "solar", "pv", "panel" });
    setup.returned = named(Use::Energy, { "return", "export", "feed" });
    return setup;
}
}

HomeSetup Suggest(const HomeList& list)
{
    // The menu stays the panel's own: the rooms, and the pages people add.
    // The rooms and what is in them are Home Assistant's from the start
    // All of it shows: nothing was on a panel before
    HomeSetup setup = SuggestDevices(list);
    setup.follows = true;
    return Follow(setup, list);
}

std::string WithoutHelpers(std::string_view text, const JsonView& display)
{
    std::vector<std::string> helpers;
    display["entities"].ForEachItem(
        [&helpers](const JsonView& item)
        {
            if (item["ec"].Valid() && !item["ec"].IsNull())
            {
                helpers.push_back(item["ei"].Text());
            }
        });
    if (helpers.empty())
    {
        return std::string(text);
    }
    std::ranges::sort(helpers);
    std::string out;
    out.reserve(text.size());
    while (!text.empty())
    {
        const size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        std::string_view left = line;
        const bool device = Cut(left, '\t') == "E";
        if (!device || !std::ranges::binary_search(helpers, Cut(left, '\t')))
        {
            out += out.empty() ? "" : "\n";
            out += line;
        }
    }
    return out;
}

FetchedList FetchHome(const std::string& server, const std::string& token, const std::atomic<bool>& stop)
{
    FetchedList out;
    const std::optional<ServerAddress> address = ReadAddress(server, out.error);
    if (!address)
    {
        return out;
    }
    WebSocket socket;
    if (!socket.Open(address->host, address->port, "/api/websocket", 4000, address->secure))
    {
        out.error = NoAnswer(*address);
        return out;
    }
    auto until = Clock::now() + 15s;
    bool isShort = false;
    // Home Assistant wants every id larger than the last
    constexpr int kConfigId = 1;
    constexpr int kListId = 2;
    constexpr int kShortId = 3;
    constexpr int kEnergyId = 4;
    constexpr int kHelpersId = 5;
    // Whether the shorter list is still to be tried; asks for it
    const auto again = [&]
    {
        if (std::exchange(isShort, true))
        {
            return false;
        }
        socket.Send(TemplateMessage(kShortId, kShortListTemplate));
        return true;
    };
    while (!stop && socket.IsOpen() && Clock::now() < until)
    {
        const std::optional<std::string> text = socket.Receive();
        if (!text)
        {
            std::this_thread::sleep_for(10ms);
            continue;
        }
        const JsonView message = JsonView::Parse(*text);
        const std::string type = message["type"].Text();
        if (type == "auth_required")
        {
            socket.Send(AuthMessage(token));
        }
        else if (type == "auth_invalid")
        {
            out.error = "Home Assistant does not let this panel in any more. Sign in again.";
            return out;
        }
        else if (type == "auth_ok")
        {
            socket.Send(ConfigMessage(kConfigId));
        }
        else if (type == "result" && message["id"].Number() == kConfigId)
        {
            // While it starts it lists only what is there so far: the rest
            // would look as if it had left the home
            const std::string state = message["result"]["state"].Text();
            if (!state.empty() && state != "RUNNING")
            {
                out.error = "Home Assistant is still starting. Try again in a minute.";
                return out;
            }
            socket.Send(TemplateMessage(kListId, kListTemplate));
        }
        else if (type == "event")
        {
            const JsonView event = message["event"];
            if (event["result"].IsString())
            {
                out.text = event["result"].Text();
                if (isShort)
                {
                    out.text += "\nS\tshort";
                }
                // Nice to have: not waited for long
                until = Clock::now() + 3s;
                socket.Send(EnergyChoiceMessage(kEnergyId));
                continue;
            }
            if (event["level"].Text() == "ERROR" && !again())
            {
                break;
            }
        }
        else if (type == "result" && message["id"].Number() == kEnergyId)
        {
            // Without an energy page it has none to say
            out.text += EnergyChoice(message["result"]);
            // Nice to have as well
            until = Clock::now() + 3s;
            socket.Send(HelpersMessage(kHelpersId));
        }
        else if (type == "result" && message["id"].Number() == kHelpersId)
        {
            if (message["success"].Bool())
            {
                out.text = WithoutHelpers(out.text, message["result"]);
            }
            return out;
        }
        else if (type == "result" && !message["success"].Bool() && !again())
        {
            break;
        }
    }
    if (!out.text.empty())
    {
        return out;
    }
    out.error = "Home Assistant answered, but did not list its devices. Is it up to date?";
    return out;
}

}
