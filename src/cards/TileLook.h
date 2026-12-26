#pragma once

// How a tile of the board looks: its words, its icon and the colour of its
// button, for a room or a device; and how lit it is drawn.

#include "common/Style.h"
#include "ha/Thing.h"
#include "home/House.h"

#include <optional>
#include <string>
#include <string_view>

namespace Home
{

struct TileLook
{
    std::string name;
    std::string says;
    // In the corner: how warm it is
    std::string corner;
    std::string_view icon{};
    Deki::Color colour{};
    // The whole tile is lit, as somebody switched it on
    bool fills = false;
    // How bright, or how far open, 0 to 1
    std::optional<float> level{};
};

// How lit a room with its light at its lowest is drawn
inline constexpr float kLitLeast = 0.3f;

// The last tile while a page is changed: for more on it.
TileLook LookOfNew();
TileLook LookOf(const House::Room& room);
TileLook LookOf(const ThingState& thing);

// The colour of its button and its bar while it is on: a lamp's own, so that
// it is seen from afar which it shows. And of what is on that.
Deki::Color LitColour(const TileLook& look);
Deki::Color InkOn(const Deki::Color& colour);

// 0 off; on, from kLitLeast at its lowest to 1
float LitOf(const House::Room& room);
float LitOf(const ThingState& thing);

// What goes on in the room, on one line: "80% · Heating"; in one with only
// plugs and such, how many are on.
std::string RoomSays(const House::Room& room);

// A light's colour as the panel shows it: on a tile's button, a dot to pick, a
// light's bar.
Deki::Color SwatchColour(const Swatch& colour);

// From `a` to `b`, `t` of the way.
Deki::Color Mix(const Deki::Color& a, const Deki::Color& b, float t);

}
