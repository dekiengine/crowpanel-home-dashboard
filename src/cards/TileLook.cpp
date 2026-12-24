#include "cards/TileLook.h"

#include "ha/Words.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Home
{

namespace
{
const Deki::Color kBlind(200, 187, 164);
}

Deki::Color Mix(const Deki::Color& a, const Deki::Color& b, float t)
{
    const auto mix = [t](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::lerp(x, y, t) + 0.5f); };
    return Deki::Color(mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b));
}

std::string RoomSays(const House::Room& r)
{
    std::string out;
    const auto add = [&out](std::string_view what)
    {
        out += out.empty() ? "" : " · ";
        out += what;
    };
    if (r.hasLight)
    {
        add(!r.lightKnown ? "No answer" : r.on && !r.dims ? "On" : LightText(r.on, r.brightness));
    }
    // What is open says more than the heating: there is room for two
    if (!r.way.empty())
    {
        add(r.way);
    }
    else if (r.air == Air::Heating || r.air == Air::Cooling)
    {
        add(r.air == Air::Heating ? "Heating" : "Cooling");
    }
    if (r.running > 0 && out.empty())
    {
        add(std::format("{} on", r.running));
    }
    return !out.empty() ? out : r.others > 0 ? "All off" : r.ways > 0 ? "All closed" : std::string();
}

Deki::Color SwatchColour(const Swatch& colour)
{
    return Soft(HueToColour(colour.hue, colour.saturation));
}

TileLook LookOfNew()
{
    return { .name = "Show more", .says = {}, .corner = {}, .icon = "plus" };
}

TileLook LookOf(const House::Room& r)
{
    return { .name = r.name,
             .says = RoomSays(r),
             .corner = r.now ? Degrees(*r.now) : std::string(),
             .icon = r.hasLight              ? "bulb"
                     : r.waysOpen > 0        ? "door"
                     : r.air == Air::Cooling ? "snow"
                     : r.hasClimate          ? "flame"
                                             : "house",
             .colour = r.hasLight && r.tint    ? SwatchColour(*r.tint)
                       : r.hasLight            ? kToneChip[r.tone]
                       : r.waysOpen > 0        ? kWarm
                       : r.air == Air::Cooling ? kCool
                       : r.hasClimate          ? kWarm
                                               : kAccent };
}

TileLook LookOf(const ThingState& thing)
{
    return { .name = thing.name,
             .says = thing.says,
             .corner = thing.corner,
             .icon = thing.cools && thing.icon == "flame" ? std::string_view("snow") : thing.icon,
             .colour = thing.tint                                                     ? SwatchColour(*thing.tint)
                       : thing.tone                                                   ? kToneChip[*thing.tone]
                       : thing.cools                                                  ? kCool
                       : thing.warns || thing.icon == "bulb" || thing.icon == "flame" ? kWarm
                       : thing.icon == "blinds"                                       ? kBlind
                                                                                      : kAccent };
}

namespace
{
float Lit(bool on, float percent)
{
    return on ? std::lerp(kLitLeast, 1.0f, percent / 100.0f) : 0.0f;
}
}

float LitOf(const House::Room& r)
{
    const bool on = r.hasLight       ? r.on && r.lightKnown
                    : r.waysOpen > 0 ? true
                    : r.hasClimate   ? r.air == Air::Heating || r.air == Air::Cooling
                                     : r.running > 0;
    return Lit(on, r.brightness);
}

float LitOf(const ThingState& thing)
{
    return Lit(thing.on, thing.percent);
}

}
