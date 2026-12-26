#pragma once

// Draws glazed ceramic: a colour with small speckles in it, a soft light from
// the top left, a bright line where the edge turns, a darker foot and its
// shadow. All of it is worked out, so there are no pictures to keep, and any
// size and colour can be had. What is large is cut from one plate as large as
// the screen, each where it lies, with its light laid over it.
// CeramicComponent puts it on the screen.

#include "common/Theme.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Home
{

// A place of the plate. By eights, as its dither goes.
struct GlazeSpot
{
    int x = 0;
    int y = 0;

    bool operator==(const GlazeSpot&) const = default;
};

struct GlazeLook
{
    Rgb colour{};
    // Of a button rather than of a tile: its speckles are of its own colour
    bool button = false;
    // Of the corners, in pixels
    float round = 0.0f;
    // Which part of the speckles it has: two tiles side by side are not alike
    uint32_t seed = 0;
    // Cut from the plate (PaintPlate), and from which place of it
    bool cut = false;
    GlazeSpot spot{};
    // Pressed into the ceramic rather than laid on it: what a slider runs in
    bool carved = false;
    // Only its shade and its light, to lie over what fills it
    bool shade = false;
    // Of that only what its upper edge throws, gone at its foot
    bool brow = false;
    // A carved ring, or a part of one: how thick it is in pixels, 0 for none,
    // and from where to where, in radians, against the clock from the right
    float ring = 0.0f;
    float from = 0.0f;
    float to = 0.0f;
    // What it lies on, where its picture is solid
    Rgb ground{};
};

// Its picture is a little larger than the ceramic, for the shadow.
struct GlazeSize
{
    static constexpr int kSide = 3;
    static constexpr int kAbove = 2;
    static constexpr int kBelow = 16;

    int width = 0;
    int height = 0;
    // How far its shadow may reach under it
    int below = kBelow;
    // With what it lies on painted behind it, so that nothing shows through:
    // drawn as a plain picture, which is a good deal quicker
    bool solid = false;

    int Wide() const { return width + 2 * kSide; }
    int Rows() const { return kAbove + height + below; }
    // Of colour (RGB565), and where it is not solid of how much it covers
    int PixelBytes() const { return solid ? 2 : 3; }
    size_t Bytes() const { return static_cast<size_t>(Wide()) * static_cast<size_t>(Rows()) * PixelBytes(); }
    bool operator==(const GlazeSize&) const = default;
};

// A part of that picture, from the corner of the ceramic
struct GlazePart
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const GlazePart&) const = default;
};

// The speckles, one byte a pixel; they repeat after this many both ways.
inline constexpr int kSpeckleSide = 512;
void PaintSpeckles(uint8_t* out);

// `spans`: for every row from where to where it is solid; none for a picture
// that is solid all over. What is carved is never that.
void PaintGlaze(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out, int16_t* spans);
// Only that part of it, row after row; not of what is carved. What is cut has
// no shine there.
void PaintGlazePart(const GlazeLook& look, const GlazeSize& size, const GlazePart& part, const uint8_t* speckles,
                    uint8_t* out);

// The same for a picture (RGB565A8) that is seen through a hole in the
// ceramic: the shade and the light of its walls, painted into it. A few pixels
// at its edge are the ceramic's. `groove`: what is carved elsewhere has.
void PressIn(uint8_t* pixels, int width, int height, float round, const Rgb& groove);

// The plate that large ceramic is cut from, in RGB565; it repeats both ways
inline constexpr int kPlateWide = 1024;
inline constexpr int kPlateTall = 512;
void PaintPlate(const Rgb& colour, const uint8_t* speckles, uint16_t* out);

// The light at the top left of what is cut, past which it is gone: white, and
// how much of it (RGB565A8). Of one of a few sizes, so that tiles share it.
struct GlazeShine
{
    int width = 0;
    int height = 0;

    bool operator==(const GlazeShine&) const = default;
};
GlazeShine ShineOf(const GlazeSize& size);
void PaintShine(const GlazeLook& look, const GlazeShine& shine, uint8_t* out);

// One of the pieces that what is cut is drawn as, the first at the bottom
struct GlazeCut
{
    enum class From
    {
        Plate,
        // White over all of the plate: for one lighter than the plate is
        Wash,
        // Painted for the one tile
        Corners,
        // Of all tiles of a colour: the light and the foot along the sides,
        // and the shadow
        Frame,
        Shine
    };
    // Where on the tile
    GlazePart area;
    From from = From::Plate;
    // Of the corners and the frame: where its pixels begin, and which part of
    // the ceramic they are. One column or row stands for as many as there are.
    size_t at = 0;
    GlazePart painted;
    bool through = false;
    // From which place of it
    int fromX = 0;
    int fromY = 0;

    size_t Bytes() const;
};
std::vector<GlazeCut> CutsOf(const GlazeSize& size, float round, const GlazeSpot& spot, bool washed = false);

size_t CornersBytes(const GlazeSize& size, float round);
void PaintCorners(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out);
// The same for tiles of any size with that much below, solid or not
size_t FrameBytes(const GlazeSize& size);
void PaintFrame(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out);

// How large one has to be at least to be cut
int LeastCut(float round);

}  // namespace Home
