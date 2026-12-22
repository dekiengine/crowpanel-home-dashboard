#pragma once

// All there is in somebody's Home Assistant, to pick from while the panel is
// set up, and what the panel makes of it by itself.

#include "ha/HomeSetup.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Home
{

// What a device can be picked for.
enum class Use : uint8_t
{
    Light,
    // Plugs, fans, heaters: what a room has beside its lights
    Other,
    // Those and the rest there is to work in it: blinds, players, locks...
    InRoom,
    Climate,
    Temperature,
    Humidity,
    Blind,
    Scene,
    Media,
    Weather,
    Vacuum,
    Lock,
    Doorbell,
    Camera,
    Power,
    Energy,
    // On a page of somebody's own
    Tile,
    Any,
};

struct ListedDevice
{
    std::string_view id;
    std::string_view name;
    // The room's id; empty for none
    std::string_view room;
    std::string_view cls;
    // A player that can be paused
    bool pauses = false;
};

struct ListedRoom
{
    std::string_view id;
    std::string_view name;
    // The level's name; empty for none
    std::string_view floor;
};

// As Home Assistant wrote it (kListTemplate). The text is kept in one piece and
// the rest points into it: a home can have thousands of devices, and as many
// small strings would fill the board's little internal memory.
class HomeList
{
public:
    HomeList() = default;
    explicit HomeList(std::string text);

    bool Empty() const { return !m_Text; }
    const std::vector<ListedRoom>& Rooms() const { return m_Rooms; }
    // Whether it has all the panel asks for: Home Assistant can be too slow
    // for that, and then gives the shorter list, where what is missing may
    // well be in the home
    bool IsWhole() const { return m_Whole; }
    // By name
    const std::vector<ListedDevice>& Devices() const { return m_Devices; }

    const ListedDevice* Find(std::string_view id) const;
    // The name of a device's room; empty for none
    std::string_view RoomOf(const ListedDevice& device) const;
    // The devices that fit `use` and have every word of `search` in their name,
    // room or id, as places in Devices().
    std::vector<uint16_t> Pick(Use use, std::string_view search) const;
    // The meters of Home Assistant's energy page (EnergyChoice): "grid",
    // "solar"... with spaces between
    std::string Meters(std::string_view what) const;
    bool HasMeters() const { return !m_Meters.empty(); }

private:
    std::unique_ptr<const std::string> m_Text;
    std::vector<ListedRoom> m_Rooms;
    std::vector<ListedDevice> m_Devices;
    // What each is for, and its id
    std::vector<std::pair<std::string_view, std::string_view>> m_Meters;
    bool m_Whole = true;
};

// What somebody looks for a device under, in the order the lists have them:
// what can be used before what only tells something.
enum class Group : uint8_t
{
    Lights,
    Blinds,
    Switches,
    Climate,
    Media,
    Cameras,
    Locks,
    Helpers,
    Scenes,
    Rooms,
    Openings,
    Energy,
    Rest,
};
inline constexpr size_t kGroups = 13;
Group GroupOf(const ListedDevice& device);
std::string_view GroupName(Group group);
// Its icon (IconArt)
std::string_view GroupIcon(Group group);

bool Fits(const ListedDevice& device, Use use);

// A first setup: the rooms as Home Assistant has them, and whatever goes
// without asking. The server and token are not in it.
HomeSetup Suggest(const HomeList& list);

// Connects as the panel will and asks for the list. Waits for the answer:
// HomeLink's thread does it.
struct FetchedList
{
    std::string text{};
    // Why there is none, in words for the screen
    std::string error{};
};
// `text` (kListTemplate) without what Home Assistant has as a device's own
// setting or reading of itself, such as a heater's child lock: `display` is
// its answer to HelpersMessage, where those have a kind ("ec").
std::string WithoutHelpers(std::string_view text, const JsonView& display);

FetchedList FetchHome(const std::string& server, const std::string& token, const std::atomic<bool>& stop);

}
