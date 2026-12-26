#include "ha/Details.h"

#include "ha/Can.h"
#include "ha/Thing.h"
#include "ha/Words.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <span>

namespace Home
{

namespace
{
// alarm_control_panel.AlarmControlPanelEntityFeature
struct Arm
{
    uint32_t needs;
    std::string_view option;
    std::string_view name;
    std::string_view state;
};
constexpr std::array<Arm, 6> kArms{ { { 0, "disarm", "Off", "disarmed" },
                                      { 1, "arm_home", "Home", "armed_home" },
                                      { 2, "arm_away", "Away", "armed_away" },
                                      { 4, "arm_night", "Night", "armed_night" },
                                      { 32, "arm_vacation", "Holiday", "armed_vacation" },
                                      { 16, "arm_custom_bypass", "Custom", "armed_custom_bypass" } } };

// update.UpdateEntityFeature
constexpr uint32_t kCanInstall = 1;

std::string Percent(float value)
{
    return std::format("{}%", static_cast<int>(std::lround(value)));
}

ServiceCall With(const std::string& id, std::string_view service, std::string_view key, std::string_view value)
{
    ServiceCall call = Plain(id, service);
    call.data = JsonQuote(key) + ":" + JsonQuote(value);
    return call;
}

// Those of `options` but "off", named by `name`, with the one it has picked
template <typename Name>
std::optional<Details::Choice> ChoiceOf(const std::vector<std::string>& options, std::string_view now, Name name)
{
    Details::Choice choice;
    for (const std::string& option : options)
    {
        if (option == "off")
        {
            continue;
        }
        if (option == now)
        {
            choice.picked = static_cast<int>(choice.options.size());
        }
        choice.options.push_back(option);
        choice.names.push_back(name(option));
    }
    // With one there is nothing to choose
    return choice.options.size() < 2 ? std::nullopt : std::optional(std::move(choice));
}

std::string NiceName(std::string_view option)
{
    return Nice(option);
}

void TakeLight(const Spot& spot, const Entities& entities, Details& out)
{
    const RoomState lights = StateOf(
        { .name = {}, .floor = {}, .lights = spot.ids, .climate = {}, .temperature = {}, .humidity = {} }, entities);
    out.switches = true;
    out.on = lights.on;
    if (lights.dims)
    {
        const float value = lights.on ? lights.brightness : 0.0f;
        out.bars.push_back(
            { .level = Level::Light, .value = value, .least = 1.0f, .says = lights.on ? Percent(value) : "Off" });
    }
    if (lights.colours)
    {
        out.tone = lights.tint ? -1 : lights.tone;
    }
    out.tints = lights.tints;
    out.tint = lights.tint;
}

void TakeHeat(const Entity& e, Details& out)
{
    out.on = e.state != "off";
    out.switches = std::ranges::contains(e.modes, std::string_view("off")) && e.modes.size() > 1;
    Details::Heat heat{ .target = e.target };
    heat.least = e.minTarget.value_or(heat.least);
    heat.most = std::max(e.maxTarget.value_or(heat.most), heat.least + 1.0f);
    heat.step = e.step && *e.step > 0.0f ? *e.step : heat.step;
    heat.air = AirOf(e);
    if (out.on)
    {
        out.choice = ChoiceOf(e.modes, e.state, &ModeName);
    }
    if (out.on && !heat.target && e.low && e.high)
    {
        out.value = std::format("{:.0f} - {:.0f}°", *e.low, *e.high);
        out.under = "Keeps between the two";
    }
    out.heat = std::move(heat);
}

void TakeOpening(std::string_view domain, const Entity& e, Details& out)
{
    const std::optional<Opening::Kind> kind = OpeningOf(domain, e.cls);
    if (!kind)
    {
        return;
    }
    const bool sensor = domain == "binary_sensor";
    const std::optional<float> open = sensor ? std::nullopt : OpenOf(e);
    const bool opens = e.state == "opening";
    const bool closes = e.state == "closing";
    const bool closed = sensor ? e.state != "on" : e.state == "closed" || closes;
    out.opening = Opening{ .kind = *kind, .open = open.value_or(closed ? 0.0f : 100.0f),
                           .slats = e.tilt, .travels = !open && (opens || closes) };
}

void TakeCover(const std::string& id, const Entity& e, Details& out)
{
    out.on = e.state != "closed";
    TakeOpening("cover", e, out);
    for (const auto& [move, act] :
         { std::pair(Move::Open, Act::Open), std::pair(Move::Stop, Act::Stop), std::pair(Move::Close, Act::Close) })
    {
        if (MoveCover(id, e, move))
        {
            out.acts.push_back(act);
        }
    }
    if (e.position && Can(e, kCanPlace))
    {
        out.bars.push_back({ .level = Level::Open, .value = *e.position, .says = Percent(*e.position) });
    }
    if (e.tilt && e.features && Can(e, kCanTilt))
    {
        out.bars.push_back({ .level = Level::Tilt, .value = *e.tilt, .says = Percent(*e.tilt) });
    }
}

void TakePlayer(const Entity& e, Details& out)
{
    out.on = e.state == "playing";
    if (Can(e, kCanGoBack))
    {
        out.acts.push_back(Act::Back);
    }
    out.acts.push_back(out.on ? Act::Pause : Act::Play);
    if (Can(e, kCanSkip))
    {
        out.acts.push_back(Act::Next);
    }
    if (e.volume && Can(e, kCanSetVolume))
    {
        const float value = *e.volume * 100.0f;
        out.bars.push_back({ .level = Level::Volume, .value = value, .says = Percent(value) });
    }
    out.value = Drawable(e.title);
    out.under = Drawable(e.artist);
    // What it plays: its own sources, and what it can find. The name of the
    // song is over it, in the head
    if (e.features && Can(e, kCanBrowse) && Can(e, kCanPlayMedia))
    {
        out.list = ListKind::Music;
        out.value.clear();
        out.under.clear();
    }
    out.choice = ChoiceOf(e.options, e.option, &NiceName);
    if (out.choice && out.list != ListKind::None && out.choice->options.size() > 4)
    {
        out.choice.reset();
    }
}

void TakeAlarm(const Entity& e, Details& out)
{
    out.on = e.state != "disarmed";
    Details::Choice choice;
    for (const Arm& arm : kArms)
    {
        if (arm.needs == 0 || Can(e, arm.needs))
        {
            if (e.state == arm.state)
            {
                choice.picked = static_cast<int>(choice.options.size());
            }
            choice.options.emplace_back(arm.option);
            choice.names.emplace_back(arm.name);
        }
    }
    out.choice = std::move(choice);
    out.value = Nice(e.state);
    out.under = e.state == "triggered" ? "It is going off"
                : e.state == "pending" ? "It goes off unless it is turned off"
                : e.state == "arming"  ? "On in a moment"
                                       : "";
}

void TakeNumber(const Entity& e, Details& out)
{
    const std::optional<float> now = e.Value();
    if (!now)
    {
        out.value = Nice(e.state);
        return;
    }
    const float least = e.least.value_or(0.0f);
    const float span = std::max(e.most.value_or(100.0f) - least, 1.0e-6f);
    const float value = std::clamp((*now - least) / span * 100.0f, 0.0f, 100.0f);
    out.bars.push_back({ .level = Level::Number, .value = value, .says = Measured(*now, e.unit) });
}

void TakeHumidifier(const Entity& e, Details& out)
{
    out.switches = true;
    out.on = e.state == "on";
    if (e.wanted)
    {
        out.bars.push_back(
            { .level = Level::Humidity, .value = *e.wanted, .least = e.least.value_or(0.0f), .says = Percent(*e.wanted) });
    }
    out.choice = ChoiceOf(e.options, e.option, &NiceName);
    if (e.humidity)
    {
        out.value = Percent(*e.humidity);
        out.under = "Humidity now";
    }
}

void TakeUpdate(const Entity& e, Details& out)
{
    out.on = e.state == "on";
    if (e.installing)
    {
        out.value = e.progress ? std::format("Installing · {}", Percent(*e.progress)) : "Installing";
    }
    else
    {
        out.value = out.on ? Drawable(e.latest) : std::string("Up to date");
    }
    out.under = e.installed.empty() ? std::string() : "Now on " + Drawable(e.installed);
    if (out.on && !e.installing)
    {
        if (Can(e, kCanInstall))
        {
            out.acts.push_back(Act::Install);
        }
        out.acts.push_back(Act::Skip);
    }
}

void TakeVacuum(const Entity& e, Details& out)
{
    out.on = e.state == "cleaning" || e.state == "returning";
    if (e.state != "cleaning")
    {
        out.acts.push_back(Act::Clean);
    }
    else if (Can(e, kCanRest))
    {
        out.acts.push_back(Act::Rest);
    }
    if (e.state != "docked" && e.state != "returning" && GoesHome(e))
    {
        out.acts.push_back(Act::GoHome);
    }
    if (e.battery)
    {
        out.value = Percent(*e.battery);
        out.under = "Battery";
    }
}
}

std::optional<Opening::Kind> OpeningOf(std::string_view domain, std::string_view cls)
{
    using Kind = Opening::Kind;
    struct Pair
    {
        std::string_view cls;
        Kind kind;
    };
    static constexpr std::array<Pair, 10> kCovers{ { { "", Kind::Roller },
                                                     { "shade", Kind::Roller },
                                                     { "blind", Kind::Slats },
                                                     { "shutter", Kind::Shutter },
                                                     { "curtain", Kind::Curtain },
                                                     { "window", Kind::Window },
                                                     { "door", Kind::Door },
                                                     { "garage", Kind::Garage },
                                                     { "gate", Kind::Gate },
                                                     { "awning", Kind::Awning } } };
    static constexpr std::array<Pair, 4> kSensors{ { { "door", Kind::Door },
                                                     { "opening", Kind::Door },
                                                     { "window", Kind::Window },
                                                     { "garage_door", Kind::Garage } } };
    const std::span<const Pair> kinds = domain == "cover"           ? std::span<const Pair>(kCovers)
                                        : domain == "binary_sensor" ? std::span<const Pair>(kSensors)
                                                                    : std::span<const Pair>();
    const auto found = std::ranges::find(kinds, cls, &Pair::cls);
    return found != kinds.end() ? std::optional(found->kind) : std::nullopt;
}

std::string ModeName(std::string_view mode)
{
    struct Name
    {
        std::string_view mode;
        std::string_view name;
    };
    static constexpr std::array<Name, 6> kNames{ { { "heat", "Heat" },
                                                   { "cool", "Cool" },
                                                   { "heat_cool", "Both" },
                                                   { "auto", "Auto" },
                                                   { "dry", "Dry" },
                                                   { "fan_only", "Fan" } } };
    const auto found = std::ranges::find(kNames, mode, &Name::mode);
    return found != kNames.end() ? std::string(found->name) : Drawable(mode);
}

std::optional<ServiceCall> ChooseCall(const std::string& id, const std::string& option)
{
    const std::string_view domain = DomainOf(id);
    if (domain == "alarm_control_panel")
    {
        return Plain(id, "alarm_" + option);
    }
    if (domain == "climate")
    {
        return SetMode(id, option);
    }
    if (domain == "water_heater")
    {
        return With(id, "set_operation_mode", "operation_mode", option);
    }
    if (domain == "humidifier")
    {
        return With(id, "set_mode", "mode", option);
    }
    if (domain == "select" || domain == "input_select")
    {
        return With(id, "select_option", "option", option);
    }
    if (domain == "media_player")
    {
        return With(id, "select_source", "source", option);
    }
    return std::nullopt;
}

float NumberAt(const Entity& number, float percent)
{
    const float least = number.least.value_or(0.0f);
    const float most = std::max(number.most.value_or(100.0f), least);
    float value = least + std::clamp(percent, 0.0f, 100.0f) / 100.0f * (most - least);
    if (number.stride && *number.stride > 0.0f)
    {
        value = least + std::round((value - least) / *number.stride) * *number.stride;
    }
    // 0.1 * 3 is 0.30000000000000004
    value = std::round(value * 1.0e6f) / 1.0e6f;
    return std::clamp(value, least, most);
}

int HumidityAt(const Entity& humidifier, float percent)
{
    const float least = humidifier.least.value_or(0.0f);
    const float most = std::max(humidifier.most.value_or(100.0f), least);
    float value = std::clamp(percent, least, most);
    if (humidifier.stride && *humidifier.stride > 0.0f)
    {
        value = least + std::round((value - least) / *humidifier.stride) * *humidifier.stride;
    }
    return static_cast<int>(std::lround(std::clamp(value, least, most)));
}

Details DetailsOf(const Spot& spot, const Entities& entities)
{
    Details out;
    if (spot.ids.empty())
    {
        return out;
    }
    const std::string& id = spot.ids.front();
    const std::string_view domain = DomainOf(id);
    const ThingState thing = ThingOf(spot, entities, std::nullopt);
    out.known = thing.known;
    const auto found = entities.find(id);
    out.kind = KindWord(id, found != entities.end() ? std::string_view(found->second.cls) : std::string_view());
    if (domain == "camera")
    {
        out.camera = true;
        return out;
    }
    if (!out.known)
    {
        return out;
    }
    const Entity& e = entities.contains(id) ? entities.find(id)->second : Entity{};
    if (domain == "light")
    {
        TakeLight(spot, entities, out);
    }
    else if (domain == "climate" || domain == "water_heater")
    {
        TakeHeat(e, out);
        if (domain == "water_heater")
        {
            out.switches = out.switches || Can(e, kCanWaterOnOff);
            if (out.on)
            {
                out.choice = ChoiceOf(e.modes, e.state, &NiceName);
            }
        }
    }
    else if (domain == "alarm_control_panel")
    {
        TakeAlarm(e, out);
    }
    else if (domain == "number" || domain == "input_number")
    {
        TakeNumber(e, out);
    }
    else if (domain == "select" || domain == "input_select")
    {
        out.choice = ChoiceOf(e.options, e.state, &NiceName);
        out.value = out.choice ? std::string() : Nice(e.state);
    }
    else if (domain == "humidifier")
    {
        TakeHumidifier(e, out);
    }
    else if (domain == "siren")
    {
        out.on = e.state == "on";
        out.acts = { out.on ? Act::Silence : Act::Sound };
    }
    else if (domain == "update")
    {
        TakeUpdate(e, out);
    }
    else if (domain == "automation")
    {
        out.switches = true;
        out.on = e.state == "on";
        out.acts = { Act::Run };
    }
    else if (domain == "calendar")
    {
        out.on = e.state == "on";
        out.list = ListKind::Events;
    }
    else if (domain == "todo")
    {
        out.list = ListKind::Items;
        out.adds = Can(e, kCanAddItems);
        out.removes = Can(e, kCanRemoveItems);
    }
    else if (domain == "cover")
    {
        TakeCover(id, e, out);
    }
    else if (domain == "valve")
    {
        out.on = e.state != "closed";
        out.acts = { Act::Open, Act::Close };
    }
    else if (domain == "media_player")
    {
        TakePlayer(e, out);
    }
    else if (domain == "vacuum")
    {
        TakeVacuum(e, out);
    }
    else if (domain == "lock")
    {
        out.on = thing.on;
        out.acts = { e.state == "locked" ? Act::Unlock : Act::Lock };
    }
    else if (domain == "scene" || domain == "script" || domain == "button" || domain == "input_button")
    {
        out.acts = { Act::Run };
    }
    else if (Switches(domain))
    {
        out.switches = true;
        out.on = thing.on;
        if (domain == "fan" && e.speed && Can(e, kCanSetSpeed))
        {
            const float value = out.on ? *e.speed : 0.0f;
            out.bars.push_back(
                { .level = Level::Speed, .value = value, .says = out.on ? Percent(value) : std::string("Off") });
        }
    }
    else
    {
        out.on = thing.on;
        TakeOpening(domain, e, out);
        // With a drawing of it, its name says the rest
        out.value = out.opening ? std::string() : thing.says;
    }
    return out;
}

}
