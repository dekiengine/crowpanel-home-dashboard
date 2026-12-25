#pragma once

// Draws glazed ceramic: a colour with small speckles in it, a soft light from
// the top left, a bright line where the edge turns, a darker foot and its
// shadow. All of it is worked out, so there are no pictures to keep, and any
// size and colour can be had. CeramicComponent puts it on the screen.

#include "common/Theme.h"

#include <cstddef>
#include <cstdint>

namespace Home
{

struct GlazeLook
{
    Rgb colour{};
    // Of a button rather than of a tile: its speckles are of its own colour
    bool button = false;
    // Of the corners, in pixels
    float round = 0.0f;
    // Which part of the speckles it has: two tiles side by side are not alike
    uint32_t seed = 0;
    // Pressed into the ceramic rather than laid on it: what a slider runs in
    bool carved = false;
    // A carved ring, or a part of one: how thick it is in pixels, 0 for none,
    // and from where to where, in radians, against the clock from the right
    float ring = 0.0f;
    float from = 0.0f;
    float to = 0.0f;
};

// Its picture is a little larger than the ceramic, for the shadow.
struct GlazeSize
{
    static constexpr int kSide = 3;
    static constexpr int kAbove = 2;
    static constexpr int kBelow = 16;
    // Of colour (RGB565), and of how much it covers
    static constexpr int kBytes = 3;

    int width = 0;
    int height = 0;

    int Wide() const { return width + 2 * kSide; }
    int Rows() const { return kAbove + height + kBelow; }
    size_t Bytes() const { return static_cast<size_t>(Wide()) * static_cast<size_t>(Rows()) * kBytes; }
    bool operator==(const GlazeSize&) const = default;
};

// The speckles, one byte a pixel; they repeat after this many both ways.
inline constexpr int kSpeckleSide = 512;
void PaintSpeckles(uint8_t* out);

// `spans`: for every row from where to where it is solid.
void PaintGlaze(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out, int16_t* spans);

}  // namespace Home
