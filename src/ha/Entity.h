#pragma once

// A Home Assistant device as the panel knows it, and a room put together from
// several. Plain data and the rules to read it, with no connection in it, so
// tests/ can check them.

#include "ha/HomeSetup.h"
#include "net/Json.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Home
{

// Of a select or a player's sources, the most kept: some list hundreds.
inline constexpr size_t kMostOptions = 64;

// One entity: its state and the few of its attributes the panel uses.
struct Entity
{
    // "on", "21.4", "cleaning"... Empty until Home Assistant said.
    std::string state;
    // Its friendly name
    std::string name;

    // A light
    std::optional<float> brightness;
    std::optional<float> kelvin;
    std::optional<float> minKelvin;
    std::optional<float> maxKelvin;
    bool dims = false;
    // It takes a warmth of white
    bool colours = false;
    // It takes a colour too: red, green...
    bool tints = false;
    // "color_temp", "hs", "rgb"... what it shows now
    std::string colourMode{};
    // Its colour: hue 0 to 360, saturation 0 to 100
    std::optional<float> hue{};
    std::optional<float> saturation{};

    // A thermostat; `target` is also the temperature outside of a weather entity
    std::optional<float> target;
    // Of one that keeps between two
    std::optional<float> low{};
    std::optional<float> high{};
    std::optional<float> current;
    std::optional<float> humidity;
    std::optional<float> minTarget;
    std::optional<float> maxTarget;
    std::optional<float> step;
    // "heating", "cooling", "idle"...
    std::string action;
    // What it can be set to, its state being one: "off", "heat", "cool"...
    std::vector<std::string> modes;

    // A blind: 0 closed, 100 open; `tilt` is of its slats
    std::optional<float> position;
    std::optional<float> tilt;

    // A fan, 0 to 100
    std::optional<float> speed{};

    // A player; its volume 0 to 1
    std::optional<float> volume{};
    std::string title;
    std::string artist;
    std::optional<float> duration;
    // Where it had got to, in seconds, at the time `playedAt` (ISO 8601)
    std::optional<float> played;
    std::string playedAt;
    // Where the cover is; another one for another cover
    std::string picture{};

    // A lock's: how its code looks, as a regular expression. Empty for one
    // that wants none.
    std::string codeFormat{};
    // An alarm's: it wants its code to be armed too, not only to be disarmed
    bool codeToArm = false;

    // What it can be set to, one at a time: a select's options, a
    // humidifier's modes, a player's sources. The one it has is `option`, or
    // its state for a select.
    std::vector<std::string> options{};
    std::string option{};
    // What a number can be set between, and by how much; a humidifier's the same
    std::optional<float> least{};
    std::optional<float> most{};
    std::optional<float> stride{};
    // How damp a humidifier keeps the air, 0 to 100
    std::optional<float> wanted{};

    // An update's: the version there is, and the one to be had
    std::string installed{};
    std::string latest{};
    bool installing = false;
    std::optional<float> progress{};
    // When an automation last ran: ISO 8601
    std::string lastRun{};
    // A calendar's event, the one on now or the next: "2026-12-18 10:00:00",
    // in the server's own time
    std::string message{};
    std::string startsAt{};
    std::string endsAt{};
    bool allDay = false;

    // What it can be asked, a bit for each (Can.h)
    std::optional<float> features;

    std::optional<float> battery;
    // A weather's; its rain is in `unit`
    std::optional<float> wind{};
    std::string windUnit{};
    std::string unit;
    // What kind of sensor or cover it is: "door", "moisture", "garage"...
    std::string cls{};

    // Known, and not "unavailable" or "unknown".
    bool Available() const;
    // A sensor's state as a number.
    std::optional<float> Value() const;

    bool operator==(const Entity&) const = default;
};

using Entities = std::map<std::string, Entity, std::less<>>;

// One event of subscribe_entities: entities added or given anew ("a"),
// changed ("c") and gone ("r"), taken into `entities`. Returns the ids
// touched.
std::vector<std::string> ApplyEvent(const JsonView& event, Entities& entities);

enum class Air
{
    // The thermostat does not say, or there is none
    Unknown,
    Off,
    Idle,
    Heating,
    Cooling,
};

// A light's colour: hue 0 to 360, saturation 0 to 100.
struct Swatch
{
    int hue = 0;
    int saturation = 100;

    bool operator==(const Swatch&) const = default;
};

// A room as its tile and the cards show it.
struct RoomState
{
    // It has a light, and one that answers
    bool hasLight = false;
    bool lightKnown = false;
    bool on = false;
    // 1 to 100, of those that are on
    float brightness = 100.0f;
    bool dims = false;
    bool colours = false;
    bool tints = false;
    // 0 warm, 1 neutral, 2 cool
    int tone = 1;
    // Its colour, when one that is on shows a colour rather than a white
    std::optional<Swatch> tint{};

    // The same for its thermostat
    bool hasClimate = false;
    bool climateKnown = false;
    std::optional<float> target;
    float minTarget = 7.0f;
    float maxTarget = 35.0f;
    float step = 0.5f;
    Air air = Air::Unknown;
    // It can be turned off, and on again
    bool climateSwitches = false;

    std::optional<float> now;
    std::optional<float> humidity;

    // How many of its other devices that can be switched are on, of how many
    int running = 0;
    int others = 0;
    // Its ways in, a garage door, a gate or a lock, and how many of them are
    // open; the one that is, when it is the only one: "Gate open"
    int ways = 0;
    int waysOpen = 0;
    std::string way{};

    bool operator==(const RoomState&) const = default;
};

// What a thermostat does now.
Air AirOf(const Entity& climate);

RoomState StateOf(const RoomPlan& room, const Entities& entities);

// What a thermostat that is off is turned on to: `last`, what it was before,
// or else the mode that suits most. Empty when it has none.
std::string ModeToStart(const Entity& climate, std::string_view last);

// The kelvin asked for each tone, warm, neutral and cool; and the tone a
// light's kelvin is nearest to.
inline constexpr int kToneKelvin[3] = { 2700, 4000, 6000 };
int ToneOf(float kelvin);

// The colours that have a dot of their own to pick them with.
inline constexpr int kSwatchCount = 7;
inline constexpr Swatch kSwatches[kSwatchCount] = {
    { 0, 100 }, { 28, 100 }, { 52, 100 }, { 120, 100 }, { 185, 100 }, { 230, 100 }, { 290, 90 },
};
// The dot of a colour, or of one hardly different; nothing for the rest.
std::optional<int> SwatchOf(const Swatch& colour);
// A colour mode that is a colour, not a white: "hs", "rgb", "xy", "rgbw", "rgbww".
bool IsTintMode(std::string_view mode);

// "Reading lamp" for "Living room reading lamp" in the living room: there it
// goes without saying.
std::string ShortName(const std::string& name, std::string_view room);
// Is that room in the name? Capitals do not matter.
bool Mentions(std::string_view name, std::string_view room);

// Whether a lock's code is of numbers only, by its `format`: "^\\d{4}$".
bool OnlyDigits(std::string_view format);

// Seconds since 1970 of an ISO 8601 time with its offset, as Home Assistant
// writes them: "2026-12-15T10:20:30.123456+00:00".
std::optional<double> ReadTime(std::string_view iso);

}
