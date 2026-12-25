#include "common/Theme.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

namespace Home
{

namespace
{
constexpr Rgb kInk{ 0x1D, 0x1A, 0x18 };
constexpr Rgb kChalk{ 0xF7, 0xF4, 0xEF };
// On the buttons; not all white, which a picture is that has no tint
constexpr Rgb kSnow{ 0xFF, 0xFE, 0xFC };

float Linear(uint8_t v)
{
    return std::pow(static_cast<float>(v) / 255.0f, 2.2f);
}

uint8_t Byte(float v)
{
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

Rgb ColourFrom(const JsonView& json, const Rgb& usual)
{
    const std::optional<double> n = json.Number();
    if (!n || *n < 0 || *n > 0xFFFFFF)
    {
        return usual;
    }
    const auto v = static_cast<uint32_t>(*n);
    return { static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v) };
}

int Number(const Rgb& c)
{
    return c.r << 16 | c.g << 8 | c.b;
}
}  // namespace

float Luminance(const Rgb& c)
{
    return Linear(c.r) * 0.2126f + Linear(c.g) * 0.7152f + Linear(c.b) * 0.0722f;
}

bool IsDark(const Rgb& tile)
{
    return Luminance(tile) < 0.18f;
}

Rgb Between(const Rgb& a, const Rgb& b, float t)
{
    const auto mix = [t](uint8_t x, uint8_t y)
    { return static_cast<uint8_t>(std::lerp(static_cast<float>(x), static_cast<float>(y), t) + 0.5f); };
    return { mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b) };
}

Rgb Shifted(const Rgb& c, float light, float full)
{
    const float r = static_cast<float>(c.r) / 255.0f;
    const float g = static_cast<float>(c.g) / 255.0f;
    const float b = static_cast<float>(c.b) / 255.0f;
    const float high = std::max({ r, g, b });
    const float low = std::min({ r, g, b });
    const float span = high - low;
    const float was = (high + low) * 0.5f;
    if (span <= 0.0f)
    {
        const uint8_t grey = Byte(was * light);
        return { grey, grey, grey };
    }
    const float saturation = std::min(1.0f, span / (1.0f - std::fabs(2.0f * was - 1.0f)) * full);
    const float l = std::clamp(was * light, 0.0f, 1.0f);
    const float chroma = (1.0f - std::fabs(2.0f * l - 1.0f)) * saturation;
    // Where each channel was between the lowest and the highest is the hue
    const auto channel = [&](float v) { return Byte(l - chroma * 0.5f + chroma * (v - low) / span); };
    return { channel(r), channel(g), channel(b) };
}

Rgb FromHue(float hue, float light, float full)
{
    const float chroma = (1.0f - std::fabs(2.0f * light - 1.0f)) * full;
    const auto channel = [&](float at)
    {
        const float apart = std::fabs(std::remainder(hue * 360.0f - at, 360.0f));
        return Byte(light - chroma * 0.5f + chroma * std::clamp(2.0f - apart / 60.0f, 0.0f, 1.0f));
    };
    return { channel(0.0f), channel(120.0f), channel(240.0f) };
}

namespace
{
// So far apart, as the web's rule for text has it
constexpr float kReads = 4.5f;
constexpr float kReadsDim = 3.0f;

float Apart(const Rgb& a, const Rgb& b)
{
    const float x = Luminance(a) + 0.05f;
    const float y = Luminance(b) + 0.05f;
    return std::max(x, y) / std::min(x, y);
}
}  // namespace

// The panel shows 32 steps of red and blue, and 64 of green. A large face of one
// colour is one of those, or it is a little green.
Rgb OnScreen(const Rgb& c)
{
    const auto snap = [](uint8_t value, int most)
    {
        return static_cast<uint8_t>(
            std::lround(std::lround(value * most / 255.0f) * 255.0f / static_cast<float>(most)));
    };
    return { snap(c.r, 31), snap(c.g, 63), snap(c.b, 31) };
}

