#pragma once

// What somebody set up on the panel: where Home Assistant is, the
// token it takes, and which of its devices each part of the panel shows. It
// is kept on the device only (HomeStore), never in the project or a build.

#include "net/Json.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// How large a tile is: one place, two side by side, two by two, or two over
// each other.
enum class TileSize : uint8_t
{
    Small,
    Wide,
    Big,
    Tall,
};

// What a tile of several lights as one is called where the tiles of a room are
// kept: no device of the home can be
inline constexpr std::string_view kAllLights = "all.lights";

// The energy of today, on a tile like a device: Home Assistant has it as the
// hours of several meters, and as no device
inline constexpr std::string_view kEnergyToday = "energy.today";
// The time with the weather, and the scene buttons: on a tile the same way
inline constexpr std::string_view kClockTile = "clock.now";
inline constexpr std::string_view kScenesTile = "scenes.all";
// One of those three: no device of the home
inline bool IsOurs(std::string_view id)
{
    return id == kEnergyToday || id == kClockTile || id == kScenesTile;
}

struct RoomPlan
{
    // Home Assistant's area it is: its id there. Empty until the panel first
    // followed the home (HomeSync.h)
    std::string area{};
    std::string name;
    // The level it is on, such as "Upstairs"; empty in a home with one
    std::string floor;
    // Entity ids, such as "light.sofa": the room's lights work as one
    std::vector<std::string> lights;
    std::string climate;
    std::string temperature;
    std::string humidity;
    // What else there is to switch in it: plugs, fans, a second heater
    std::vector<std::string> devices{};
    // Its own tile among the rooms, and inside it the order of the tiles and
    // the size of those somebody changed
    TileSize size = TileSize::Small;
    std::vector<std::string> order{};
    std::map<std::string, TileSize, std::less<>> sizes{};

    bool operator==(const RoomPlan&) const = default;
};

struct NamedEntity
{
    std::string name;
    std::string entity;

    bool operator==(const NamedEntity&) const = default;
};

// A device as a scene made on the panel has it.
struct KeptState
{
    std::string entity;
    bool on = false;
    // A light's, 1 to 100
    std::optional<int> percent{};
    std::optional<int> kelvin{};
    // A colour in place of a white: hue 0 to 360, saturation 0 to 100
    std::optional<int> hue{};
    std::optional<int> saturation{};
    // A thermostat's: "heat"...
    std::string mode{};
    std::optional<float> target{};
    // A blind's, 100 open
    std::optional<int> position{};

    bool operator==(const KeptState&) const = default;
};

// A button under the rooms: a scene or script of Home Assistant's, or one
// made on the panel.
struct ScenePlan
{
    std::string name;
    // Empty for one made on the panel
    std::string entity;
    std::vector<KeptState> kept{};

    bool operator==(const ScenePlan&) const = default;
};

// A page of the menu down the panel's left side.
struct MenuPage
{
    enum class Kind
    {
        // What somebody looks at most; the panel fills it until they do
        Home,
        Rooms,
        Lights,
        Heating,
        Blinds,
        Plugs,
        // Locks, an alarm, sirens, cameras, the doorbell
        Security,
        // What plays music or films
        Media,
        // Made by somebody: the devices on it are the ones they chose
        Own,
    };

    Kind kind = Kind::Own;
    // Empty for the one its kind comes with
    std::string name{};
    std::string icon{};
    std::vector<std::string> devices{};
    // Those somebody chose a size for
    std::map<std::string, TileSize, std::less<>> sizes{};
    // The kind it was until somebody arranged it: what is new of that kind
    // still comes to it. Own for a page made from nothing
    Kind of = Kind::Own;

    // Each tile on it is there by itself, to be put there and taken off
    bool IsBoard() const { return kind == Kind::Own || kind == Kind::Home; }
    bool operator==(const MenuPage&) const = default;
};
// A camera is big until somebody makes it smaller.
TileSize SizeOn(const MenuPage& page, std::string_view device);

struct HomeSetup
{
    // "http://192.168.1.20:8123"
    std::string server;
    std::string token;

