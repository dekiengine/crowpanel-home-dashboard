#pragma once

// What the panel's parts share: its colours, the easings its animations use,
// and small helpers for what they draw.

#include <deki/Engine.h>

#include "ShapeComponent.h"
#include "SpriteComponent.h"
#include "TextComponent.h"
#include "common/Look.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace Home
{

// They change with the colours somebody picks (Look.h)
inline const Deki::Color& kAccent = g_Look[Palette::Accent];
inline const Deki::Color& kChip = g_Look[Palette::Tile];
inline const Deki::Color& kChipOn = g_Look[Palette::On];
// The picked one of several: a room's tile, a section of the menu
inline const Deki::Color& kPicked = g_Look[Palette::Picked];
inline const Deki::Color& kText = g_Look[Palette::Text];
inline const Deki::Color& kTold = g_Look[Palette::Told];
inline const Deki::Color& kDim = g_Look[Palette::Dim];
inline const Deki::Color& kWarm = g_Look[Palette::Warm];
inline const Deki::Color& kCool = g_Look[Palette::Cool];
inline const Deki::Color& kGreen = g_Look[Palette::Green];
inline const Deki::Color& kRed = g_Look[Palette::Red];
inline const Deki::Color& kTrack = g_Look[Palette::Track];
inline const Deki::Color& kGroove = g_Look[Palette::Groove];
inline const Deki::Color& kBadgeOff = g_Look[Palette::BadgeOff];
// On the accent colour
inline const Deki::Color& kDarkText = g_Look[Palette::OnAccent];
inline const Deki::Color kWhite(255, 255, 255);

// Eases towards `to`, at `rate` a second.
inline float Approach(float from, float to, float rate, float seconds)
{
    return std::lerp(from, to, std::min(1.0f, rate * seconds));
}

// Moves towards `to` by at most `step`: a fade at a steady rate ends when it
// arrives, where an easing would tail off and redraw for a second more.
inline float MoveTowards(float from, float to, float step)
{
    return std::fabs(to - from) <= step ? to : from + (to > from ? step : -step);
}

inline float EaseOut(float t)
{
    const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

inline float EaseInOut(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) / 2.0f;
}

inline Deki::Color Lighter(const Deki::Color& c, int by)
{
    const auto up = [by](uint8_t v) { return static_cast<uint8_t>(std::clamp(v + by, 0, 255)); };
    return Deki::Color(up(c.r), up(c.g), up(c.b), c.a);
}

// As it is under a finger: a light one goes darker, a dark one lighter.
inline Deki::Color Held(const Deki::Color& c)
{
    const bool light = c.r * 2 + c.g * 5 + c.b > 8 * 110;
    return light ? Lighter(c, -18) : Lighter(c, 22);
}

inline Deki::Color WithAlpha(Deki::Color c, float alpha)
{
    c.a = static_cast<uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    return c;
}

// What is filled, of what nobody can set now as the home cannot be reached: no
// colour is left in it. A veil in the page's colour lies over all of that
// (Board veil, Insp veil), so that it is half gone as well.
constexpr float kVeil = 0.5f;
inline Deki::Color Asleep(const Deki::Color& c)
{
    const int grey = (c.r * 2 + c.g * 5 + c.b) / 8;
    const auto less = [grey](uint8_t groove) { return static_cast<uint8_t>((groove * 7 + grey) / 9); };
    return Deki::Color(less(kGroove.r), less(kGroove.g), less(kGroove.b), c.a);
}
inline float PixelsPerMeter()
{
    return Deki::EngineSettings::Global().pixelsPerMeter;
}

// A size in meters on whole pixels of the scene's art, so a shape that grows
// or shrinks never sits between two.
inline float WholePixels(float meters)
{
    return std::round(meters * PixelsPerMeter()) / PixelsPerMeter();
}

inline float OnePixel()
{
    return 1.0f / PixelsPerMeter();
}

// Active, and drawn at alpha 0 until it is shown. What comes and goes stays
// active and is hidden by its alpha: an object switched on or off moves every
// object drawn after it one place in the draw order, and the renderer redraws
// each of them.
inline void Unhide(Deki2D::SpriteComponent* s)
{
    if (s)
    {
        s->tintColor.a = 0;
        s->GetOwner()->SetActive(true);
    }
}

inline void Unhide(Deki2D::ShapeComponent* s)
{
    if (s)
    {
        s->color.a = 0;
        s->GetOwner()->SetActive(true);
    }
}

// Sets a text only when it changes: each new text is baked and redrawn.
inline void SetText(Deki2D::TextComponent* text, std::string_view value)
{
    if (text && text->GetText() != value)
    {
        text->SetText(std::string(value));
    }
}

// As SetText, for a name that may be longer than its box: it scrolls to its end
// and back.
inline void SetTextFit(Deki2D::TextComponent* text, std::string_view value)
{
    if (text)
    {
        text->overflow = Deki2D::TextOverflow::Scroll;
        SetText(text, value);
    }
}

inline void SetShown(Deki::Object* o, bool shown)
{
    if (o && o->IsActive() != shown)
    {
        o->SetActive(shown);
    }
}

// The object a component is on, or nothing.
template <typename T>
Deki::Object* ObjectOf(T* component)
{
    return component ? component->GetOwner() : nullptr;
}

// A place in the scene, in meters, or on the screen, in pixels.
struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};