// What white has to be tinted in to come out as that colour
Rgb ToTint(const Rgb& c)
{
    const auto up = [](uint8_t value, int most)
    {
        const int step = value * most / 255 + (value * most % 255 > 127 ? 1 : 0);
        return static_cast<uint8_t>(std::min((step * 256 + most - 1) / most, 255));
    };
    return { up(c.r, 31), up(c.g, 63), up(c.b, 31) };
}

Palette PaletteOf(const ThemeChoice& choice)
{
    const Rgb& tile = choice.tile;
    const Rgb& button = choice.button;
    const bool dark = IsDark(tile);
    const Rgb& text = dark ? kChalk : kInk;
    const auto on = [&](float t) { return Between(tile, text, t); };

    Palette p;
    p.colours[Palette::Page] = dark ? Shifted(tile, 0.44f, 1.0f) : Shifted(tile, 0.865f, 0.42f);
    if (Apart(text, p.colours[Palette::Page]) < kReads)
    {
        // Neither light nor dark: away from the text
        p.colours[Palette::Page] = Shifted(tile, 1.15f, 0.42f);
    }
    p.colours[Palette::Page] = OnScreen(p.colours[Palette::Page]);
    float dim = 0.6f;
    while (dim < 0.95f && Apart(on(dim), tile) < kReadsDim)
    {
        dim += 0.05f;
    }
    p.colours[Palette::Tile] = tile;
    p.colours[Palette::Text] = text;
    p.colours[Palette::Dim] = on(dim);
    p.colours[Palette::Soft] = on(0.74f);
    p.colours[Palette::Told] = on(0.86f);
    p.colours[Palette::Accent] = button;
    p.colours[Palette::OnAccent] = Luminance(button) > 0.36f ? kInk : kSnow;
    p.colours[Palette::Picked] = on(dark ? 0.16f : 0.13f);
    p.colours[Palette::On] = Between(tile, button, 0.36f);
    p.colours[Palette::Track] = on(0.11f);
    p.colours[Palette::Groove] = on(0.26f);
    p.colours[Palette::BadgeOff] = on(0.09f);
    p.colours[Palette::Popup] = tile;
    p.colours[Palette::Warm] = dark ? Rgb{ 0xFF, 0xB4, 0x54 } : Rgb{ 0xB9, 0x5A, 0x06 };
    p.colours[Palette::Cool] = dark ? Rgb{ 0x78, 0xBE, 0xFF } : Rgb{ 0x1F, 0x6F, 0xB8 };
    p.colours[Palette::Green] = dark ? Rgb{ 0x4A, 0xDE, 0x80 } : Rgb{ 0x23, 0x7D, 0x48 };
    p.colours[Palette::Red] = dark ? Rgb{ 0xFF, 0x5C, 0x5C } : Rgb{ 0xC8, 0x2A, 0x2A };
    p.colours[Palette::Fade] = ToTint(p.colours[Palette::Page]);

    // One step of blue apart where two came out the same
    for (size_t i = 1; i < p.colours.size(); ++i)
    {
        Rgb& c = p.colours[i];
        const auto before = p.colours.begin() + static_cast<std::ptrdiff_t>(i);
        // Always the same way, or two would come back to each other
        const int step = c.b >= 128 ? -1 : 1;
        while (std::find(p.colours.begin(), before, c) != before)
        {
            c.b = static_cast<uint8_t>(c.b + step);
        }
    }
    return p;
}

std::string ToJson(const ThemeChoice& choice)
{
    return std::format(R"({{"tile":{},"button":{}}})", Number(choice.tile), Number(choice.button));
}

ThemeChoice ThemeFromJson(const JsonView& json, const ThemeChoice& usual)
{
    return { .tile = ColourFrom(json["tile"], usual.tile), .button = ColourFrom(json["button"], usual.button) };
}

}  // namespace Home