    std::vector<RoomPlan> rooms;
    std::vector<NamedEntity> blinds;
    // For the buttons under the rooms
    std::vector<ScenePlan> scenes;
    // The menu as somebody arranged it; empty for the one the panel makes of
    // what the home has
    std::vector<MenuPage> menu{};
    std::string media;
    std::string weather;
    std::string vacuum;
    std::string lock;
    std::string doorbell;
    // At the front door
    std::string camera{};
    // The to-do list on Home
    std::string todo{};
    // What the house draws now, in W or kW
    std::string power;
    // Meters that count up, in Wh or kWh: from the grid, made by solar
    // panels, sent back to the grid. There can be several of each (MetersOf)
    std::string grid;
    std::string solar;
    std::string returned;
    // Whether the rooms and what is in them are Home Assistant's own
    // (HomeSync.h), not what somebody picked on the panel
    bool follows = false;
    // What somebody took off the panel: not shown, though the home has it
    std::vector<std::string> hidden{};
    // What Home Assistant has in no area: on the page of its kind only
    std::vector<std::string> loose{};
    // In no area, and not on the panel when it began to follow the home: off
    // until Home Assistant has it in an area, or somebody shows it
    std::vector<std::string> parked{};
    // The sensors that warn of water, smoke or gas (Warnings.h), each with its
    // room's name, wherever they are and whatever is hidden
    std::vector<NamedEntity> alarms{};
    // Those of them somebody wants no warning from
    std::vector<std::string> muted{};

    bool Configured() const { return !server.empty() && !token.empty(); }
    // Every entity named, each once.
    std::vector<std::string> Entities() const;

    bool operator==(const HomeSetup&) const = default;
};

inline constexpr size_t kMaxRooms = 48;
inline constexpr size_t kMaxBlinds = 24;
inline constexpr size_t kMaxScenes = 4;
inline constexpr size_t kMaxRoomLights = 12;
inline constexpr size_t kMaxRoomDevices = 24;
inline constexpr size_t kMaxRoomTiles = 64;
inline constexpr size_t kMaxKept = 400;
inline constexpr size_t kMaxHidden = 400;
inline constexpr size_t kMaxLoose = 96;
inline constexpr size_t kMaxAlarms = 48;
// The menu scrolls: as many as anybody is likely to want
inline constexpr size_t kMaxPages = 13;
inline constexpr size_t kMaxPageDevices = 48;

// The menu to show, each page with its name and icon. Of the pages sorted by
// kind only those are in it that the home has something for (`has`).
std::vector<MenuPage> MenuOf(const std::vector<MenuPage>& menu, const std::function<bool(MenuPage::Kind)>& has);

// The icon that suits a page by a word in its name: a leaf for "Garden", and a
// star for any other.
std::string_view IconFor(std::string_view name);
// A page with the name and icon its kind comes with, where it has none.
MenuPage Dressed(MenuPage page);
// The menu the panel starts with, without names: Home and the rooms. The rest is for
// people to add themselves.
std::vector<MenuPage> PlainMenu();
// Pages that keep up with the home, one for each kind it has: to add to the
// menu ready made.
std::vector<MenuPage> KindPages(const HomeSetup& setup);

// The setup as JSON, as it is kept on the device.
std::string ToJson(const HomeSetup& setup);
// Reads what ToJson wrote. What makes no sense, such as a misspelt entity id,
// is left out.
HomeSetup FromJson(const JsonView& json);

bool IsEntityId(std::string_view id);

// Several meters are kept in one text with spaces between, as a home with a day
// and a night tariff has two. A meter is a sensor or, from a power company's own
// integration, a name with a colon.
bool IsMeterId(std::string_view id);
std::vector<std::string> MetersOf(std::string_view meters);
// "light" of "light.sofa"
std::string_view DomainOf(std::string_view id);

struct ServerAddress
{
    std::string host;
    uint16_t port = 8123;
    // https
    bool secure = false;

    // "http://host:port"
    std::string Url() const;
};

// Reads an address as people type it: "192.168.1.20", "homeassistant.local",
// "http://host:8123/lovelace". Nothing when it cannot be used; `why` says so.
std::optional<ServerAddress> ReadAddress(std::string_view typed, std::string& why);
// What to say when `server` does not answer.
std::string NoAnswer(const ServerAddress& server);

}
