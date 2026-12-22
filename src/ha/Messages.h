#pragma once

// What the panel says to Home Assistant over its WebSocket API
// (contributors.home-assistant.io/core/internals/websocket-api), and the
// answers it reads. Text in, text out, so tests/ can check them.

#include "ha/HomeSetup.h"
#include "net/Json.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// Something to do, such as light.turn_on for two lights.
struct ServiceCall
{
    std::string domain;
    std::string service;
    std::vector<std::string> entities;
    // Members of the call's data, without braces: "\"position\":40"
    std::string data;
    // Its answer comes back with this; 0 for one nobody waits for
    int tag = 0;

    bool operator==(const ServiceCall&) const = default;
};

// A light's colour as Home Assistant's hs_color: hue 0 to 360, saturation 0 to 100.
struct HueColour
{
    int hue = 0;
    int saturation = 100;

    bool operator==(const HueColour&) const = default;
};

// Lights on; only what is given is changed. `percent` 1 to 100; a colour,
// when given, in place of the white of `kelvin`.
ServiceCall LightsOn(const std::vector<std::string>& lights, std::optional<int> percent, std::optional<int> kelvin,
                     std::optional<HueColour> colour = std::nullopt);
ServiceCall LightsOff(const std::vector<std::string>& lights);
ServiceCall SetTemperature(const std::string& climate, float degrees);
// What a thermostat does: "heat", "off"...
ServiceCall SetMode(const std::string& climate, std::string_view mode);
// A scene or a script.
ServiceCall RunScene(const std::string& scene);
// Any other that needs nothing but the entity: "open_cover", "start"...
ServiceCall Plain(const std::string& entity, std::string_view service);

std::string AuthMessage(const std::string& token);
// Asks for a key for the panel alone, good for ten years.
std::string NewKeyMessage(int id, const std::string& name);
std::string CallMessage(int id, const ServiceCall& call);
std::string SubscribeMessage(int id, const std::vector<std::string>& entities);
std::string UnsubscribeMessage(int id, int subscription);
// Each event of one kind, such as "entity_registry_updated"
std::string EventsMessage(int id, std::string_view kind);
std::string TemplateMessage(int id, std::string_view text);
// The change of each meter in kWh, each "hour" or "5minute" from `start`
// (ISO 8601).
std::string StatisticsMessage(int id, const std::vector<std::string>& meters, const std::string& start,
                              std::string_view period);

// Lists the home to set the panel up from: its levels, rooms and the devices the
// panel can use, one a line, parts between tabs:
//   F <id> <name>                          a level
//   L <room> <level>                       where a room is
//   A <id> <name>                          a room
//   E <entity> <name> <room> <class> <unit>  a device
extern const std::string_view kListTemplate;
// The same with fewer sensors, for a home with so many that Home Assistant will
// not write them all in one answer.
extern const std::string_view kShortListTemplate;
// The day's start and the last hour's, in the server's own time zone.
extern const std::string_view kDayTemplate;

// What somebody picked for the energy page of Home Assistant. Out of its answer
// come lines for the end of the list:
//   M <grid, solar, returned or power> <meter>
std::string EnergyChoiceMessage(int id);
// Asks which entities are a device's settings or readings of itself
std::string HelpersMessage(int id);
// How it is set up; "state" says whether it has started.
std::string ConfigMessage(int id);
// Renaming in Home Assistant (HomeRename.h): which device an entity is of,
// and the new name for that device or for the entity alone
std::string WhichDeviceMessage(int id, std::string_view entity);
std::string NameDeviceMessage(int id, std::string_view device, std::string_view name);
std::string NameEntityMessage(int id, std::string_view entity, std::string_view name);
std::string EnergyChoice(const JsonView& prefs);
// What the panel learned, kept in Home Assistant with the user it signed in
// as, so that it outlives the panel
std::string ReadNoteMessage(int id);
std::string WriteNoteMessage(int id, std::string_view text);

// The time where the home is. Home Assistant says it again every minute.
extern const std::string_view kTimeTemplate;

struct ServerTime
{
    // Seconds ahead of Greenwich, daylight saving included
    int offset = 0;
    // Seconds since 1970
    int64_t now = 0;

    bool operator==(const ServerTime&) const = default;
};
// Nothing when it is not one.
std::optional<ServerTime> ReadServerTime(std::string_view text);

// Today's energy by the hour, in kWh.
struct EnergyDay
{
    std::array<float, 24> grid{};
    std::array<float, 24> solar{};
    std::array<float, 24> returned{};
    // The hour going on, as the server has it
    int hour = 0;

    bool operator==(const EnergyDay&) const = default;
};

// Puts the day together from the hours already counted and the five-minute
// steps since the last of them. Milliseconds since 1970 throughout.
EnergyDay ReadEnergy(const HomeSetup& setup, const JsonView& hours, const JsonView& steps, double dayStart, int hour);

}
