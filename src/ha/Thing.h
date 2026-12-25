#pragma once

// Any device of Home Assistant's on a tile of its own, as the pages people
// make have them: what it says, and what a tap does. Those that can be worked
// are worked by a tap; the rest, such as sensors, only say how they are.

#include "ha/Entity.h"
#include "ha/Messages.h"
#include "ha/Places.h"

#include <optional>
#include <string>
#include <string_view>

namespace Home
{

struct ThingState
{
    std::string name;
    std::string says = "No answer";
    // How warm it is there, of a thermostat
    std::string corner{};
    // The icon's name (tools/icons.py)
    std::string_view icon = "gauge";
    bool known = false;
    // Drawn lit
    bool on = false;
    float percent = 60.0f;
    // `percent` is how bright it is or how far it is open
    bool levels = false;
    // Something to look after: a leak, smoke, a door left open
    bool warns = false;
    // An air conditioner at work
    bool cools = false;
    // A tap does something
    bool taps = false;
    // It opens the house: one tap asks, the next does it
    bool asks = false;
    // Of a light: the white it shows (0 warm, 1 neutral, 2 cool), and the
    // colour of one that shows a colour now
    std::optional<int> tone{};
    std::optional<Swatch> tint{};

    bool operator==(const ThingState&) const = default;
};

// "Not home" for "not_home"
std::string Nice(std::string_view state);
// What a device is, in plain words, for somebody who does not know its id:
// "Light", "Thermostat", "Door sensor". `cls`: its device class, if any.
std::string_view KindWord(std::string_view id, std::string_view cls);
// A cover that keeps people out, rather than the sun
bool IsWayIn(std::string_view cls);
// The icon of its kind (IconArt): "bulb", "blinds", "thermo". Its tile has the
// same, but for one that says how it is, such as an open lock.
std::string_view KindIcon(std::string_view id, std::string_view cls);
// "1480 W", "21.4 °C", "0.52 kWh"
std::string Measured(float value, const std::string& unit);
// "18 Dec 10:00" of "2026-12-18 10:00:00" or "2026-12-18T10:00:00+01:00";
// "18 Dec" of a day.
std::string ShortWhen(std::string_view when, bool allDay);

// `now`: seconds since 1970, when this device knows.
ThingState ThingOf(const std::string& id, const Entities& entities, std::optional<double> now);
// The same for a tile: a room's lights as one, the name it has there, and the
// room it is in.
ThingState ThingOf(const Spot& spot, const Entities& entities, std::optional<double> now);

// What a tap on it does now. Nothing for one that only says something, and for
// a thermostat, which is switched by its mode (ModeToStart).
std::optional<ServiceCall> TapOn(const std::string& id, const Entities& entities);

}
