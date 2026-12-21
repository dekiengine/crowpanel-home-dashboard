#include "art/OpeningArt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Home
{

namespace
{
using Kind = Opening::Kind;

constexpr Rgb kWallTop{ 34, 45, 63 };
constexpr Rgb kWallLow{ 27, 36, 51 };
constexpr Rgb kFloor{ 21, 28, 41 };
constexpr Rgb kFrame{ 168, 180, 202 };
constexpr Rgb kFrameDark{ 112, 124, 148 };
constexpr Rgb kShade{ 8, 12, 20 };
constexpr Rgb kCloth{ 232, 218, 192 };
constexpr Rgb kClothDark{ 190, 172, 142 };
constexpr Rgb kMetal{ 182, 192, 210 };
constexpr Rgb kMetalDark{ 128, 139, 160 };
constexpr Rgb kDoor{ 66, 128, 160 };
constexpr Rgb kDoorDark{ 44, 94, 122 };
constexpr Rgb kBrass{ 236, 214, 168 };
constexpr Rgb kAwning{ 59, 150, 200 };
constexpr Rgb kLamp{ 255, 206, 140 };

struct Area
{
    float x0;
    float y0;
    float x1;
    float y1;

    float Wide() const { return x1 - x0; }
    float Tall() const { return y1 - y0; }
};
// The glass of a window, and what each of the others opens
constexpr Area kGlass{ 92.0f, 24.0f, 232.0f, 150.0f };
constexpr Area kDoorway{ 122.0f, 22.0f, 206.0f, 168.0f };
constexpr Area kGarage{ 64.0f, 42.0f, 260.0f, 162.0f };
constexpr Area kGateway{ 66.0f, 44.0f, 258.0f, 160.0f };
constexpr Area kPatio{ 120.0f, 62.0f, 204.0f, 160.0f };

// Where the drawing is in a frame
struct Fit
{
    Fit(int width, int height)
        : scale(std::min(static_cast<float>(width) / kOpeningWide,
                         static_cast<float>(height) / kOpeningTall)),
          left((static_cast<float>(width) - kOpeningWide * scale) * 0.5f),
          top((static_cast<float>(height) - kOpeningTall * scale) * 0.5f)
    {
    }

    float scale;
    float left;
    float top;
};

Painter On(const Canvas& canvas)
{
    const Fit fit(canvas.width, canvas.height);
    return Painter(canvas, fit.scale, fit.left, fit.top);
}

// In the drawing's own measure
Area AreaOf(Kind kind)
{
    switch (kind)
    {
        case Kind::Curtain: return { 74.0f, 14.0f, 250.0f, 167.0f };
        case Kind::Window: return { 64.0f, 12.0f, 260.0f, 162.0f };
        case Kind::Door: return { 82.0f, 4.0f, 212.0f, 186.0f };
        case Kind::Garage: return kGarage;
        case Kind::Gate: return { kGateway.x0, 33.0f, 284.0f, 165.0f };
        case Kind::Awning: return { 66.0f, 33.0f, 258.0f, 124.0f };
        default: return { 83.0f, 11.0f, 241.0f, 165.0f };
    }
}

// The sky with the sun or the moon, and hills
void PaintOutside(Painter& on, const Area& area, bool night)
{
    on.Clip(area.x0, area.y0, area.x1, area.y1);
    on.Box(area.x0, area.y0, area.x1, area.y1,
           night ? Ink({ 14, 22, 48 }, { 52, 70, 116 }) : Ink({ 84, 158, 216 }, { 198, 226, 238 }));
    const float x = area.x1 - area.Wide() * 0.26f;
    const float y = area.y0 + area.Tall() * 0.26f;
    if (night)
    {
        on.Disc(x, y, 11.0f, Rgb{ 232, 236, 246 });
        on.Disc(x - 5.0f, y - 3.0f, 9.5f, Rgb{ 22, 32, 64 });
        constexpr std::array<Dot, 7> kStars{
            { { 0.12f, 0.16f }, { 0.30f, 0.30f }, { 0.44f, 0.10f }, { 0.55f, 0.38f }, { 0.18f, 0.48f }, { 0.92f, 0.46f },
              { 0.62f, 0.20f } }
        };
        for (const Dot& star : kStars)
        {
            on.Disc(area.x0 + star.x * area.Wide(), area.y0 + star.y * area.Tall(), 1.1f, Rgb{ 214, 222, 244 });
        }
    }
    else
    {
        on.Disc(x, y, 18.0f, Ink(Rgb{ 255, 236, 180 }, 0.35f));
        on.Disc(x, y, 12.0f, Rgb{ 255, 222, 130 });
        const float cloud = area.x0 + area.Wide() * 0.24f;
        for (const auto& [dx, dy, r] : { std::array{ 0.0f, 0.0f, 7.0f }, std::array{ 10.0f, -3.0f, 9.0f },
                                         std::array{ 21.0f, 0.0f, 7.0f } })
        {
            on.Disc(cloud + dx, y + 4.0f + dy, r, Ink(Rgb{ 255, 255, 255 }, 0.85f));
        }
    }
    const float hill = area.Wide() * 0.66f;
    const float low = area.y1 + hill - area.Tall() * 0.27f;
    on.Disc(area.x0 + area.Wide() * 0.16f, low, hill,
            night ? Rgb{ 30, 48, 74 } : Rgb{ 132, 182, 140 });
    on.Disc(area.x0 + area.Wide() * 0.86f, low + 8.0f, hill,
            night ? Rgb{ 22, 38, 60 } : Rgb{ 96, 156, 118 });
    on.ClipNone();
}

// The room a window or a door is in
void PaintRoom(Painter& on, const Canvas& canvas, bool floor)
{
    // Past the drawing too, where the frame is wider
    Painter all(canvas);
    const float wide = static_cast<float>(canvas.width);
    const float tall = static_cast<float>(canvas.height);
    all.Box(0.0f, 0.0f, wide, tall, Ink(kWallTop, kWallLow));
    if (floor)
    {
        const float at = 168.0f / kOpeningTall * tall;
        all.Box(0.0f, at, wide, tall, kFloor);
        on.Box(-400.0f, 166.0f, 800.0f, 168.0f, Rgb{ 46, 59, 82 });
    }
}

// The frame around a hole in the wall
void PaintEdge(Painter& on, const Area& area, float thick, Rgb colour, float round)
{
    on.Box(area.x0 - thick, area.y0 - thick, area.x1 + thick, area.y1 + thick, colour, round);
}

void PaintPanes(Painter& on)
{
    const float middle = (kGlass.x0 + kGlass.x1) * 0.5f;
    on.Box(middle - 2.5f, kGlass.y0, middle + 2.5f, kGlass.y1, kFrame);
    for (const float x : { kGlass.x0 + 12.0f, middle + 14.0f })
    {
        // The light on the glass
        const std::array<Dot, 4> shine{
            { { x + 16.0f, kGlass.y0 + 8.0f }, { x + 25.0f, kGlass.y0 + 8.0f }, { x + 3.0f, kGlass.y0 + 58.0f },
              { x - 6.0f, kGlass.y0 + 58.0f } }
        };
        on.Fill(shine, Ink(Rgb{ 255, 255, 255 }, 0.16f));
    }
}

void PaintSill(Painter& on)
{
    on.Box(kGlass.x0 - 14.0f, kGlass.y1 + 5.0f, kGlass.x1 + 14.0f, kGlass.y1 + 13.0f, Ink(kFrame, kFrameDark), 3.0f);
}

// A leaf that turns on one side: where a place of it is, `u` from its hinge and
// `v` from its top, both 0 to 1. What comes nearer looks larger.
struct Leaf
{
    float hinge;
    float top;
    float bottom;
    // Below 0: its hinge is at the right
    float wide;
    float turn;

    Dot At(float u, float v) const
    {
        const float near = 1.0f + std::sin(turn) * u * std::fabs(wide) / 420.0f;
        const float middle = (top + bottom) * 0.5f;
        return { hinge + std::cos(turn) * u * wide * near, middle + (v - 0.5f) * (bottom - top) * near };
    }

    std::array<Dot, 4> Part(float u0, float v0, float u1, float v1) const
    {
        return { { At(u0, v0), At(u1, v0), At(u1, v1), At(u0, v1) } };
    }
};

void PaintWindowLeaf(Painter& on, const Leaf& leaf, bool night)
{
    const float edge = 5.0f / std::fabs(leaf.wide);
    const float flat = 5.0f / (leaf.bottom - leaf.top);
    on.Fill(leaf.Part(0.0f, 0.0f, 1.0f, flat), kFrame);
    on.Fill(leaf.Part(0.0f, 1.0f - flat, 1.0f, 1.0f), kFrame);
    on.Fill(leaf.Part(0.0f, flat, edge, 1.0f - flat), kFrame);
    on.Fill(leaf.Part(1.0f - edge, flat, 1.0f, 1.0f - flat), kFrame);
    const float glass = 0.14f + 0.14f * std::sin(leaf.turn);
    on.Fill(leaf.Part(edge, flat, 1.0f - edge, 1.0f - flat),
            Ink(night ? Rgb{ 120, 150, 210 } : Rgb{ 214, 238, 250 }, glass));
    const std::array<Dot, 4> shine{ { leaf.At(0.42f, 0.10f), leaf.At(0.56f, 0.10f), leaf.At(0.28f, 0.50f),
                                      leaf.At(0.14f, 0.50f) } };
    on.Fill(shine, Ink(Rgb{ 255, 255, 255 }, 0.20f));
    on.Line(leaf.At(1.0f, 0.0f), leaf.At(1.0f, 1.0f), 2.5f, kFrame);
    on.Fill(leaf.Part(1.0f - edge * 0.8f, 0.46f, 1.0f - edge * 0.2f, 0.58f), kFrameDark);
}

void PaintDoorLeaf(Painter& on, const Leaf& leaf)
{
    const float light = std::cos(leaf.turn);
    const Rgb face = Mix(kDoorDark, kDoor, 0.5f + 0.5f * light);
    const Rgb deep = Mix(face, kShade, 0.25f);
    on.Fill(leaf.Part(0.0f, 0.0f, 1.0f, 1.0f), Ink(face, Mix(face, kShade, 0.12f)));
    for (const auto& [v0, v1] : { std::pair(0.08f, 0.40f), std::pair(0.50f, 0.92f) })
    {
        on.Fill(leaf.Part(0.14f, v0, 0.86f, v1), deep);
        on.Fill(leaf.Part(0.18f, v0 + 0.025f, 0.82f, v1 - 0.025f), Ink(Mix(face, deep, 0.35f)));
    }
    on.Line(leaf.At(1.0f, 0.0f), leaf.At(1.0f, 1.0f), 1.0f + 2.5f * std::sin(leaf.turn), Mix(kDoor, kFrame, 0.3f));
    const Dot knob = leaf.At(0.91f, 0.455f);
    on.Box(knob.x - 2.2f, knob.y - 6.0f, knob.x + 2.2f, knob.y + 7.0f, kBrass, 2.2f);
}

void PaintCar(Painter& on)
{
    const float x = (kGarage.x0 + kGarage.x1) * 0.5f;
    const float floor = kGarage.y1;
    on.Box(x - 58.0f, floor - 5.0f, x + 58.0f, floor, Ink(kShade, 0.5f), 2.0f);
    on.Box(x - 48.0f, floor - 16.0f, x - 30.0f, floor - 1.0f, Rgb{ 14, 18, 26 }, 3.0f);
    on.Box(x + 30.0f, floor - 16.0f, x + 48.0f, floor - 1.0f, Rgb{ 14, 18, 26 }, 3.0f);
    const std::array<Dot, 4> roof{
        { { x - 32.0f, floor - 72.0f }, { x + 32.0f, floor - 72.0f }, { x + 45.0f, floor - 42.0f }, { x - 45.0f, floor - 42.0f } }
    };
    on.Fill(roof, Rgb{ 150, 72, 70 });
    const std::array<Dot, 4> glass{
        { { x - 27.0f, floor - 67.0f }, { x + 27.0f, floor - 67.0f }, { x + 37.0f, floor - 44.0f }, { x - 37.0f, floor - 44.0f } }
    };
    on.Fill(glass, Ink(Rgb{ 92, 118, 146 }, Rgb{ 58, 78, 104 }));
    on.Box(x - 54.0f, floor - 45.0f, x + 54.0f, floor - 9.0f, Ink(Rgb{ 198, 92, 86 }, Rgb{ 146, 62, 62 }), 8.0f);
    on.Box(x - 49.0f, floor - 37.0f, x - 33.0f, floor - 28.0f, Rgb{ 255, 232, 180 }, 4.0f);
    on.Box(x + 33.0f, floor - 37.0f, x + 49.0f, floor - 28.0f, Rgb{ 255, 232, 180 }, 4.0f);
    on.Box(x - 16.0f, floor - 26.0f, x + 16.0f, floor - 17.0f, Rgb{ 226, 230, 238 }, 1.5f);
}

void PaintHouse(const Canvas& canvas, bool night)
{
    Painter all(canvas);
    PaintOutside(all, { 0.0f, 0.0f, static_cast<float>(canvas.width), 162.0f / kOpeningTall * static_cast<float>(canvas.height) },
                 night);
    const float ground = 162.0f / kOpeningTall * static_cast<float>(canvas.height);
    all.Box(0.0f, ground, static_cast<float>(canvas.width), static_cast<float>(canvas.height),
            night ? Ink({ 34, 42, 58 }, { 24, 30, 44 }) : Ink({ 96, 108, 124 }, { 70, 82, 100 }));
}

void PaintRoller(Painter& on, float open)
{
    const float end = kGlass.y1 - open * (kGlass.Tall() - 8.0f);
    on.Box(kGlass.x0 - 1.0f, kGlass.y0, kGlass.x1 + 1.0f, end, Ink(Mix(kCloth, kClothDark, 0.25f), kCloth));
    // The shade of the roll on it
    on.Box(kGlass.x0 - 1.0f, kGlass.y0, kGlass.x1 + 1.0f, std::min(end, kGlass.y0 + 7.0f), Ink(kShade, 0.16f));
    on.Box(kGlass.x0 - 1.0f, end - 5.0f, kGlass.x1 + 1.0f, end, kClothDark, 1.5f);
    const float middle = (kGlass.x0 + kGlass.x1) * 0.5f;
    on.Line({ middle, end }, { middle, end + 9.0f }, 1.2f, kFrame);
    on.Disc(middle, end + 11.0f, 2.8f, kFrame);
}

void PaintSlats(Painter& on, float open, float slats, bool solid)
{
    constexpr float kPitch = 10.5f;
    const float end = kGlass.y1 - open * (kGlass.Tall() - 6.0f);
    const float x0 = kGlass.x0 - 1.0f;
    const float x1 = kGlass.x1 + 1.0f;
    on.Clip(0.0f, kGlass.y0, static_cast<float>(kOpeningWide), kGlass.y1 + 5.0f);
    for (float low = end; low > kGlass.y0; low -= kPitch)
    {
        if (solid)
        {
            on.Box(x0, low - kPitch, x1, low, Ink(kMetal, Mix(kMetal, kMetalDark, 0.65f)));
            on.Box(x0, low - 1.2f, x1, low, Mix(kMetalDark, kShade, 0.35f));
            continue;
        }
        const float tall = std::lerp(kPitch + 1.0f, 2.4f, slats);
        const float middle = low - kPitch * 0.5f;
        on.Box(x0, middle - tall * 0.5f, x1, middle + tall * 0.5f, Ink(kCloth, Mix(kCloth, kClothDark, 0.7f)), 1.0f);
    }
    if (!solid)
    {
        for (const float x : { x0 + 24.0f, x1 - 24.0f })
        {
            on.Box(x - 0.8f, kGlass.y0, x + 0.8f, end, kClothDark);
        }
    }
    on.Box(x0, end - 4.0f, x1, end + 1.0f, solid ? kMetalDark : kClothDark, 1.5f);
    on.ClipNone();
}

void PaintCurtains(Painter& on, float open)
{
    constexpr int kFolds = 7;
    constexpr float kTop = 15.0f;
    constexpr float kBottom = 166.0f;
    const float left = kGlass.x0 - 16.0f;
    const float right = kGlass.x1 + 16.0f;
    const float half = (right - left) * 0.5f;
    const float wide = std::lerp(half + 1.0f, 30.0f, open) / kFolds;
    for (int side = 0; side < 2; ++side)
    {
        for (int fold = 0; fold < kFolds; ++fold)
        {
            const float from = static_cast<float>(fold) * wide;
            const auto box = [&](float a, float b, Rgb colour, float down)
            {
                const float x0 = side == 0 ? left + a : right - b;
                const float x1 = side == 0 ? left + b : right - a;
                on.Box(x0, kTop, x1, kBottom - down, Ink(colour, Mix(colour, kShade, 0.14f)));
            };
            // Each is lit on the side of the middle of the window
            box(from, from + wide * 0.30f + 0.4f, Mix(kClothDark, kShade, 0.22f), 2.0f);
            box(from + wide * 0.30f, from + wide * 0.55f + 0.4f, Mix(kCloth, kClothDark, 0.8f), 0.8f);
            box(from + wide * 0.55f, from + wide + 0.4f, kCloth, 0.0f);
        }
    }
}

void PaintGarageDoor(Painter& on, float open)
{
    constexpr int kParts = 5;
    const float tall = kGarage.Tall() / kParts;
    const float end = kGarage.y1 - open * (kGarage.Tall() - 7.0f);
    on.Clip(kGarage.x0, kGarage.y0, kGarage.x1, kGarage.y1);
    for (int part = 0; part < kParts; ++part)
    {
        const float low = end - static_cast<float>(part) * tall;
        on.Box(kGarage.x0, low - tall, kGarage.x1, low, Ink(kMetal, Mix(kMetal, kMetalDark, 0.5f)));
        on.Box(kGarage.x0, low - 1.6f, kGarage.x1, low, Mix(kMetalDark, kShade, 0.3f));
        for (int i = 0; i < 4; ++i)
        {
            const float x = kGarage.x0 + kGarage.Wide() * (static_cast<float>(i) + 0.5f) / 4.0f;
            // The top one has windows
            const bool window = part == kParts - 1;
            on.Box(x - 19.0f, low - tall + 6.0f, x + 19.0f, low - 7.0f,
                   window ? Ink({ 70, 92, 122 }, { 44, 60, 86 }) : Ink(Mix(kMetal, kMetalDark, 0.55f)), 2.5f);
        }
    }
    on.Box(kGarage.x0, end - 3.0f, kGarage.x1, end, Rgb{ 40, 48, 64 });
    // The shade of the wall over it
    on.Box(kGarage.x0, kGarage.y0, kGarage.x1, kGarage.y0 + 5.0f, Ink(kShade, 0.28f));
    on.ClipNone();
}

void PaintGateLeaf(Painter& on, float open)
{
    constexpr int kBars = 13;
    const float by = open * (kGateway.Wide() - 14.0f);
    const float top = kGateway.y0 + 18.0f;
    const float x0 = kGateway.x0 + by;
    const float x1 = kGateway.x1 + by;
    const Rgb iron{ 58, 70, 94 };
    const Rgb light{ 92, 106, 134 };
    on.Clip(kGateway.x0, 0.0f, kGateway.x1, kGateway.y1);
    for (int i = 0; i <= kBars; ++i)
    {
        const float x = std::lerp(x0 + 3.0f, x1 - 3.0f, static_cast<float>(i) / kBars);
        on.Box(x - 2.4f, top - 6.0f, x + 2.4f, kGateway.y1 - 5.0f, iron, 2.0f);
        on.Box(x - 2.4f, top - 6.0f, x - 0.9f, kGateway.y1 - 5.0f, light);
    }
    for (const float y : { top + 4.0f, kGateway.y1 - 14.0f })
    {
        on.Box(x0, y, x1, y + 6.0f, Ink(light, iron));
    }
    on.ClipNone();
}

void PaintPillar(Painter& on, float x)
{
    on.Box(x - 11.0f, 42.0f, x + 11.0f, 164.0f, Ink(Rgb{ 150, 160, 180 }, Rgb{ 112, 122, 144 }));
    on.Box(x + 4.0f, 42.0f, x + 11.0f, 164.0f, Ink(kShade, 0.14f));
    on.Box(x - 14.0f, 34.0f, x + 14.0f, 43.0f, kFrame, 2.0f);
}

void PaintAwning(Painter& on, float open)
{
    constexpr int kStripes = 11;
    constexpr float kBack = 40.0f;
    const float reach = std::lerp(0.04f, 1.0f, open);
    const float front = kBack + 8.0f + 58.0f * reach;
    const float flare = 20.0f * reach;
    const float x0 = 88.0f;
    const float x1 = 236.0f;
    const auto at = [&](float u, float v)
    { return Dot{ std::lerp(std::lerp(x0, x1, u), std::lerp(x0 - flare, x1 + flare, u), v), std::lerp(kBack, front, v) }; };
    // Its shade on the wall
    on.Box(x0 - 2.0f, front, x1 + 2.0f, front + 16.0f * reach, Ink(kShade, 0.26f));
    for (int i = 0; i < kStripes; ++i)
    {
        const float u0 = static_cast<float>(i) / kStripes;
        const float u1 = static_cast<float>(i + 1) / kStripes;
        const Rgb colour = i % 2 == 0 ? kAwning : Rgb{ 236, 240, 246 };
        on.Fill(std::array<Dot, 4>{ { at(u0, 0.0f), at(u1, 0.0f), at(u1, 1.0f), at(u0, 1.0f) } },
                Ink(Mix(colour, kShade, 0.22f), colour));
        const Dot a = at(u0, 1.0f);
        const Dot b = at(u1, 1.0f);
        on.Box(a.x, a.y - 1.0f, b.x, a.y + 9.0f, Mix(colour, kShade, 0.12f), 4.0f);
        on.Box(a.x, a.y - 1.0f, b.x, a.y + 4.0f, Mix(colour, kShade, 0.12f));
    }
    on.Box(x0 - 5.0f, kBack - 6.0f, x1 + 5.0f, kBack + 3.0f, Ink(kMetal, kMetalDark), 4.0f);
}

float Turn(float open, float most)
{
    return open * most * std::numbers::pi_v<float> / 180.0f;
}
}

Region MovesIn(int width, int height, Kind kind)
{
    const Fit fit(width, height);
    const Area area = AreaOf(kind);
    // Even ones: its middle is then on a whole pixel, as the picture's is
    const auto first = [](float from, float place, float scale)
    { return std::max(0, static_cast<int>(std::floor((from + place * scale) * 0.5f)) * 2); };
    const auto last = [](float from, float place, float scale, int most)
    { return std::min(most, static_cast<int>(std::ceil((from + place * scale) * 0.5f)) * 2); };
    return { .x0 = first(fit.left, area.x0, fit.scale),
             .y0 = first(fit.top, area.y0, fit.scale),
             .x1 = last(fit.left, area.x1, fit.scale, width),
             .y1 = last(fit.top, area.y1, fit.scale, height) };
}

void PaintAround(const Canvas& canvas, Kind kind, bool night)
{
    Painter on = On(canvas);
    switch (kind)
    {
        case Kind::Roller:
        case Kind::Slats:
        case Kind::Shutter:
        case Kind::Curtain:
        case Kind::Window:
            PaintRoom(on, canvas, false);
            PaintEdge(on, kGlass, 5.0f, kFrame, 4.0f);
            PaintOutside(on, kGlass, night);
            if (kind != Kind::Window)
            {
                PaintPanes(on);
            }
            PaintSill(on);
            if (kind == Kind::Curtain)
            {
                on.Box(66.0f, 10.5f, 258.0f, 14.5f, Ink(kFrame, kFrameDark), 2.0f);
                on.Disc(65.0f, 12.5f, 4.0f, kFrame);
                on.Disc(259.0f, 12.5f, 4.0f, kFrame);
            }
            break;
        case Kind::Door:
        {
            PaintRoom(on, canvas, true);
            PaintEdge(on, { kDoorway.x0, kDoorway.y0, kDoorway.x1, kDoorway.y1 - 6.0f }, 6.0f, kFrame, 3.0f);
            PaintOutside(on, kDoorway, night);
            const std::array<Dot, 4> path{ { { 156.0f, 138.0f }, { 172.0f, 138.0f }, { 200.0f, 168.0f }, { 128.0f, 168.0f } } };
            on.Fill(path, night ? Rgb{ 62, 72, 94 } : Rgb{ 214, 202, 178 });
            break;
        }
        case Kind::Garage:
            PaintHouse(canvas, night);
            on.Box(40.0f, 22.0f, 284.0f, 162.0f, Ink(Rgb{ 74, 90, 118 }, Rgb{ 58, 72, 98 }));
            on.Box(30.0f, 14.0f, 294.0f, 25.0f, Ink(kMetalDark, Rgb{ 84, 96, 120 }), 2.0f);
            PaintEdge(on, { kGarage.x0, kGarage.y0, kGarage.x1, kGarage.y1 - 5.0f }, 5.0f, kFrame, 2.0f);
            on.Box(kGarage.x0, kGarage.y0, kGarage.x1, kGarage.y1, Ink(Rgb{ 24, 30, 42 }, Rgb{ 44, 52, 70 }));
            on.Clip(kGarage.x0, kGarage.y0, kGarage.x1, kGarage.y1);
            on.Disc(162.0f, kGarage.y0, 60.0f, Ink(kLamp, 0.06f));
            on.Disc(162.0f, kGarage.y0, 34.0f, Ink(kLamp, 0.10f));
            on.ClipNone();
            on.Box(148.0f, kGarage.y0, 176.0f, kGarage.y0 + 4.0f, kLamp, 2.0f);
            PaintCar(on);
            break;
        case Kind::Gate:
        {
            PaintHouse(canvas, night);
            const std::array<Dot, 4> path{ { { 150.0f, 118.0f }, { 174.0f, 118.0f }, { 262.0f, 190.0f }, { 62.0f, 190.0f } } };
            on.Fill(path, night ? Rgb{ 56, 66, 88 } : Rgb{ 190, 184, 172 });
            for (const auto& [x0, x1] : { std::pair(-400.0f, 52.0f), std::pair(272.0f, 800.0f) })
            {
                on.Box(x0, 62.0f, x1, 164.0f, Ink(Rgb{ 96, 108, 132 }, Rgb{ 76, 88, 112 }));
                on.Box(x0, 56.0f, x1, 63.0f, kFrameDark);
            }
            PaintPillar(on, 55.0f);
            PaintPillar(on, 269.0f);
            break;
        }
        case Kind::Awning:
            PaintHouse(canvas, night);
            on.Box(52.0f, 12.0f, 272.0f, 164.0f, Ink(Rgb{ 84, 100, 130 }, Rgb{ 66, 80, 108 }));
            on.Box(44.0f, 6.0f, 280.0f, 16.0f, Ink(kMetalDark, Rgb{ 84, 96, 120 }), 2.0f);
            PaintEdge(on, { kPatio.x0, kPatio.y0, kPatio.x1, kPatio.y1 - 1.0f }, 4.0f, kFrame, 2.0f);
            on.Box(kPatio.x0, kPatio.y0, kPatio.x1, kPatio.y1,
                   night ? Ink({ 250, 208, 146 }, { 206, 150, 96 }) : Ink({ 96, 128, 160 }, { 62, 86, 116 }));
            on.Box(160.0f, kPatio.y0, 164.0f, kPatio.y1, kFrame);
            break;
    }
}

void PaintOpening(const Canvas& canvas, Kind kind, float open, float slats, bool night)
{
    Painter on = On(canvas);
    open = std::clamp(open, 0.0f, 1.0f);
    switch (kind)
    {
        case Kind::Roller: PaintRoller(on, open); break;
        case Kind::Slats: PaintSlats(on, open, std::clamp(slats, 0.0f, 1.0f), false); break;
        case Kind::Shutter: PaintSlats(on, open, 0.0f, true); break;
        case Kind::Curtain: PaintCurtains(on, open); return;
        case Kind::Window:
        {
            const float half = kGlass.Wide() * 0.5f;
            const float turn = Turn(open, 108.0f);
            PaintWindowLeaf(on, { kGlass.x0, kGlass.y0, kGlass.y1, half, turn }, night);
            PaintWindowLeaf(on, { kGlass.x1, kGlass.y0, kGlass.y1, -half, turn }, night);
            return;
        }
        case Kind::Door:
            PaintDoorLeaf(on, { kDoorway.x0, kDoorway.y0, kDoorway.y1, kDoorway.Wide(), Turn(open, 112.0f) });
            return;
        case Kind::Garage: PaintGarageDoor(on, open); return;
        case Kind::Gate:
            PaintGateLeaf(on, open);
            PaintPillar(on, 269.0f);
            return;
        case Kind::Awning: PaintAwning(on, open); return;
    }
    // The box a blind comes out of
    on.Box(kGlass.x0 - 8.0f, kGlass.y0 - 12.0f, kGlass.x1 + 8.0f, kGlass.y0 + 1.0f, Ink(kFrame, kFrameDark), 4.0f);
}

void ShineThrough(const Canvas& canvas, const Canvas& from, float strength)
{
    // All three colours at once, spread out so that none runs into the next
    constexpr uint32_t kSpread = 0x07E0F81F;
    const auto weight = static_cast<uint32_t>(std::lround(std::clamp(strength, 0.0f, 1.0f) * 32.0f));
    const auto spread = [](uint16_t pixel) { return (pixel | static_cast<uint32_t>(pixel) << 16) & kSpread; };
    for (int y = canvas.part.y0; y < canvas.part.y1; ++y)
    {
        uint16_t* out = canvas.Row(y) + canvas.part.x0;
        const uint16_t* in = from.Row(y) + canvas.part.x0;
        for (int x = canvas.part.x0; x < canvas.part.x1; ++x, ++out, ++in)
        {
            // Most of it is the same in both
            if (*out != *in)
            {
                const uint32_t mixed = ((spread(*out) * (32 - weight) + spread(*in) * weight) >> 5) & kSpread;
                *out = static_cast<uint16_t>(mixed | mixed >> 16);
            }
        }
    }
}
}
