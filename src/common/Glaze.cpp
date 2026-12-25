#include "common/Glaze.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace Home
{

namespace
{
// Where the edges are worked on: beyond this the ceramic is only glaze
constexpr int kEdgeRows = 13;
constexpr int kEdgeColumns = 5;
// The light and the glaze change slowly: they are worked out once for so many
// pixels, and run straight in between
constexpr int kStep = 8;

class Dice
{
public:
    explicit Dice(uint32_t seed)
        : m_State(seed * 2654435761u + 1013904223u)
    {
    }
    // 0 to 1, never 0
    float Next()
    {
        m_State ^= m_State << 13;
        m_State ^= m_State >> 17;
        m_State ^= m_State << 5;
        return (static_cast<float>(m_State >> 8) + 1.0f) / 16777217.0f;
    }

private:
    uint32_t m_State;
};

// How far outside of the ceramic a place is, in pixels; less than 0 inside
float Outside(const GlazeSize& size, float round, float x, float y)
{
    const float w = static_cast<float>(size.width) * 0.5f;
    const float h = static_cast<float>(size.height) * 0.5f;
    const float dx = std::fabs(x - w) - (w - round);
    const float dy = std::fabs(y - h) - (h - round);
    const float ox = std::max(dx, 0.0f);
    const float oy = std::max(dy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - round;
}

// 0 to 1 over about `soft` to either side of 0, as a blurred edge runs
float Blurred(float distance, float soft)
{
    const float t = std::clamp(distance / (2.4f * soft) + 0.5f, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct Light
{
    // White laid over it, and how much is taken from it
    float white = 0.0f;
    float dark = 0.0f;
};

struct Finish
{
    // How strong the white of the light is, and the dark of the foot
    float shine = 1.0f;
    float window = 1.0f;
    float foot = 0.18f;
    float right = 0.11f;
    float shadow = 0.35f;
};

Light EdgeAt(const GlazeSize& size, float round, const Finish& finish, float x, float y)
{
    const auto shifted = [&](float dx, float dy) { return Outside(size, round, x - dx, y - dy); };
    // Bright where the edge turns to the light, and softly under it
    const float line = 0.95f * std::clamp(shifted(0.0f, 1.5f) + 0.5f, 0.0f, 1.0f);
    const float side = 0.55f * std::clamp(shifted(1.5f, 0.0f) / 1.5f + 0.5f, 0.0f, 1.0f);
    const float soft = 0.85f * Blurred(shifted(0.0f, 9.0f) - 8.0f, 6.0f);
    const float dark = finish.foot * Blurred(shifted(0.0f, -7.0f) - 6.0f, 5.0f);
    const float right = finish.right * Blurred(shifted(-2.0f, 0.0f) - 1.0f, 1.5f);
    return { .white = 1.0f - (1.0f - line * finish.shine) * (1.0f - side * finish.shine) * (1.0f - soft * finish.shine),
             .dark = 1.0f - (1.0f - dark) * (1.0f - right) };
}

float ShadowAt(const GlazeSize& size, float round, const Finish& finish, float x, float y)
{
    const float near = 0.25f * Blurred(-Outside(size, round, x, y - 1.0f), 1.0f);
    const float far = finish.shadow * Blurred(-(Outside(size, round, x, y - 12.0f) + 9.0f), 9.0f);
    return 1.0f - (1.0f - near) * (1.0f - far);
}

// The soft light: a window to the top left, a little of it at the foot
float WindowAt(const GlazeSize& size, float x, float y)
{
    const float w = static_cast<float>(size.width);
    const float h = static_cast<float>(size.height);
    const auto far = [](float dx, float dy) { return std::sqrt(dx * dx + dy * dy); };
    const float a = far((x - 0.2f * w) / (0.62f * w), y / (0.5f * h));
    const float b = far((x - 0.88f * w) / (0.5f * w), (y - h) / (0.26f * h));
    const float first =
        a < 0.45f ? std::lerp(0.62f, 0.30f, a / 0.45f) : 0.30f * std::max(0.0f, 1.0f - (a - 0.45f) / 0.55f);
    const float second = 0.20f * std::max(0.0f, 1.0f - b);
    return 1.0f - (1.0f - first) * (1.0f - second);
}

// The glaze is a little thicker here and thinner there: about -2 to 2
float GlazeAt(float x, float y, uint32_t seed)
{
    const float s = static_cast<float>(seed % 977u);
    return 0.9f * (std::sin(x * 0.0201f + y * 0.0093f + s) + std::sin(y * 0.0227f - x * 0.0071f + s * 1.7f) +
                   0.6f * std::sin((x + y) * 0.0390f + s * 2.3f));
}

constexpr std::array<uint8_t, 64> kDither{
    0,  32, 8,  40, 2,  34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26, 12, 44, 4,  36, 14, 46,
    6,  38, 60, 28, 52, 20, 62, 30, 54, 22, 3,  35, 11, 43, 1,  33, 9,  41, 51, 19, 59, 27,
    49, 17, 57, 25, 15, 47, 7,  39, 13, 45, 5,  37, 63, 31, 55, 23, 61, 29, 53, 21,
};

// A colour as the screen has it, 0 to 31, 63 and 31, in 1/65536 of a step
struct Fine
{
    int32_t r = 0;
    int32_t g = 0;
    int32_t b = 0;
};

constexpr float kFive = 31.0f / 255.0f;
constexpr float kSix = 63.0f / 255.0f;

// `c` times `keep` and with that much white, both in 1/65536. What is lost of
// a step is spread over its neighbours.
uint16_t Pack(const Fine& c, int32_t keep, int32_t white5, int32_t white6, int dither)
{
    const int32_t k = keep >> 6;
    const int32_t part = dither << 10;
    const int32_t r = std::min<int32_t>(((c.r >> 10) * k + white5 + part) >> 16, 31);
    const int32_t g = std::min<int32_t>(((c.g >> 10) * k + white6 + part) >> 16, 63);
    const int32_t b = std::min<int32_t>(((c.b >> 10) * k + white5 + part) >> 16, 31);
    return static_cast<uint16_t>(r << 11 | g << 5 | b);
}

// The colour from no speckle to a full one, blended as light is
constexpr int kRamp = 32;
std::array<Fine, kRamp> RampOf(const Rgb& colour, const Rgb& dot, float strength)
{
    std::array<Fine, kRamp> ramp{};
    for (int i = 0; i < kRamp; ++i)
    {
        const float t = strength * static_cast<float>(i) / static_cast<float>(kRamp - 1);
        const auto mix = [t](uint8_t a, uint8_t b, float steps)
        {
            const float x = std::pow(static_cast<float>(a) / 255.0f, 2.2f);
            const float y = std::pow(static_cast<float>(b) / 255.0f, 2.2f);
            return static_cast<int32_t>(std::pow(std::lerp(x, y, t), 1.0f / 2.2f) * steps * 65536.0f);
        };
        ramp[static_cast<size_t>(i)] = { mix(colour.r, dot.r, 31.0f), mix(colour.g, dot.g, 63.0f),
                                         mix(colour.b, dot.b, 31.0f) };
    }
    return ramp;
}

// A place of the glaze: its colour times `keep`, and `add` of white
struct Tone
{
    float keep = 1.0f;
    float add = 0.0f;
};

Tone With(const Tone& tone, const Light& light)
{
    // The dark of the foot is warm, not black
    const float dark = 1.0f - light.dark;
    const float white = 1.0f - light.white;
    return { tone.keep * dark * white, (tone.add * dark + 40.0f * light.dark) * white + 255.0f * light.white };
}

class Glazer
{
public:
    Glazer(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles)
        : m_Look(look),
          m_Size(size),
          m_Round(
              std::min({ look.round, static_cast<float>(size.width) * 0.5f, static_cast<float>(size.height) * 0.5f })),
          m_Speckles(speckles)
    {
        const bool dark = IsDark(look.colour);
        // On a dark tile the light is less, and the speckles are light
        const bool night = dark && !look.button;
        const float large = size.width > 300 && size.height > 200 ? 0.8f : 1.0f;
        m_Finish = { .shine = night ? 0.36f : 1.0f,
                     .window = (night ? 0.36f : 1.0f) * (look.button ? 0.62f : large),
                     .foot = night ? 0.40f : 0.18f,
                     .right = night ? 0.25f : 0.11f,
                     .shadow = night ? 0.60f : 0.35f };
        const Rgb dot = look.button ? Shifted(look.colour, 0.45f, 1.0f)
                        : dark      ? Shifted(look.colour, 2.6f, 0.35f)
                                    : Shifted(look.colour, 0.42f, 0.55f);
        m_Ramp = RampOf(look.colour, dot, look.button ? 0.34f : dark ? 0.17f : 0.42f);
        m_Vary = night ? 0.036f : 0.0135f;
        m_AtX = static_cast<int>(look.seed * 157u % kSpeckleSide);
        m_AtY = static_cast<int>(look.seed * 311u % kSpeckleSide);
    }

    void Paint(uint8_t* out, int16_t* spans)
    {
        for (int y = -GlazeSize::kAbove; y < m_Size.height + GlazeSize::kBelow; ++y, spans += 2)
        {
            out = Row(y, out, spans);
        }
    }

private:
    Tone ToneAt(float x, float y) const
    {
        const float white = WindowAt(m_Size, x, y) * m_Finish.window;
        return { (1.0f + m_Vary * GlazeAt(x, y, m_Look.seed)) * (1.0f - white), 255.0f * white };
    }

    // The tones every kStep pixels along a row of places kStep apart, kept
    // until the rows go past it
    void Prepare(int band)
    {
        if (band == m_Band)
        {
            return;
        }
        const auto fill = [this](std::array<Tone, kMostSteps>& tones, int at)
        {
            for (int i = 0; i <= Steps(); ++i)
            {
                tones[static_cast<size_t>(i)] =
                    ToneAt(static_cast<float>(i * Stride()), static_cast<float>(at * kStep));
            }
        };
        if (band == m_Band + 1)
        {
            m_Over = m_Under;
        }
        else
        {
            fill(m_Over, band);
        }
        fill(m_Under, band + 1);
        m_Band = band;
    }

    // Wide enough apart that a row of any width has room
    int Stride() const { return std::max(kStep, (m_Size.width + kMostSteps - 3) / (kMostSteps - 2)); }
    int Steps() const { return (m_Size.width + Stride() - 1) / Stride(); }

    uint16_t PixelAt(int x, int y, const Tone& tone) const
    {
        const uint8_t speckle = m_Speckles[static_cast<size_t>((y + m_AtY) & (kSpeckleSide - 1)) * kSpeckleSide +
                                           static_cast<size_t>((x + m_AtX) & (kSpeckleSide - 1))];
        const Fine& c = m_Ramp[speckle >> 3];
        return Pack(c, static_cast<int32_t>(tone.keep * 65536.0f), static_cast<int32_t>(tone.add * kFive * 65536.0f),
                    static_cast<int32_t>(tone.add * kSix * 65536.0f),
                    kDither[static_cast<size_t>((y & 7) * 8 + (x & 7))]);
    }

    Tone ToneOf(int x, int y)
    {
        Prepare(y / kStep);
        const float down = static_cast<float>(y % kStep) / kStep;
        const int stride = Stride();
        const auto i = static_cast<size_t>(x / stride);
        const float across = static_cast<float>(x % stride) / static_cast<float>(stride);
        const auto at = [&](float Tone::* what)
        {
            return std::lerp(std::lerp(m_Over[i].*what, m_Over[i + 1].*what, across),
                             std::lerp(m_Under[i].*what, m_Under[i + 1].*what, across), down);
        };
        return { at(&Tone::keep), at(&Tone::add) };
    }

    // The row as it is with no edges: straight runs from one place to the next
    void Glazed(int y, uint16_t* out)
    {
        Prepare(y / kStep);
        const float down = static_cast<float>(y % kStep) / kStep;
        const int stride = Stride();
        const int width = m_Size.width;
        const uint8_t* speckles = m_Speckles + static_cast<size_t>((y + m_AtY) & (kSpeckleSide - 1)) * kSpeckleSide;
        const uint8_t* dither = &kDither[static_cast<size_t>(y & 7) * 8];
        // Under the edge the whole row is as light as its middle
        const Light edge = EdgeOfRow(y);
        const auto tone = [&](size_t i)
        {
            return With(
                { std::lerp(m_Over[i].keep, m_Under[i].keep, down), std::lerp(m_Over[i].add, m_Under[i].add, down) },
                edge);
        };
        Tone from = tone(0);
        for (int x = 0, i = 0; x < width; ++i)
        {
            const Tone to = tone(static_cast<size_t>(i) + 1);
            auto keep = static_cast<int32_t>(from.keep * 65536.0f);
            auto white5 = static_cast<int32_t>(from.add * kFive * 65536.0f);
            auto white6 = static_cast<int32_t>(from.add * kSix * 65536.0f);
            const auto keepStep = static_cast<int32_t>((to.keep - from.keep) * 65536.0f) / stride;
            const auto step5 = static_cast<int32_t>((to.add - from.add) * kFive * 65536.0f) / stride;
            const auto step6 = static_cast<int32_t>((to.add - from.add) * kSix * 65536.0f) / stride;
            for (const int end = std::min(width, x + stride); x < end; ++x)
            {
                out[x] =
                    Pack(m_Ramp[speckles[(x + m_AtX) & (kSpeckleSide - 1)] >> 3], keep, white5, white6, dither[x & 7]);
                keep += keepStep;
                white5 += step5;
                white6 += step6;
            }
            from = to;
        }
    }

    Light EdgeOfRow(int y) const
    {
        const bool edge = y < kEdgeRows || y >= m_Size.height - kEdgeRows;
        return edge ? EdgeAt(m_Size, m_Round, m_Finish, static_cast<float>(m_Size.width) * 0.5f,
                             static_cast<float>(y) + 0.5f)
                    : Light{};
    }

    uint8_t* Row(int y, uint8_t* out, int16_t* span)
    {
        const int width = m_Size.width;
        const int side = GlazeSize::kSide;
        const bool on = y >= 0 && y < m_Size.height;
        // What is so near to a side, or to a corner, is worked out alone
        const int round = static_cast<int>(std::ceil(m_Round)) + 1;
        const int near =
            std::min(width / 2, y < std::max(round, kEdgeRows) || y >= m_Size.height - std::max(round, kEdgeRows)
                                    ? std::max(round, kEdgeColumns)
                                    : kEdgeColumns);
        int first = width;
        int last = -1;
        if (on)
        {
            m_Line.resize(static_cast<size_t>(width));
            Glazed(y, m_Line.data());
        }
        const float shadow =
            ShadowAt(m_Size, m_Round, m_Finish, static_cast<float>(width) * 0.5f, static_cast<float>(y) + 0.5f);
        const auto put = [&out](uint16_t colour, float covers)
        {
            std::memcpy(out, &colour, 2);
            out[2] = static_cast<uint8_t>(std::clamp(covers, 0.0f, 1.0f) * 255.0f + 0.5f);
            out += 3;
        };
        for (int x = -side; x < width + side; ++x)
        {
            const bool middle = x >= near && x < width - near;
            if (middle && on)
            {
                put(m_Line[static_cast<size_t>(x)], 1.0f);
                first = std::min(first, x);
                last = x;
                continue;
            }
            if (middle)
            {
                put(kShadow, shadow);
                continue;
            }
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            const float covers = std::clamp(0.5f - Outside(m_Size, m_Round, px, py), 0.0f, 1.0f);
            if (covers <= 0.0f || !on || x < 0 || x >= width)
            {
                put(kShadow, ShadowAt(m_Size, m_Round, m_Finish, px, py));
                continue;
            }
            const uint16_t colour = PixelAt(x, y, With(ToneOf(x, y), EdgeAt(m_Size, m_Round, m_Finish, px, py)));
            if (covers >= 1.0f)
            {
                put(colour, 1.0f);
                first = std::min(first, x);
                last = x;
                continue;
            }
            // Its shadow shows through where it does not cover
            put(colour, covers + (1.0f - covers) * ShadowAt(m_Size, m_Round, m_Finish, px, py));
        }
        span[0] = static_cast<int16_t>(last >= first ? first + side : 0);
        span[1] = static_cast<int16_t>(last >= first ? last + 1 + side : 0);
        return out;
    }

    // Tones along a row: one every kStep pixels up to a tile as wide as the screen
    static constexpr int kMostSteps = 132;
    // #2A1C10
    static constexpr uint16_t kShadow = 0x2A >> 3 << 11 | 0x1C >> 2 << 5 | 0x10 >> 3;

    const GlazeLook& m_Look;
    const GlazeSize& m_Size;
    float m_Round = 0.0f;
    const uint8_t* m_Speckles = nullptr;
    Finish m_Finish{};
    std::array<Fine, kRamp> m_Ramp{};
    float m_Vary = 0.0f;
    int m_AtX = 0;
    int m_AtY = 0;
    int m_Band = -2;
    std::array<Tone, kMostSteps> m_Over{};
    std::array<Tone, kMostSteps> m_Under{};
    std::vector<uint16_t> m_Line;
};
}  // namespace

namespace
{
// How far outside of what is carved a place is, in pixels
float OutsideOf(const GlazeLook& look, const GlazeSize& size, float round, float x, float y)
{
    if (look.ring <= 0.0f)
    {
        return Outside(size, round, x, y);
    }
    constexpr float kPi = 3.14159265f;
    const float dx = x - static_cast<float>(size.width) * 0.5f;
    const float dy = static_cast<float>(size.height) * 0.5f - y;
    const float half = look.ring * 0.5f;
    const float middle = static_cast<float>(size.width) * 0.5f - half;
    // From the middle of the part there is
    const float sweep = (look.to - look.from) * 0.5f;
    const float apart = std::fabs(std::remainder(std::atan2(dy, dx) - (look.from + look.to) * 0.5f, 2.0f * kPi));
    const float far = std::sqrt(dx * dx + dy * dy);
    if (apart <= sweep)
    {
        return std::fabs(far - middle) - half;
    }
    // Past its end, which is round
    const float past = apart - sweep;
    return std::sqrt(std::max(0.0f, far * far + middle * middle - 2.0f * far * middle * std::cos(past))) - half;
}

// The light is from the top left: the wall there is in its own shadow, and the
// edge across from it shines.
void PaintCarved(const GlazeLook& look, const GlazeSize& size, uint8_t* out, int16_t* spans)
{
    const float least = std::min(static_cast<float>(size.width), static_cast<float>(size.height));
    const float round = std::min(look.round, least * 0.5f);
    const float across = look.ring > 0.0f ? look.ring : least;
    // As deep as there is room for
    const float deep = std::clamp(across * 0.16f, 1.5f, 5.0f);
    const bool dark = IsDark(look.colour);
    const float shine = dark ? 0.24f : 0.9f;
    const std::array<Fine, kRamp> plain = RampOf(look.colour, look.colour, 0.0f);
    for (int y = -GlazeSize::kAbove; y < size.height + GlazeSize::kBelow; ++y, spans += 2)
    {
        for (int x = -GlazeSize::kSide; x < size.width + GlazeSize::kSide; ++x, out += GlazeSize::kBytes)
        {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            const auto away = [&](float dx, float dy) { return OutsideOf(look, size, round, px - dx, py - dy); };
            const float covers = std::clamp(0.5f - away(0.0f, 0.0f), 0.0f, 1.0f);
            uint16_t colour = 0xFFFF;
            float alpha = covers;
            if (covers > 0.0f)
            {
                const float wall = 0.50f * Blurred(away(0.4f * deep, deep), deep * 0.6f);
                const float line = 0.30f * std::clamp(away(0.4f, 1.0f) + 0.5f, 0.0f, 1.0f);
                const float keep = (1.0f - wall) * (1.0f - line);
                colour = Pack(plain[0], static_cast<int32_t>(keep * 65536.0f), 0, 0,
                              kDither[static_cast<size_t>((y & 7) * 8 + (x & 7))]);
            }
            if (covers < 1.0f)
            {
                const float lip = shine * std::clamp(0.5f - away(0.6f, 1.6f), 0.0f, 1.0f) * (1.0f - covers);
                if (lip > covers)
                {
                    colour = 0xFFFF;
                }
                alpha = std::max(covers, lip);
            }
            std::memcpy(out, &colour, 2);
            out[2] = static_cast<uint8_t>(alpha * 255.0f + 0.5f);
        }
        spans[0] = spans[1] = 0;
    }
}
}  // namespace

void PaintSpeckles(uint8_t* out)
{
    constexpr int kDots = 1110;
    constexpr int kFine = 4;
    std::memset(out, 0, static_cast<size_t>(kSpeckleSide) * kSpeckleSide);
    Dice dice(3);
    for (int i = 0; i < kDots; ++i)
    {
        const float cx = dice.Next() * kSpeckleSide;
        const float cy = dice.Next() * kSpeckleSide;
        // Most are small, a few are not
        const float wide = 0.5f * (1.05f - 0.42f * (std::log(dice.Next()) + std::log(dice.Next())));
        const float tall = wide * (0.7f + 0.5f * dice.Next());
        const float strength = 90.0f + 165.0f * dice.Next();
        for (int y = static_cast<int>(std::floor(cy - tall)); y <= static_cast<int>(cy + tall); ++y)
        {
            for (int x = static_cast<int>(std::floor(cx - wide)); x <= static_cast<int>(cx + wide); ++x)
            {
                int in = 0;
                for (int s = 0; s < kFine * kFine; ++s)
                {
                    const float dx =
                        (static_cast<float>(x) + (static_cast<float>(s % kFine) + 0.5f) / kFine - cx) / wide;
                    const float dy =
                        (static_cast<float>(y) + (static_cast<float>(s / kFine) + 0.5f) / kFine - cy) / tall;
                    in += dx * dx + dy * dy <= 1.0f ? 1 : 0;
                }
                uint8_t& at = out[static_cast<size_t>(y & (kSpeckleSide - 1)) * kSpeckleSide +
                                  static_cast<size_t>(x & (kSpeckleSide - 1))];
                at = std::max(at, static_cast<uint8_t>(strength * static_cast<float>(in) / (kFine * kFine)));
            }
        }
    }
}

void PaintGlaze(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out, int16_t* spans)
{
    if (look.carved)
    {
        PaintCarved(look, size, out, spans);
        return;
    }
    Glazer(look, size, speckles).Paint(out, spans);
}

}  // namespace Home
