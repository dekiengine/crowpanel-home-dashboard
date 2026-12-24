#include "ha/Entity.h"

#include "ha/HomeRename.h"

#include "ha/Places.h"
#include "ha/Thing.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>

namespace Home
{

namespace
{

std::optional<float> Real(const JsonView& value)
{
    const std::optional<double> number = value.Number();
    return number ? std::optional<float>(static_cast<float>(*number)) : std::nullopt;
}

// Takes one attribute in. A value that is null or gone empties it.
void TakeAttribute(Entity& e, std::string_view key, const JsonView& value)
{
    struct Number
    {
        std::string_view key;
        std::optional<float> Entity::* field;
    };
    struct Words
    {
        std::string_view key;
        std::string Entity::* field;
    };
    static constexpr std::array<Number, 29> kNumbers{ {
        { "wind_speed", &Entity::wind },
        { "min", &Entity::least },
        { "max", &Entity::most },
        { "step", &Entity::stride },
        { "min_humidity", &Entity::least },
        { "max_humidity", &Entity::most },
        { "target_humidity_step", &Entity::stride },
        { "humidity", &Entity::wanted },
        { "update_percentage", &Entity::progress },
        { "percentage", &Entity::speed },
        { "volume_level", &Entity::volume },
        { "target_temp_low", &Entity::low },
        { "target_temp_high", &Entity::high },
        { "brightness", &Entity::brightness },
        { "color_temp_kelvin", &Entity::kelvin },
        { "min_color_temp_kelvin", &Entity::minKelvin },
        { "max_color_temp_kelvin", &Entity::maxKelvin },
        { "temperature", &Entity::target },
        { "current_temperature", &Entity::current },
        { "current_humidity", &Entity::humidity },
        { "min_temp", &Entity::minTarget },
        { "max_temp", &Entity::maxTarget },
        { "target_temp_step", &Entity::step },
        { "current_position", &Entity::position },
        { "current_tilt_position", &Entity::tilt },
        { "supported_features", &Entity::features },
        { "media_duration", &Entity::duration },
        { "media_position", &Entity::played },
        { "battery_level", &Entity::battery },
    } };
    static constexpr std::array<Words, 20> kWords{ {
        { "wind_speed_unit", &Entity::windUnit },
        { "precipitation_unit", &Entity::unit },
        { "mode", &Entity::option },
        { "source", &Entity::option },
        { "installed_version", &Entity::installed },
        { "latest_version", &Entity::latest },
        { "last_triggered", &Entity::lastRun },
        { "message", &Entity::message },
        { "start_time", &Entity::startsAt },
        { "end_time", &Entity::endsAt },
        { "color_mode", &Entity::colourMode },
        { "friendly_name", &Entity::name },
        { "hvac_action", &Entity::action },
        { "media_title", &Entity::title },
        { "media_artist", &Entity::artist },
        { "media_position_updated_at", &Entity::playedAt },
        { "unit_of_measurement", &Entity::unit },
        { "device_class", &Entity::cls },
        { "entity_picture", &Entity::picture },
        { "code_format", &Entity::codeFormat },
    } };
    for (const Number& n : kNumbers)
    {
        if (n.key == key)
        {
            e.*n.field = Real(value);
            return;
        }
    }
    for (const Words& w : kWords)
    {
        if (w.key == key)
        {
            e.*w.field = value.Text();
            return;
        }
    }
    if (key == "hvac_modes" || key == "operation_list")
    {
        e.modes.clear();
        value.ForEachItem([&e](const JsonView& item) { e.modes.push_back(item.Text()); });
        return;
    }
    if (key == "options" || key == "available_modes" || key == "source_list")
    {
        e.options.clear();
        value.ForEachItem(
            [&e](const JsonView& item)
            {
                if (e.options.size() < kMostOptions)
                {
                    e.options.push_back(item.Text());
                }
            });
        return;
    }
    if (key == "code_arm_required" || key == "all_day")
    {
        (key == "all_day" ? e.allDay : e.codeToArm) = value.Bool();
        return;
    }
    if (key == "in_progress")
    {
        // A number in older ones: how far it got
        e.installing = value.Bool() || Real(value).value_or(0.0f) > 0.0f;
        return;
    }
    if (key == "hs_color")
    {
        e.hue.reset();
        e.saturation.reset();
        if (value.IsArray())
        {
            int i = 0;
            value.ForEachItem(
                [&e, &i](const JsonView& item)
                {
                    (i == 0 ? e.hue : e.saturation) = Real(item);
                    ++i;
                });
        }
        return;
    }
    if (key == "supported_color_modes")
    {
        e.dims = false;
        e.colours = false;
        e.tints = false;
        value.ForEachItem(
            [&e](const JsonView& item)
            {
                const std::string mode = item.Text();
                // "onoff" alone is a light that only switches; "white" and
                // "brightness" dim but keep their colour
                e.dims = e.dims || (!mode.empty() && mode != "onoff" && mode != "unknown");
                e.colours = e.colours ||
                            (e.dims && mode != "onoff" && mode != "unknown" && mode != "brightness" && mode != "white");
                e.tints = e.tints || IsTintMode(mode);
            });
    }
}

// The parts of a state given: "s" the state, "a" its attributes.
void TakeParts(Entity& e, const JsonView& parts)
{
    if (const JsonView state = parts["s"]; state.IsString())
    {
        e.state = state.Text();
    }
    parts["a"].ForEachMember([&e](const std::string& key, const JsonView& value) { TakeAttribute(e, key, value); });
}

std::optional<int> Digits(std::string_view text, size_t at, size_t count)
{
    if (at + count > text.size())
    {
        return std::nullopt;
    }
    int value = 0;
    const char* from = text.data() + at;
    const auto [end, error] = std::from_chars(from, from + count, value);
    return error == std::errc() && end == from + count ? std::optional<int>(value) : std::nullopt;
}

const Entity* Find(const Entities& entities, const std::string& id)
{
    const auto it = id.empty() ? entities.end() : entities.find(id);
    return it != entities.end() && it->second.Available() ? &it->second : nullptr;
}

// Paler than this is a white
constexpr float kLeastTint = 5.0f;

void TakeLights(const RoomPlan& room, const Entities& entities, RoomState& out)
{
    out.hasLight = !room.lights.empty();
    float sum = 0.0f;
    int lit = 0;
    std::optional<float> kelvin;
    for (const std::string& id : room.lights)
    {
        const Entity* light = Find(entities, id);
        if (!light)
        {
            continue;
        }
        out.lightKnown = true;
        out.dims = out.dims || light->dims;
        out.colours = out.colours || light->colours;
        out.tints = out.tints || light->tints;
        if (light->state != "on")
        {
            continue;
        }
        out.on = true;
        ++lit;
        if (!out.tint && IsTintMode(light->colourMode) && light->hue && light->saturation &&
            *light->saturation >= kLeastTint)
        {
            out.tint = Swatch{ .hue = static_cast<int>(std::lround(*light->hue)),
                               .saturation = static_cast<int>(std::lround(*light->saturation)) };
        }
        // One that only switches is all on
        sum += light->brightness ? *light->brightness / 255.0f * 100.0f : 100.0f;
        if (!kelvin)
        {
            kelvin = light->kelvin;
        }
    }
    if (lit > 0)
    {
        out.brightness = std::clamp(std::round(sum / static_cast<float>(lit)), 1.0f, 100.0f);
    }
    out.tone = kelvin ? ToneOf(*kelvin) : 1;
}

void TakeClimate(const Entity& climate, RoomState& out)
{
    out.climateKnown = true;
    out.target = climate.target;
    out.minTarget = climate.minTarget.value_or(out.minTarget);
    out.maxTarget = std::max(climate.maxTarget.value_or(out.maxTarget), out.minTarget + 1.0f);
    out.step = climate.step.value_or(out.step) > 0.0f ? climate.step.value_or(out.step) : 0.5f;
    out.now = climate.current;
    out.humidity = climate.humidity;
    out.climateSwitches = std::ranges::contains(climate.modes, std::string_view("off")) && climate.modes.size() > 1;
    out.air = AirOf(climate);
}

char Small(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
}
}

std::string ShortName(const std::string& name, std::string_view room)
{
    const size_t n = room.size();
    if (n == 0 || name.size() < n + 2 || name[n] != ' ' ||
        !std::ranges::equal(room, std::string_view(name).substr(0, n), {}, Small, Small))
    {
        return name;
    }
    std::string rest = name.substr(n + 1);
    if (rest[0] >= 'a' && rest[0] <= 'z')
    {
        rest[0] = static_cast<char>(rest[0] - 32);
    }
    return rest;
}

bool Mentions(std::string_view name, std::string_view room)
{
    return !std::ranges::search(name, room, {}, Small, Small).empty() || room.empty();
}

Air AirOf(const Entity& climate)
{
    const std::string& action = climate.action;
    return climate.state == "off"                          ? Air::Off
           : action == "heating" || action == "preheating" ? Air::Heating
           : action == "cooling"                           ? Air::Cooling
           : !action.empty()                               ? Air::Idle
                                                           : Air::Unknown;
}

bool Entity::Available() const
{
    return !state.empty() && state != "unavailable" && state != "unknown";
}

std::optional<float> Entity::Value() const
{
    float value = 0.0f;
    const auto [end, error] = std::from_chars(state.data(), state.data() + state.size(), value);
    const bool ok =
        !state.empty() && error == std::errc() && end == state.data() + state.size() && std::isfinite(value);
    return ok ? std::optional<float>(value) : std::nullopt;
}

std::vector<std::string> ApplyEvent(const JsonView& event, Entities& entities)
{
    std::vector<std::string> touched;
    event["a"].ForEachMember(
        [&](const std::string& id, const JsonView& parts)
        {
            Entity e;
            TakeParts(e, parts);
            // The kind is not part of a name: the icon says it
            e.name = std::string(WithoutKind(e.name, id));
            entities[id] = std::move(e);
            touched.push_back(id);
        });
    event["c"].ForEachMember(
        [&](const std::string& id, const JsonView& change)
        {
            const auto it = entities.find(id);
            if (it == entities.end())
            {
                return;
            }
            change["-"]["a"].ForEachItem([&it](const JsonView& key) { TakeAttribute(it->second, key.Text(), {}); });
            TakeParts(it->second, change["+"]);
            it->second.name = std::string(WithoutKind(it->second.name, id));
            touched.push_back(id);
        });
    event["r"].ForEachItem(
        [&](const JsonView& id)
        {
            entities[id.Text()] = {};
            touched.push_back(id.Text());
        });
    return touched;
}

namespace
{
void TakeWays(const RoomPlan& room, const Entities& entities, RoomState& out)
{
    for (const std::string& id : room.devices)
    {
        const Entity* device = Find(entities, id);
        const bool lock = DomainOf(id) == "lock";
        if (!device || !device->Available() || !(lock || (DomainOf(id) == "cover" && IsWayIn(device->cls))))
        {
            continue;
        }
        ++out.ways;
        if (device->state != (lock ? "locked" : "closed"))
        {
            ++out.waysOpen;
            out.way = lock ? std::string("Unlocked") : std::string(KindWord(id, device->cls)) + " open";
        }
    }
    if (out.waysOpen > 1)
    {
        out.way = std::to_string(out.waysOpen) + " open";
    }
}
}

RoomState StateOf(const RoomPlan& room, const Entities& entities)
{
    RoomState out;
    TakeLights(room, entities, out);
    out.hasClimate = !room.climate.empty();
    if (const Entity* climate = Find(entities, room.climate))
    {
        TakeClimate(*climate, out);
    }
    // A sensor of its own says more than the one in the thermostat
    if (const Entity* sensor = Find(entities, room.temperature); sensor && sensor->Value())
    {
        out.now = sensor->Value();
    }
    if (const Entity* sensor = Find(entities, room.humidity); sensor && sensor->Value())
    {
        out.humidity = sensor->Value();
    }
    for (const std::string& id : room.devices)
    {
        if (Switches(DomainOf(id)))
        {
            ++out.others;
            const Entity* device = Find(entities, id);
            out.running += device && device->state == "on" ? 1 : 0;
        }
    }
    TakeWays(room, entities, out);
    return out;
}

std::string ModeToStart(const Entity& climate, std::string_view last)
{
    for (const std::string_view mode : { last, std::string_view("heat_cool"), std::string_view("auto"),
                                         std::string_view("heat"), std::string_view("cool") })
    {
        if (!mode.empty() && mode != "off" && std::ranges::contains(climate.modes, mode))
        {
            return std::string(mode);
        }
    }
    const auto any = std::ranges::find_if(climate.modes, [](const std::string& mode) { return mode != "off"; });
    return any != climate.modes.end() ? *any : std::string();
}

std::optional<int> SwatchOf(const Swatch& colour)
{
    // A lamp says a little other than it was asked
    constexpr int kHueApart = 6;
    constexpr int kSaturationApart = 12;
    for (int i = 0; i < kSwatchCount; ++i)
    {
        const int apart = std::abs((colour.hue - kSwatches[i].hue + 540) % 360 - 180);
        if (apart <= kHueApart && std::abs(colour.saturation - kSwatches[i].saturation) <= kSaturationApart)
        {
            return i;
        }
    }
    return std::nullopt;
}

bool IsTintMode(std::string_view mode)
{
    return mode == "hs" || mode == "rgb" || mode == "xy" || mode == "rgbw" || mode == "rgbww";
}

int ToneOf(float kelvin)
{
    return kelvin < 3350.0f ? 0 : kelvin < 5000.0f ? 1 : 2;
}

std::optional<double> ReadTime(std::string_view iso)
{
    const auto year = Digits(iso, 0, 4);
    const auto month = Digits(iso, 5, 2);
    const auto day = Digits(iso, 8, 2);
    const auto hour = Digits(iso, 11, 2);
    const auto minute = Digits(iso, 14, 2);
    const auto second = Digits(iso, 17, 2);
    if (!year || !month || !day || !hour || !minute || !second)
    {
        return std::nullopt;
    }
    const std::chrono::year_month_day date{ std::chrono::year(*year), std::chrono::month(static_cast<unsigned>(*month)),
                                            std::chrono::day(static_cast<unsigned>(*day)) };
    if (!date.ok())
    {
        return std::nullopt;
    }
    double out = static_cast<double>(std::chrono::sys_days(date).time_since_epoch().count()) * 86400.0 +
                 *hour * 3600.0 + *minute * 60.0 + *second;
    // The offset: "+01:00" at the end; "Z" or none is UTC
    if (const size_t sign = iso.find_first_of("+-", 19); sign != std::string_view::npos)
    {
        const auto offsetHour = Digits(iso, sign + 1, 2);
        const auto offsetMinute = Digits(iso, sign + 4, 2);
        if (!offsetHour || !offsetMinute)
        {
            return std::nullopt;
        }
        const double offset = *offsetHour * 3600.0 + *offsetMinute * 60.0;
        out += iso[sign] == '+' ? -offset : offset;
    }
    return out;
}

bool OnlyDigits(std::string_view format)
{
    if (format == "number")
    {
        return true;
    }
    // "\\d" is a number; a letter or a point left over stands for more
    char before = 0;
    for (const char c : format)
    {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if ((c == '.' && before != '\\') || (letter && !(c == 'd' && before == '\\')))
        {
            return false;
        }
        before = c;
    }
    return true;
}

}
