#pragma once

// All there is to set on one device, or on a room's lights as one: what the
// inspector beside the tiles shows. Only what the device can do is in it.

#include "ha/Entity.h"
#include "ha/Lists.h"
#include "ha/Messages.h"
#include "ha/Places.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// One thing to ask of a device with a button.
enum class Act : uint8_t
{
    Open,
    Stop,
    Close,
    Back,
    Play,
    Pause,
    Next,
    Clean,
    Rest,
    GoHome,
    Lock,
    Unlock,
    Run,
    // A siren
    Sound,
    Silence,
    // An update
    Install,
    Skip,
};

// What a bar sets
enum class Level : uint8_t
{
    Light,
    Speed,
    Open,
    Tilt,
    Volume,
    // A number's, between its own two ends
    Number,
    // How damp a humidifier keeps the air
    Humidity,
};

// A row of a list in the inspector.
struct Row
{
    std::string text{};
    // At its right: a time, "3 songs"...
    std::string side{};
    // Picked, or done
    bool marked = false;
    // It opens more rows
    bool opens = false;
    // It adds one to the list
    bool adds = false;
    // It can be taken off the list
    bool removes = false;

    bool operator==(const Row&) const = default;
};

// A blind, a window, a door: drawn as far open as it is.
struct Opening
{
    enum class Kind : uint8_t
    {
        Roller,
        Slats,
        Shutter,
        Curtain,
        Window,
        Door,
        Garage,
        Gate,
        Awning,
    };
    Kind kind = Kind::Roller;
    // 0 closed, 100 open: where it is, or where it is going when it can't say
    float open = 0.0f;
    // Of its slats, the same way
    std::optional<float> slats{};
    // It is on its way, and does not say how far it is
    bool travels = false;
    // Where the panel sent it, while it is on its way
    std::optional<float> goal{};

    bool operator==(const Opening&) const = default;
};

// The drawing for a kind of cover or of sensor, as Home Assistant names it;
// nothing for one that is no opening.
std::optional<Opening::Kind> OpeningOf(std::string_view domain, std::string_view cls);

struct Details
{
    // The home cannot be reached
    bool rests = false;
    struct Bar
    {
        Level level = Level::Light;
        // 0 to 100
        float value = 0.0f;
        // The lowest it goes to
        float least = 0.0f;
        std::string says{};
        // A blind on its way: where it goes
        std::optional<float> goal{};

        bool operator==(const Bar&) const = default;
    };
    struct Heat
    {
        // Nothing for one that keeps between two
        std::optional<float> target{};
        float least = 7.0f;
        float most = 35.0f;
        float step = 0.5f;
        Air air = Air::Unknown;

        bool operator==(const Heat&) const = default;
    };
    // One of several to set: a thermostat's modes, an alarm's, a select's
    // options. Pills when they fit in a row, else rows of a list.
    struct Choice
    {
        // As Home Assistant names them: "heat", "arm_away"...
        std::vector<std::string> options{};
        // As the panel writes them: "Heat", "Away"...
        std::vector<std::string> names{};
        // The one it has; -1 for none
        int picked = -1;

        bool operator==(const Choice&) const = default;
    };

    // "Light", "Blind": what it is, beside how it is (KindWord)
    std::string_view kind{};
    bool known = false;
    bool on = false;
    // It has a switch for on and off
    bool switches = false;
    std::vector<Bar> bars{};
    // The colour of its light: 0 warm, 1 neutral, 2 cool; nothing for one that
    // has the one, -1 for one that shows a colour now
    std::optional<int> tone{};
    // It can show any colour, and the one it shows; nothing for one that is
    // off or white now
    bool tints = false;
    std::optional<Swatch> tint{};
    std::optional<Heat> heat{};
    std::optional<Choice> choice{};
    ListKind list = ListKind::None;
    // A list somebody can add to, and take things off
    bool adds = false;
    bool removes = false;
    // Up to three
    std::vector<Act> acts{};
    // Written large, with something under it
    std::string value{};
    std::string under{};
    // It has a picture
    bool camera = false;
    std::optional<Opening> opening{};

    bool operator==(const Details&) const = default;
};

Details DetailsOf(const Spot& spot, const Entities& entities);

// "Warm", "Auto" for a thermostat's "heat", "heat_cool"
std::string ModeName(std::string_view mode);

// What setting `option` of a choice asks: "alarm_arm_away" of an alarm,
// "select_option" of a select, "set_hvac_mode" of a thermostat. An alarm's
// can want a code (LiveLocks).
std::optional<ServiceCall> ChooseCall(const std::string& id, const std::string& option);

// The value a bar at `percent` sets a number to, on its step.
float NumberAt(const Entity& number, float percent);
// A humidifier's, the same way.
int HumidityAt(const Entity& humidifier, float percent);

}