// The colours of light, warm, neutral and cool, as the panel shows them.
inline constexpr int kTones = 3;
inline const Deki::Color kToneChip[kTones] = { { 255, 180, 84 }, { 240, 236, 226 }, { 150, 200, 255 } };

// A full colour as the panel shows it on a dot or a bar: a little of white in
// it, so that a lamp set to red does not look like an alarm.
inline Deki::Color Soft(const Deki::Color& full)
{
    constexpr int kWhitePart = 26;
    const auto soft = [](int c) { return static_cast<uint8_t>(c + (255 - c) * kWhitePart / 100); };
    return { soft(full.r), soft(full.g), soft(full.b), full.a };
}

// A light's colour: hue 0 to 360, saturation 0 to 100, at its brightest.
inline Deki::Color HueToColour(int hue, int saturation)
{
    const float h = static_cast<float>(((hue % 360) + 360) % 360) / 60.0f;
    const float s = std::clamp(static_cast<float>(saturation) / 100.0f, 0.0f, 1.0f);
    const float x = 1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f);
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    switch (static_cast<int>(h))
    {
    case 0: r = 1.0f; g = x; break;
    case 1: r = x; g = 1.0f; break;
    case 2: g = 1.0f; b = x; break;
    case 3: g = x; b = 1.0f; break;
    case 4: r = x; b = 1.0f; break;
    default: r = 1.0f; b = x; break;
    }
    const auto channel = [s](float c) { return static_cast<uint8_t>(std::lround((1.0f - s + s * c) * 255.0f)); };
    return { channel(r), channel(g), channel(b) };
}

// "21.5°"
inline std::string Degrees(float value)
{
    return std::format("{:.1f}°", value);
}

// A light's state as its tile and the light card show it: "80%" or "Off".
inline std::string LightText(bool on, float brightness)
{
    return on ? std::format("{}%", static_cast<int>(brightness + 0.5f)) : std::string("Off");
}

// Bottom-anchored: a shape that grows up from `base` (local y), `height` tall.
inline void PlaceUp(Deki2D::ShapeComponent* shape, float base, float height)
{
    if (!shape)
    {
        return;
    }
    shape->height = height;
    Deki::Object* o = shape->GetOwner();
    o->SetLocalPosition(o->GetX(), base + height * 0.5f);
}

// A ring that plays once and fades: a touch ripple.
struct Fading
{
    Deki2D::ShapeComponent* shape = nullptr;
    // 0 when it starts, 1 when it has gone
    float t = 1.0f;
};

// Set while the code itself moves a widget, so the widget's callback can
// tell that from a touch.
class ScopedFlag
{
public:
    explicit ScopedFlag(bool& flag) : m_Flag(flag) { m_Flag = true; }
    ~ScopedFlag() { m_Flag = false; }
    ScopedFlag(const ScopedFlag&) = delete;
    ScopedFlag& operator=(const ScopedFlag&) = delete;

private:
    bool& m_Flag;
};

}
