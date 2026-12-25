#pragma once

// The panel's colours. Somebody picks two, of the tiles and of the buttons;
// the page behind them, the texts, the lines and the speckles in the ceramic
// follow from those, so that everything can be read on any of them.

#include "art/Painter.h"
#include "net/Json.h"

#include <array>
#include <cstdint>
#include <string>

namespace Home
{

struct ThemeChoice
{
    Rgb tile{ 0xF4, 0xF0, 0xE8 };
    Rgb button{ 0xEC, 0x5A, 0x24 };

    bool operator==(const ThemeChoice&) const = default;
};

// What there is to pick from; there is also one of somebody's own.
inline constexpr std::array<Rgb, 6> kTileColours{ { { 0xF4, 0xF0, 0xE8 },
                                                    { 0xE6, 0xD3, 0xB6 },
                                                    { 0xC8, 0xD3, 0xBC },
                                                    { 0xC3, 0xD3, 0xDF },
                                                    { 0xEE, 0xD0, 0xC8 },
                                                    { 0x26, 0x29, 0x30 } } };
inline constexpr std::array<Rgb, 6> kButtonColours{ { { 0xEC, 0x5A, 0x24 },
                                                      { 0xF0, 0xB3, 0x2E },
                                                      { 0x3C, 0x7F, 0x5B },
                                                      { 0x2E, 0x66, 0xD0 },
                                                      { 0x7A, 0x52, 0xC8 },
                                                      { 0xD8, 0x43, 0x6E } } };

// Every colour the panel is drawn in, by what it is for. No two are the same,
// so what is on the screen can be taken from one palette to another.
struct Palette
{
    enum Use : uint8_t
    {
        // Behind the tiles
        Page,
        Tile,
        Text,
        // What matters less, and what matters nearly as much
        Dim,
        Soft,
        Told,
        Accent,
        OnAccent,
        // The picked one of several, and a button that is on
        Picked,
        On,
        // What a slider or a bar runs in: on a page, and on a tile
        Track,
        Groove,
        // Behind the icon of what is off
        BadgeOff,
        Popup,
        Warm,
        Cool,
        Green,
        Red,
        // The page once more, for where a list fades into it: what a picture is
        // tinted in comes out a step darker than what is filled
        Fade,
        kUses,
    };
    std::array<Rgb, kUses> colours{};

    const Rgb& operator[](Use use) const { return colours[use]; }
    bool operator==(const Palette&) const = default;
};

Palette PaletteOf(const ThemeChoice& choice);
// The colours gen_scene.py writes the scenes in: PaletteOf of the first ones
// there are to pick. Worked out beforehand, so that they are there before
// anything runs.
inline constexpr Palette kScenePalette{ { {
    { 0xD6, 0xCE, 0xC5 }, { 0xF4, 0xF0, 0xE8 }, { 0x1D, 0x1A, 0x18 }, { 0x73, 0x70, 0x6B }, { 0x55, 0x52, 0x4E },
    { 0x3B, 0x38, 0x35 }, { 0xEC, 0x5A, 0x24 }, { 0xFF, 0xFE, 0xFC }, { 0xD8, 0xD4, 0xCD }, { 0xF1, 0xBA, 0xA1 },
    { 0xDC, 0xD8, 0xD1 }, { 0xBC, 0xB8, 0xB2 }, { 0xE1, 0xDD, 0xD5 }, { 0xF4, 0xF0, 0xE7 }, { 0xB9, 0x5A, 0x06 },
    { 0x1F, 0x6F, 0xB8 }, { 0x23, 0x7D, 0x48 }, { 0xC8, 0x2A, 0x2A }, { 0xD7, 0xD0, 0xC7 },
} } };

constexpr const Palette& ScenePalette()
{
    return kScenePalette;
}

// How bright a colour is to the eye, 0 to 1
float Luminance(const Rgb& c);
// So dark that what is on it is light
bool IsDark(const Rgb& tile);
// The same hue with its lightness and saturation this many times
Rgb Shifted(const Rgb& c, float light, float full);
// A colour from its hue, how light and how full it is, each 0 to 1
Rgb FromHue(float hue, float light, float full);
Rgb Between(const Rgb& a, const Rgb& b, float t);

std::string ToJson(const ThemeChoice& choice);
// What makes no sense is as in `usual`.
ThemeChoice ThemeFromJson(const JsonView& json, const ThemeChoice& usual);

}  // namespace Home
