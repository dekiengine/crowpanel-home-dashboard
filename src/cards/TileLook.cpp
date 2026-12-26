#include "cards/TileLook.h"

#include "ha/Words.h"

#include <algorithm>
#include <array>
#include <cmath>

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

namespace
{
// What the tile does not show already: how bright it is, and whether it is on
std::string Rest(const ThingState& thing)
{
    constexpr std::string_view kDot = " · ";
    const size_t dot = thing.says.find(kDot);
    const std::string_view first = std::string_view(thing.says).substr(0, dot);
    const bool shown = thing.taps && (first == "On" || first == "Off" ||
                                      (thing.levels && !first.ends_with("ing") && !first.ends_with("answer")));
    return !shown ? thing.says : dot == std::string::npos ? std::string() : thing.says.substr(dot + kDot.size());
}

// Its button is lit: what is switched on, heats, or is an open blind; not a way in
bool Fills(const ThingState& thing)
{
    constexpr std::array<std::string_view, 3> kOwnWay{ "door", "lock", "unlock" };
    return thing.on && thing.taps && !thing.warns && std::ranges::find(kOwnWay, thing.icon) == kOwnWay.end();
}
}  // namespace

Deki::Color LitColour(const TileLook& look)
{
    return look.icon == "bulb" ? look.colour : kAccent;
}

Deki::Color InkOn(const Deki::Color& colour)
{
    constexpr float kLight = 0.36f;
    const Deki::Color ink(29, 26, 24);
    return colour == kAccent ? kDarkText : Luminance({ colour.r, colour.g, colour.b }) > kLight ? ink : kWhite;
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
        if (!r.lightKnown)
        {
            add("No answer");
        }
    }
    // What is open says more than the heating: there is room for two
    if (!r.way.empty())
    {
        add(r.way);
    }
    return out;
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
                                               : kAccent,
             .fills = r.hasLight ? r.on && r.lightKnown : r.waysOpen == 0 && !r.hasClimate && r.running > 0,
             .level =
                 r.hasLight && r.on && r.lightKnown && r.dims ? std::optional(r.brightness / 100.0f) : std::nullopt };
}

TileLook LookOf(const ThingState& thing)
{
    return { .name = thing.name,
             .says = Rest(thing),
             .corner = thing.corner,
             .icon = thing.cools && thing.icon == "flame" ? std::string_view("snow") : thing.icon,
             .colour = thing.tint                                                     ? SwatchColour(*thing.tint)
                       : thing.tone                                                   ? kToneChip[*thing.tone]
                       : thing.cools                                                  ? kCool
                       : thing.warns || thing.icon == "bulb" || thing.icon == "flame" ? kWarm
                       : thing.icon == "blinds"                                       ? kBlind
                                                                                      : kAccent,
             .fills = Fills(thing),
             .level = thing.levels && thing.known ? std::optional(thing.percent / 100.0f) : std::nullopt };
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
