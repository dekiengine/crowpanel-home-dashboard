#include "common/Glaze.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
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

// How far in from an end the corners go: as far as the light does
int GlazeReach(float round)
{
    return std::max(static_cast<int>(std::ceil(round)) + 2, kEdgeRows + 1);
}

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
float OutsideTile(const GlazeSize& size, float round, float x, float y)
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

    bool operator==(const Finish&) const = default;
};

Light EdgeAt(const GlazeSize& size, float round, const Finish& finish, float x, float y)
{
    const auto shifted = [&](float dx, float dy) { return OutsideTile(size, round, x - dx, y - dy); };
    // Bright where the edge turns to the light, and softly under it
    // How far it turns to the top and to the left: on a round edge the light
    // ends where it turns away, or it would run on along the foot
    const float own = shifted(0.0f, 0.0f);
    const float top = shifted(0.0f, 1.5f);
    const float left = shifted(1.5f, 0.0f);
    const auto turned = [own](float moved) { return std::clamp((moved - own) * 1.1f, 0.0f, 1.0f); };
    const float line = 0.95f * std::clamp(top + 0.5f, 0.0f, 1.0f) * turned(top);
    const float side = 0.55f * std::clamp(left / 1.5f + 0.5f, 0.0f, 1.0f) * turned(left) *
                       std::clamp(1.0f + (top - own) * 0.8f, 0.0f, 1.0f);
    const float soft = 0.85f * Blurred(shifted(0.0f, 9.0f) - 8.0f, 6.0f);
    const float dark = finish.foot * Blurred(shifted(0.0f, -7.0f) - 6.0f, 5.0f);
    const float right = finish.right * Blurred(shifted(-2.0f, 0.0f) - 1.0f, 1.5f);
    return { .white = 1.0f - (1.0f - line * finish.shine) * (1.0f - side * finish.shine) * (1.0f - soft * finish.shine),
             .dark = 1.0f - (1.0f - dark) * (1.0f - right) };
}

float ShadowAt(const GlazeSize& size, float round, const Finish& finish, float x, float y)
{
    const float near = 0.25f * Blurred(-OutsideTile(size, round, x, y - 1.0f), 1.0f);
    const float far = finish.shadow * Blurred(-(OutsideTile(size, round, x, y - 12.0f) + 9.0f), 9.0f);
    return 1.0f - (1.0f - near) * (1.0f - far);
}

// A place of the glaze: its colour times `keep`, and so much white added, both in
// 1/65536
struct Tone
{
    int32_t keep = 65536;
    int32_t white = 0;
};

Tone ToneFrom(float keep, float white)
{
    return { static_cast<int32_t>(keep * 65536.0f), static_cast<int32_t>(white * 65536.0f) };
}

// Light as what it makes of a tone
Tone ToneOfLight(const Light& light)
{
    // The dark of the foot is warm, not black
    const float dark = 1.0f - light.dark;
    const float white = 1.0f - light.white;
    return ToneFrom(dark * white, 40.0f / 255.0f * light.dark * white + light.white);
}

Tone Lit(const Tone& tone, const Tone& light)
{
    const int32_t keep = light.keep >> 4;
    return { (tone.keep >> 4) * keep >> 8, ((tone.white >> 4) * keep >> 8) + light.white };
}

// The edge all round, worked out once and kept: what it looks like depends on
// the corners and not on how large the ceramic is, so it is that of a tile
// just large enough to have all of it. One task paints, the one that draws.
class Rim
{
public:
    struct Place
    {
        Tone light{};
        // How much of it is ceramic, and how much is ceramic or its shadow: 0
        // to 255
        uint8_t covers = 0;
        uint8_t all = 0;
    };

    static std::shared_ptr<const Rim> Of(float round, const Finish& finish, int below)
    {
        static std::array<std::shared_ptr<const Rim>, 10> s_Kept;
        static size_t s_Next = 0;
        for (const auto& kept : s_Kept)
        {
            if (kept && kept->m_Round == round && kept->m_Finish == finish && kept->m_Size.below == below)
            {
                return kept;
            }
        }
        auto made = std::make_shared<const Rim>(round, finish, below);
        s_Kept[s_Next++ % s_Kept.size()] = made;
        return made;
    }

    Rim(float round, const Finish& finish, int below)
        : m_Reach(ReachOf(round)),
          m_Size{ .width = std::max(2 * m_Reach + 2, kLeastAcross),
                  .height = std::max(2 * m_Reach + 2, kLeastAcross),
                  .below = below },
          m_Round(round),
          m_Finish(finish)
    {
        m_Places.reserve(static_cast<size_t>(m_Size.Wide()) * static_cast<size_t>(m_Size.Rows()));
        for (int y = -GlazeSize::kAbove; y < m_Size.height + below; ++y)
        {
            for (int x = -GlazeSize::kSide; x < m_Size.width + GlazeSize::kSide; ++x)
            {
                const bool alone = NearSide(x) || NearEnd(y);
                m_Places.push_back(alone ? PlaceAt(m_Size, round, finish, x, y)
                                         : Place{ .light = {}, .covers = 255, .all = 255 });
            }
        }
    }

    static Place PlaceAt(const GlazeSize& size, float round, const Finish& finish, int x, int y)
    {
        const float px = static_cast<float>(x) + 0.5f;
        const float py = static_cast<float>(y) + 0.5f;
        const bool on = y >= 0 && y < size.height && x >= 0 && x < size.width;
        const float covers = on ? std::clamp(0.5f - OutsideTile(size, round, px, py), 0.0f, 1.0f) : 0.0f;
        Place place{};
        if (covers > 0.0f)
        {
            place.light = ToneOfLight(EdgeAt(size, round, finish, px, py));
        }
        float shadow = 0.0f;
        if (covers < 1.0f)
        {
            shadow = ShadowAt(size, round, finish, px, py);
            // Gone where the picture ends
            if (size.below < GlazeSize::kBelow && py > static_cast<float>(size.height))
            {
                const float down = (py - static_cast<float>(size.height)) / static_cast<float>(size.below);
                shadow *= 1.0f - down * down;
            }
        }
        const auto whole = [](float part) { return static_cast<uint8_t>(part * 255.0f + 0.5f); };
        place.covers = covers > 0.0f ? std::max<uint8_t>(whole(covers), 1) : 0;
        // Its shadow shows through where it does not cover
        place.all = whole(covers + (1.0f - covers) * shadow);
        return place;
    }

    // Whether one that large has all of it
    static bool Fits(const GlazeSize& size, float round)
    {
        const int least = std::max(2 * ReachOf(round) + 2, kLeastAcross);
        return size.width >= least && size.height >= least;
    }

    const Place& At(const GlazeSize& size, int x, int y) const
    {
        const auto from = [this](int at, int length, int own)
        {
            return at < m_Reach ? at : at >= length - m_Reach ? at - length + own : m_Reach;
        };
        const int column = from(x, size.width, m_Size.width) + GlazeSize::kSide;
        const int row = from(y, size.height, m_Size.height) + GlazeSize::kAbove;
        return m_Places[static_cast<size_t>(row) * static_cast<size_t>(m_Size.Wide()) + static_cast<size_t>(column)];
    }

private:
    // In less than this the light of one edge would reach the other
    static constexpr int kLeastAcross = 34;
    // As far in as the light under the edge, the foot and the corners go
    static int ReachOf(float round) { return GlazeReach(round); }
    bool NearSide(int x) const { return x < m_Reach || x >= m_Size.width - m_Reach; }
    bool NearEnd(int y) const { return y < m_Reach || y >= m_Size.height - m_Reach; }

    int m_Reach = 0;
    GlazeSize m_Size;
    float m_Round = 0.0f;
    Finish m_Finish;
    std::vector<Place> m_Places;
};

// The soft light: a window to the top left, a little of it at the foot
float WindowAt(const GlazeSize& size, float x, float y)
{
    const float w = static_cast<float>(size.width);
    const float h = static_cast<float>(size.height);
    // No further than 1: there is no light beyond
    const auto far = [](float dx, float dy)
    {
        const float square = dx * dx + dy * dy;
        return square < 1.0f ? std::sqrt(square) : 1.0f;
    };
    const float a = far((x - 0.2f * w) / (0.62f * w), y / (0.5f * h));
    const float b = far((x - 0.88f * w) / (0.5f * w), (y - h) / (0.26f * h));
    const float first =
        a < 0.45f ? std::lerp(0.62f, 0.30f, a / 0.45f) : 0.30f * std::max(0.0f, 1.0f - (a - 0.45f) / 0.55f);
    const float second = 0.20f * std::max(0.0f, 1.0f - b);
    return 1.0f - (1.0f - first) * (1.0f - second);
}

// The same on what is cut
float ShineAt(const GlazeShine& shine, float x, float y)
{
    const float dx = x / (static_cast<float>(shine.width) * 0.75f) - 1.0f / 3.0f;
    const float dy = y / static_cast<float>(shine.height);
    const float square = dx * dx + dy * dy;
    if (square >= 1.0f)
    {
        return 0.0f;
    }
    const float a = std::sqrt(square);
    return a < 0.45f ? std::lerp(0.62f, 0.30f, a / 0.45f) : 0.30f * (1.0f - (a - 0.45f) / 0.55f);
}

// About a sine, which is near enough for the glaze and much quicker
float Wave(float angle)
{
    const float turns = angle * (1.0f / 6.2831853f);
    const float t = turns - std::floor(turns);
    return t < 0.5f ? 16.0f * t * (0.5f - t) : -16.0f * (t - 0.5f) * (1.0f - t);
}

// The glaze is a little thicker here and thinner there: about -2 to 2
float GlazeAt(float x, float y, uint32_t seed)
{
    const float s = static_cast<float>(seed % 977u);
    return 0.9f * (Wave(x * 0.0201f + y * 0.0093f + s) + Wave(y * 0.0227f - x * 0.0071f + s * 1.7f) +
                   0.6f * Wave((x + y) * 0.0390f + s * 2.3f));
}

// The same for the plate: whole waves both ways, so that it has no seam
float CloudAt(int x, int y)
{
    const float u = static_cast<float>(x & (kPlateWide - 1)) * (6.2831853f / kPlateWide);
    const float v = static_cast<float>(y & (kPlateTall - 1)) * (6.2831853f / kPlateTall);
    return 0.9f * (Wave(3.0f * u + v + 0.4f) + Wave(2.0f * v - u + 1.9f) + 0.6f * Wave(6.0f * u + 3.0f * v + 4.0f));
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

// Four pixels of one tone at once: for each row of the dither, each part of a
// step in 1/64 and both halves of the eight, which two of them go one up, as a
// 1 in each half of a word
constexpr auto kDithered = []
{
    std::array<std::array<std::array<std::array<uint32_t, 2>, 2>, 64>, 8> all{};
    for (size_t row = 0; row < 8; ++row)
    {
        for (size_t part = 0; part < 64; ++part)
        {
            for (size_t x = 0; x < 8; ++x)
            {
                const uint32_t up = part + kDither[row * 8 + x] >= 64 ? 1 : 0;
                all[row][part][x / 4][x / 2 % 2] |= up << (x % 2 * 16);
            }
        }
    }
    return all;
}();

// `c` in that tone. What is lost of
// a step is spread over its neighbours.
uint16_t Pack(const Fine& c, const Tone& tone, int dither)
{
    const int32_t k = tone.keep >> 6;
    const int32_t part = dither << 10;
    const int32_t r = std::min<int32_t>(((c.r >> 10) * k + tone.white * 31 + part) >> 16, 31);
    const int32_t g = std::min<int32_t>(((c.g >> 10) * k + tone.white * 63 + part) >> 16, 63);
    const int32_t b = std::min<int32_t>(((c.b >> 10) * k + tone.white * 31 + part) >> 16, 31);
    return static_cast<uint16_t>(r << 11 | g << 5 | b);
}

// The colour from no speckle to a full one, blended as light is
constexpr int kRamp = 32;
std::array<Fine, kRamp> RampOf(const Rgb& colour, const Rgb& dot, float strength)
{
    // There are a few colours at a time, and each takes hundreds of powers
    struct Kept
    {
        Rgb colour{};
        Rgb dot{};
        float strength = -1.0f;
        std::array<Fine, kRamp> ramp{};
    };
    static std::array<Kept, 8> s_Kept;
    static size_t s_Next = 0;
    for (const Kept& kept : s_Kept)
    {
        if (kept.strength == strength && kept.colour == colour && kept.dot == dot)
        {
            return kept.ramp;
        }
    }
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
    s_Kept[s_Next++ % s_Kept.size()] = { colour, dot, strength, ramp };
    return ramp;
}

class Glazer
{
public:
    Glazer(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles)
        : m_Look(look),
          m_Size(size),
          m_Round(
              std::min({ look.round, static_cast<float>(size.width) * 0.5f, static_cast<float>(size.height) * 0.5f })),
          m_Speckles(speckles),
          m_Shine(look.cut ? ShineOf(size) : GlazeShine{})
    {
        const bool dark = IsDark(look.colour);
        // On a dark tile the light is less, and the speckles are light
        const bool night = dark && !look.button;
        const GlazeSize lit = look.cut ? GlazeSize{ .width = m_Shine.width, .height = m_Shine.height * 2 } : size;
        const float large = lit.width > 300 && lit.height > 200 ? 0.8f : 1.0f;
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
        // Wide enough apart that a row of any width has room
        while ((kMostSteps - 2) << m_StrideBits < size.width)
        {
            ++m_StrideBits;
        }
        // Read four at a time
        m_AtX = static_cast<int>(look.seed * 157u % kSpeckleSide) & ~3;
        m_AtY = static_cast<int>(look.seed * 311u % kSpeckleSide);
        if (look.cut)
        {
            m_AtX = look.spot.x;
            m_AtY = look.spot.y;
        }
        m_Ground = { look.ground.r >> 3, look.ground.g >> 2, look.ground.b >> 3 };
        if (Rim::Fits(size, m_Round))
        {
            m_Rim = Rim::Of(m_Round, m_Finish, size.below);
        }
    }

    void Paint(uint8_t* out, int16_t* spans)
    {
        PaintPart({ .x = -GlazeSize::kSide, .y = -GlazeSize::kAbove, .width = m_Size.Wide(), .height = m_Size.Rows() },
                  out, spans);
    }

    // What it paints from now on is stretched along the tile.
    void TakeStrips() { m_Strip = true; }

    void PaintPart(const GlazePart& part, uint8_t* out, int16_t* spans)
    {
        m_FromX = part.x;
        m_ToX = part.x + part.width;
        for (int y = part.y; y < part.y + part.height; ++y)
        {
            if (m_Size.solid)
            {
                out = Row<true>(y, out, nullptr);
                continue;
            }
            out = Row<false>(y, out, spans);
            spans = spans ? spans + 2 : nullptr;
        }
    }

    // As it is far from any edge
    void PaintInside(uint16_t* out)
    {
        m_FromX = 0;
        m_ToX = m_Size.width;
        m_Line.resize(static_cast<size_t>(m_Size.width / 2 + Stride()));
        for (int y = 0; y < m_Size.height; ++y, out += m_Size.width)
        {
            Tones(y);
            Glazed(y, m_Line.data(), false);
            std::memcpy(out, m_Line.data(), static_cast<size_t>(m_Size.width) * 2);
        }
    }

    // Its light and its foot alone, to lay over it
    void PaintLight(const GlazePart& part, uint8_t* out) const
    {
        for (int y = part.y; y < part.y + part.height; ++y)
        {
            for (int x = part.x; x < part.x + part.width; ++x, out += 3)
            {
                const Tone light = EdgeOf(x, y).light;
                const int32_t all = std::max<int32_t>(65536 - light.keep, 1);
                const auto of = [&](int most)
                { return std::min(static_cast<int>((int64_t{ light.white } * most + all / 2) / all), most); };
                const auto colour = static_cast<uint16_t>(of(31) << 11 | of(63) << 5 | of(31));
                std::memcpy(out, &colour, 2);
                out[2] = static_cast<uint8_t>(std::min<int32_t>((all * 255 + 32768) / 65536, 255));
            }
        }
    }

    // White laid over a screen of few colours would show rings: it is a little
    // more here and less there, as a dither is
    void PaintShine(const GlazeShine& shine, uint8_t* out)
    {
        m_Shine = shine;
        const int light = (m_Look.colour.r + m_Look.colour.g + m_Look.colour.b) / 3;
        const float most = std::min(6.4f / static_cast<float>(255 - std::min(light, 254)), 0.25f);
        for (int y = 0; y < m_Shine.height; ++y)
        {
            for (int x = 0; x < m_Shine.width; ++x)
            {
                float white = ShineAt(m_Shine, static_cast<float>(x), static_cast<float>(y)) * m_Finish.window;
                const int by = kDither[static_cast<size_t>((7 - (x & 7)) * 8 + (y & 7))];
                white += (static_cast<float>(by) - 31.5f) / 64.0f * std::min(most, 2.0f * white);
                const float covers = static_cast<float>(EdgeOf(x, y).covers);
                out[0] = out[1] = 0xFF;
                out[2] = static_cast<uint8_t>(std::clamp(white, 0.0f, 1.0f) * covers + 0.5f);
                out += 3;
            }
        }
    }

    void NoShine() { m_Shine = {}; }

private:
    // A colour laid over the ground. The ground alone stays just what it is, or
    // the page around the tile would be of another colour.
    uint16_t OnGround(uint16_t colour, uint8_t covers, int x, int y) const
    {
        const int part = kDither[static_cast<size_t>((y & 7) * 8 + (x & 7))] << 2;
        const int whole = covers + (covers >> 7);
        const auto mix = [&](int ground, int over) { return (ground * 256 + (over - ground) * whole + part) >> 8; };
        return static_cast<uint16_t>(mix(m_Ground[0], colour >> 11) << 11 | mix(m_Ground[1], colour >> 5 & 63) << 5 |
                                     mix(m_Ground[2], colour & 31));
    }

    // A soft shadow on a screen of few colours would have rings, and a hard
    // end: however little of it there is, it takes a whole step of the screen's.
    // So it is a whole number of those steps, more here and fewer there. A
    // strip that is stretched has the same number all along.
    uint8_t Dithered(uint8_t shadow, int x, int y) const
    {
        constexpr int kStep = 10;
        const int by = m_Strip ? 32 : kDither[static_cast<size_t>((7 - (x & 7)) * 8 + (y & 7))];
        return static_cast<uint8_t>((shadow + by * kStep / 64) / kStep * kStep);
    }

    // Where it covers a part of a pixel, the rest of what is there is shadow:
    // all of it in the ceramic's colour would make steps of a round edge
    static uint16_t OverShadow(uint16_t colour, const Rim::Place& edge)
    {
        if (edge.covers == 255 || edge.all <= edge.covers)
        {
            return colour;
        }
        const auto mix = [&edge](int over, int under)
        { return (over * edge.covers + under * (edge.all - edge.covers) + edge.all / 2) / edge.all; };
        return static_cast<uint16_t>(mix(colour >> 11, kShadow >> 11) << 11 |
                                     mix(colour >> 5 & 63, kShadow >> 5 & 63) << 5 | mix(colour & 31, kShadow & 31));
    }

    Rim::Place EdgeOf(int x, int y) const
    {
        return m_Rim ? m_Rim->At(m_Size, x, y) : Rim::PlaceAt(m_Size, m_Round, m_Finish, x, y);
    }

    Tone ToneAt(float x, float y) const
    {
        if (m_Look.cut)
        {
            const float shine = m_Shine.width > 0 ? ShineAt(m_Shine, x, y) * m_Finish.window : 0.0f;
            const float cloud = CloudAt(static_cast<int>(x) + m_AtX, static_cast<int>(y) + m_AtY);
            return ToneFrom((1.0f + m_Vary * cloud) * (1.0f - shine), shine);
        }
        const float white = WindowAt(m_Size, x, y) * m_Finish.window;
        return ToneFrom((1.0f + m_Vary * GlazeAt(x, y, m_Look.seed)) * (1.0f - white), white);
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
            for (int i = FirstStep(); i <= Steps(); ++i)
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

    int Stride() const { return 1 << m_StrideBits; }
    // Of the part that is painted, the first and the last
    int FirstStep() const { return std::clamp(m_FromX, 0, m_Size.width - 1) >> m_StrideBits; }
    int Steps() const { return (std::clamp(m_ToX, 1, m_Size.width) + Stride() - 1) >> m_StrideBits; }

    // The tones along row `y`, without the edge's light
    void Tones(int y)
    {
        Prepare(y / kStep);
        const int down = y % kStep;
        const auto mix = [down](int32_t over, int32_t under) { return over + (under - over) * down / kStep; };
        for (size_t i = static_cast<size_t>(FirstStep()); i <= static_cast<size_t>(Steps()); ++i)
        {
            const Tone& over = m_Over[i];
            const Tone& under = m_Under[i];
            m_Row[i] = { mix(over.keep, under.keep), mix(over.white, under.white) };
        }
    }

    // One pixel of the row whose tones there are now
    uint16_t PixelAt(int x, int y, const Tone& light) const
    {
        const uint8_t speckle = m_Speckles[static_cast<size_t>((y + m_AtY) & (kSpeckleSide - 1)) * kSpeckleSide +
                                           static_cast<size_t>((x + m_AtX) & (kSpeckleSide - 1))];
        const Tone& from = m_Row[static_cast<size_t>(x >> m_StrideBits)];
        const Tone& to = m_Row[static_cast<size_t>(x >> m_StrideBits) + 1];
        const int across = x & (Stride() - 1);
        const auto mix = [&](int32_t a, int32_t b) { return a + ((b - a) * across >> m_StrideBits); };
        const Tone tone{ mix(from.keep, to.keep), mix(from.white, to.white) };
        return Pack(m_Ramp[speckle >> 3], Lit(tone, light), kDither[static_cast<size_t>((y & 7) * 8 + (x & 7))]);
    }

    // The row as it is with no edges, four pixels of one tone at a time. A few
    // more than its width are written.
    void Glazed(int y, uint32_t* out, bool edges)
    {
        const int stride = Stride();
        const int parts = m_StrideBits - 2;
        const int first = FirstStep();
        const int last = Steps();
        out += first * stride / 2;
        const uint8_t* speckles = m_Speckles + static_cast<size_t>((y + m_AtY) & (kSpeckleSide - 1)) * kSpeckleSide;
        const auto& dithered = kDithered[static_cast<size_t>(y & 7)];
        const uint8_t* dither = &kDither[static_cast<size_t>(y & 7) * 8];
        // Under the edge the whole row is as light as its middle
        const bool edge = edges && (y < kEdgeRows || y >= m_Size.height - kEdgeRows);
        const Tone light = edge ? EdgeOf(m_Size.width / 2, y).light : Tone{};
        const int32_t red = m_Ramp[0].r >> 10;
        const int32_t green = m_Ramp[0].g >> 10;
        const int32_t blue = m_Ramp[0].b >> 10;
        const Tone& start = m_Row[static_cast<size_t>(first)];
        Tone from = edge ? Lit(start, light) : start;
        for (int x = first * stride, i = first + 1; i <= last; ++i)
        {
            const Tone& next = m_Row[static_cast<size_t>(i)];
            const Tone to = edge ? Lit(next, light) : next;
            const Tone step{ (to.keep - from.keep) >> parts, (to.white - from.white) >> parts };
            // Each four have the tone of their middle
            Tone tone{ from.keep + step.keep / 2, from.white + step.white / 2 };
            for (const int end = x + stride; x < end; x += 4, out += 2)
            {
                const int32_t k = tone.keep >> 6;
                const int32_t five = tone.white * 31;
                const int32_t r = std::min<int32_t>(red * k + five, 31 << 16);
                const int32_t g = std::min<int32_t>(green * k + tone.white * 63, 63 << 16);
                const int32_t b = std::min<int32_t>(blue * k + five, 31 << 16);
                const size_t half = static_cast<size_t>(x >> 2 & 1);
                const auto& upR = dithered[static_cast<size_t>(r >> 10 & 63)][half];
                const auto& upG = dithered[static_cast<size_t>(g >> 10 & 63)][half];
                const auto& upB = dithered[static_cast<size_t>(b >> 10 & 63)][half];
                const uint32_t base = static_cast<uint32_t>(r >> 16 << 11 | g >> 16 << 5 | b >> 16) * 0x10001u;
                out[0] = base + (upR[0] << 11) + (upG[0] << 5) + upB[0];
                out[1] = base + (upR[1] << 11) + (upG[1] << 5) + upB[1];
                const uint8_t* dots = std::assume_aligned<4>(speckles + ((x + m_AtX) & (kSpeckleSide - 1)));
                uint32_t any = 0;
                std::memcpy(&any, dots, sizeof(any));
                // Less than 8 is none
                for (uint32_t at = 0; (any & 0xF8F8F8F8u) != 0; ++at, any >>= 8)
                {
                    if (const uint32_t dot = (any & 0xFF) >> 3; dot != 0)
                    {
                        const uint16_t colour = Pack(m_Ramp[dot], tone, dither[(static_cast<uint32_t>(x) + at) & 7]);
                        const uint32_t up = at % 2 * 16;
                        out[at / 2] = (out[at / 2] & ~(0xFFFFu << up)) | static_cast<uint32_t>(colour) << up;
                    }
                }
                tone = { tone.keep + step.keep, tone.white + step.white };
            }
            from = to;
        }
    }

    template <bool Solid>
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
            m_Line.resize(static_cast<size_t>(width / 2 + Stride()));
            Tones(y);
            Glazed(y, m_Line.data(), true);
        }
        const uint8_t shadow = on ? 0 : EdgeOf(width / 2, y).all;
        int x = m_FromX;
        const auto put = [&](uint16_t colour, uint8_t covers)
        {
            if constexpr (Solid)
            {
                if (covers < 255)
                {
                    colour = OnGround(colour, covers, x, y);
                }
                std::memcpy(out, &colour, 2);
                out += 2;
            }
            else
            {
                std::memcpy(out, &colour, 2);
                out[2] = covers;
                out += 3;
            }
        };
        for (; x < m_ToX; ++x)
        {
            const bool middle = x >= near && x < width - near;
            if (middle && on)
            {
                const int end = std::min(width - near, m_ToX);
                const auto* line = reinterpret_cast<const uint8_t*>(m_Line.data()) + static_cast<size_t>(x) * 2;
                if constexpr (Solid)
                {
                    std::memcpy(out, line, static_cast<size_t>(end - x) * 2);
                    out += static_cast<size_t>(end - x) * 2;
                }
                else
                {
                    first = std::min(first, x);
                    last = std::max(last, end - 1);
                    for (int i = x; i < end; ++i, out += 3, line += 2)
                    {
                        out[0] = line[0];
                        out[1] = line[1];
                        out[2] = 255;
                    }
                }
                x = end - 1;
                continue;
            }
            if (middle)
            {
                put(kShadow, Solid ? shadow : Dithered(shadow, x, y));
                continue;
            }
            const Rim::Place edge = EdgeOf(x, y);
            if (edge.covers == 0)
            {
                put(kShadow, Solid ? edge.all : Dithered(edge.all, x, y));
                continue;
            }
            put(OverShadow(PixelAt(x, y, edge.light), edge), edge.all);
            if (edge.covers == 255)
            {
                first = std::min(first, x);
                last = x;
            }
        }
        if (span)
        {
            span[0] = static_cast<int16_t>(last >= first ? first + side : 0);
            span[1] = static_cast<int16_t>(last >= first ? last + 1 + side : 0);
        }
        return out;
    }

    // Tones along a row: one every kStep pixels up to a tile as wide as the screen
    static constexpr int kMostSteps = 132;
    bool m_Strip = false;
    // #2A1C10
    static constexpr uint16_t kShadow = 0x2A >> 3 << 11 | 0x1C >> 2 << 5 | 0x10 >> 3;

    const GlazeLook& m_Look;
    const GlazeSize& m_Size;
    float m_Round = 0.0f;
    // None for one too small to have all of it
    std::shared_ptr<const Rim> m_Rim;
    const uint8_t* m_Speckles = nullptr;
    GlazeShine m_Shine{};
    Finish m_Finish{};
    std::array<Fine, kRamp> m_Ramp{};
    float m_Vary = 0.0f;
    // In the screen's own steps
    std::array<int, 3> m_Ground{};
    // What is painted of each row
    int m_FromX = 0;
    int m_ToX = 0;
    int m_AtX = 0;
    int m_AtY = 0;
    int m_Band = -2;
    // The tones are so many pixels apart along a row, as a power of two
    int m_StrideBits = 3;
    std::array<Tone, kMostSteps> m_Over{};
    std::array<Tone, kMostSteps> m_Under{};
    std::array<Tone, kMostSteps> m_Row{};
    // Two pixels in each, the first in its lower half
    std::vector<uint32_t> m_Line;
};
}  // namespace

namespace
{
// How far outside of what is carved a place is, in pixels
class Carving
{
public:
    Carving(const GlazeLook& look, const GlazeSize& size, float round)
        : m_Size(size),
          m_Round(round),
          m_Ring(look.ring > 0.0f)
    {
        m_Half = look.ring * 0.5f;
        m_Middle = static_cast<float>(size.width) * 0.5f - m_Half;
        const float to = (look.from + look.to) * 0.5f;
        const float sweep = (look.to - look.from) * 0.5f;
        m_ToX = std::cos(to);
        m_ToY = std::sin(to);
        // All round, or past half of it, is less than any
        m_Sweep = sweep >= kPi ? -2.0f : std::cos(sweep);
        m_Ends = { std::cos(look.from) * m_Middle, std::sin(look.from) * m_Middle, std::cos(look.to) * m_Middle,
                   std::sin(look.to) * m_Middle };
    }

    float Outside(float x, float y) const
    {
        if (!m_Ring)
        {
            return OutsideTile(m_Size, m_Round, x, y);
        }
        const float dx = x - static_cast<float>(m_Size.width) * 0.5f;
        const float dy = static_cast<float>(m_Size.height) * 0.5f - y;
        const float far = std::sqrt(dx * dx + dy * dy);
        // Within the part there is, or past its ends, which are round
        if (dx * m_ToX + dy * m_ToY >= far * m_Sweep)
        {
            return std::fabs(far - m_Middle) - m_Half;
        }
        const auto end = [dx, dy](float ex, float ey) { return (dx - ex) * (dx - ex) + (dy - ey) * (dy - ey); };
        return std::sqrt(std::min(end(m_Ends[0], m_Ends[1]), end(m_Ends[2], m_Ends[3]))) - m_Half;
    }

private:
    static constexpr float kPi = 3.14159265f;

    const GlazeSize& m_Size;
    float m_Round = 0.0f;
    bool m_Ring = false;
    float m_Half = 0.0f;
    float m_Middle = 0.0f;
    float m_ToX = 0.0f;
    float m_ToY = 0.0f;
    float m_Sweep = 0.0f;
    std::array<float, 4> m_Ends{};
};

// The light is from the top left: the wall there is in its own shadow, and the
// edge across from it shines.
void PaintCarved(const GlazeLook& look, const GlazeSize& size, uint8_t* out, int16_t* spans)
{
    // A brow is the top of something that goes on under it
    GlazeSize whole = size;
    whole.height += look.brow ? 100 : 0;
    const float least = std::min(static_cast<float>(whole.width), static_cast<float>(whole.height));
    const float round = std::min(look.round, least * 0.5f);
    const float across = look.ring > 0.0f ? look.ring : least;
    // As deep as there is room for
    const float deep = look.brow ? 4.0f : std::clamp(across * 0.16f, 1.5f, 5.0f);
    const float slant = look.brow ? 0.0f : 0.4f;
    // Soft, and the edge of a colour only a hint
    const float wallDark = look.brow ? 0.16f : 0.32f;
    const float lineDark = look.brow ? 0.06f : 0.16f;
    const bool dark = IsDark(look.colour);
    const float shine = dark ? 0.24f : 0.9f;
    const std::array<Fine, kRamp> plain = RampOf(look.colour, look.colour, 0.0f);
    const Carving carving(look, whole, round);
    for (int y = -GlazeSize::kAbove; y < size.height + size.below; ++y, spans += 2)
    {
        for (int x = -GlazeSize::kSide; x < size.width + GlazeSize::kSide; ++x, out += size.PixelBytes())
        {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            const auto away = [&](float dx, float dy) { return carving.Outside(px - dx, py - dy); };
            // Neither its wall nor its lip goes so far
            const float distance = away(0.0f, 0.0f);
            if (distance > 2.4f || distance < -(2.0f * deep + 2.5f))
            {
                const bool in = distance < 0.0f;
                const uint16_t flat = in && look.shade ? uint16_t{ 0 }
                                      : in ? Pack(plain[0], Tone{}, kDither[static_cast<size_t>((y & 7) * 8 + (x & 7))])
                                         : uint16_t{ 0xFFFF };
                std::memcpy(out, &flat, 2);
                out[2] = in && !look.shade ? 255 : 0;
                continue;
            }
            const float covers = std::clamp(0.5f - distance, 0.0f, 1.0f);
            uint16_t colour = 0xFFFF;
            float alpha = covers;
            if (covers > 0.0f)
            {
                const float wall = wallDark * Blurred(away(slant * deep, deep), deep * 0.6f);
                const float line = lineDark * std::clamp(away(slant, 1.0f) + 0.5f, 0.0f, 1.0f);
                const float keep = (1.0f - wall) * (1.0f - line);
                colour = look.shade ? uint16_t{ 0 }
                                    : Pack(plain[0], ToneFrom(keep, 0.0f),
                                           kDither[static_cast<size_t>((y & 7) * 8 + (x & 7))]);
                alpha = look.shade ? covers * (1.0f - keep) : covers;
            }
            if (look.brow)
            {
                alpha *= std::clamp(1.0f - py / static_cast<float>(size.height), 0.0f, 1.0f);
            }
            else if (covers < 1.0f)
            {
                const float lip = shine * std::clamp(0.5f - away(0.6f, 1.6f), 0.0f, 1.0f) * (1.0f - covers);
                if (look.shade)
                {
                    // Black and white in one pixel: as much of each as there is
                    const float both = 1.0f - (1.0f - alpha) * (1.0f - lip);
                    const float white = both > 0.0f ? lip / both : 0.0f;
                    colour = static_cast<uint16_t>(std::lround(white * 31.0f) << 11 | std::lround(white * 63.0f) << 5 |
                                                   std::lround(white * 31.0f));
                    alpha = both;
                }
                else
                {
                    colour = lip > covers ? uint16_t{ 0xFFFF } : colour;
                    alpha = std::max(alpha, lip);
                }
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

void PressIn(uint8_t* pixels, int width, int height, float round, const Rgb& groove)
{
    // Where the light at its lower edge lies
    constexpr int kLip = 2;
    const GlazeSize size{ .width = width - 2 * kLip, .height = height - 2 * kLip, .below = kLip };
    if (size.width < 1 || size.height < 1)
    {
        return;
    }
    const GlazeLook look{ .colour = groove, .round = round - kLip, .carved = true, .shade = true };
    std::vector<uint8_t> walls(size.Bytes());
    std::vector<int16_t> spans(static_cast<size_t>(size.Rows()) * 2);
    PaintCarved(look, size, walls.data(), spans.data());
    for (int y = 0; y < height; ++y)
    {
        const uint8_t* over = walls.data() + (static_cast<size_t>(y - kLip + GlazeSize::kAbove) * size.Wide() +
                                              GlazeSize::kSide - kLip) *
                                                 3;
        for (int x = 0; x < width; ++x, over += 3, pixels += 3)
        {
            const float outside =
                OutsideTile(size, look.round, static_cast<float>(x - kLip) + 0.5f, static_cast<float>(y - kLip) + 0.5f);
            const float under = std::min(static_cast<float>(pixels[2]) / 255.0f, std::clamp(0.5f - outside, 0.0f, 1.0f));
            const float shade = static_cast<float>(over[2]) / 255.0f;
            const float both = shade + under * (1.0f - shade);
            pixels[2] = static_cast<uint8_t>(both * 255.0f + 0.5f);
            if (shade <= 0.0f || both <= 0.0f)
            {
                continue;
            }
            uint16_t from = 0;
            uint16_t to = 0;
            std::memcpy(&from, pixels, 2);
            std::memcpy(&to, over, 2);
            const float part = shade / both;
            const auto mix = [&](int shift, int mask)
            {
                const auto a = static_cast<float>(from >> shift & mask);
                const auto b = static_cast<float>(to >> shift & mask);
                return static_cast<int>(std::lround(a + (b - a) * part)) << shift;
            };
            const auto mixed = static_cast<uint16_t>(mix(11, 31) | mix(5, 63) | mix(0, 31));
            std::memcpy(pixels, &mixed, 2);
        }
    }
}

void PaintGlazePart(const GlazeLook& look, const GlazeSize& size, const GlazePart& part, const uint8_t* speckles,
                    uint8_t* out)
{
    Glazer glazer(look, size, speckles);
    glazer.NoShine();
    glazer.PaintPart(part, out, nullptr);
}

void PaintPlate(const Rgb& colour, const uint8_t* speckles, uint16_t* out)
{
    const GlazeSize size{ .width = kPlateWide, .height = kPlateTall, .solid = true };
    const GlazeLook look{ .colour = colour, .cut = true };
    Glazer glazer(look, size, speckles);
    glazer.NoShine();
    glazer.PaintInside(out);
}

GlazeShine ShineOf(const GlazeSize& size)
{
    const int most = size.width > 700 && size.height <= 90 ? 640 : size.width > 330 ? 384 : 200;
    return { std::min(size.width & ~7, most), size.height > 180 ? 144 : size.height > 90 ? 80 : 40 };
}

void PaintShine(const GlazeLook& look, const GlazeShine& shine, uint8_t* out)
{
    // Of any tile that has that one
    const GlazeSize size{ .width = shine.width, .height = shine.height == 144 ? 288 : shine.height * 2 };
    Glazer(look, size, nullptr).PaintShine(shine, out);
}

namespace
{
// The frame is that of a tile larger than any
constexpr int kFrameLong = 1024;
constexpr int kFrameTall = 600;
constexpr int kFrameFrom = 64;
constexpr GlazeSize FrameSize(const GlazeSize& of)
{
    return { .width = kFrameLong + 2 * kFrameFrom,
             .height = kFrameTall + 2 * kFrameFrom,
             .below = of.below,
             .solid = of.solid };
}

// The top, the bottom, the left and the right of it
using Sides = std::array<GlazeCut, 4>;

size_t After(const GlazeCut& cut)
{
    // At even places
    return (cut.at + cut.Bytes() + 3) & ~static_cast<size_t>(3);
}

Sides Placed(const std::array<GlazePart, 4>& parts, GlazeCut::From from, bool through, size_t at)
{
    Sides sides;
    for (size_t i = 0; i < sides.size(); ++i)
    {
        sides[i] = { .area = {}, .from = from, .at = at, .painted = parts[i], .through = through };
        at = After(sides[i]);
    }
    return sides;
}

Sides LightsOf(const GlazeSize& of)
{
    const auto [w, h, below, solid] = FrameSize(of);
    return Placed({ GlazePart{ kFrameFrom, 0, 1, kEdgeRows }, GlazePart{ kFrameFrom, h - kEdgeRows, 1, kEdgeRows },
                    GlazePart{ 0, kFrameFrom, kEdgeColumns, 1 },
                    GlazePart{ w - kEdgeColumns, kFrameFrom, kEdgeColumns, 1 } },
                  GlazeCut::From::Frame, true, 0);
}

Sides ShadowsOf(const GlazeSize& of)
{
    const auto [w, h, below, solid] = FrameSize(of);
    const int side = GlazeSize::kSide;
    const int above = GlazeSize::kAbove;
    // On the page it has a dither, and so all of its length
    const int wide = solid ? kFrameLong : 1;
    const int tall = solid ? kFrameTall : 1;
    return Placed({ GlazePart{ kFrameFrom, -above, wide, above }, GlazePart{ kFrameFrom, h, wide, below },
                    GlazePart{ -side, kFrameFrom, side, tall }, GlazePart{ w, kFrameFrom, side, tall } },
                  GlazeCut::From::Frame, !solid, After(LightsOf(of).back()));
}

Sides CornersOf(const GlazeSize& size, float round)
{
    const int w = size.width;
    const int h = size.height;
    const int reach = GlazeReach(round);
    const int side = GlazeSize::kSide;
    const int above = GlazeSize::kAbove;
    Sides corners = Placed({ GlazePart{ -side, -above, side + reach, above + reach },
                             GlazePart{ w - reach, -above, reach + side, above + reach },
                             GlazePart{ -side, h - reach, side + reach, reach + size.below },
                             GlazePart{ w - reach, h - reach, reach + side, reach + size.below } },
                           GlazeCut::From::Corners, !size.solid, 0);
    for (GlazeCut& corner : corners)
    {
        corner.area = corner.painted;
    }
    return corners;
}

// `area` of a tile from the plate, which goes on at its other end
void CutPlate(std::vector<GlazeCut>& cuts, const GlazePart& area, const GlazeSpot& spot)
{
    for (int y = area.y; y < area.y + area.height;)
    {
        const int fromY = (y + spot.y) & (kPlateTall - 1);
        const int tall = std::min(area.y + area.height - y, kPlateTall - fromY);
        for (int x = area.x; x < area.x + area.width;)
        {
            const int fromX = (x + spot.x) & (kPlateWide - 1);
            const int wide = std::min(area.x + area.width - x, kPlateWide - fromX);
            cuts.push_back({ .area = { x, y, wide, tall }, .painted = {}, .fromX = fromX, .fromY = fromY });
            x += wide;
        }
        y += tall;
    }
}
}  // namespace

size_t GlazeCut::Bytes() const
{
    return static_cast<size_t>(painted.width) * static_cast<size_t>(painted.height) * (through ? 3 : 2);
}

int LeastCut(float round)
{
    return 2 * GlazeReach(round) + 8;
}

std::vector<GlazeCut> CutsOf(const GlazeSize& size, float round, const GlazeSpot& spot, bool washed)
{
    std::vector<GlazeCut> cuts;
    const int w = size.width;
    const int h = size.height;
    const int reach = GlazeReach(round);
    const int across = w - 2 * reach;
    const int inside = h - 2 * reach;
    if (size.solid)
    {
        // The corners are laid over it
        CutPlate(cuts, { 0, 0, w, h }, spot);
    }
    else
    {
        CutPlate(cuts, { reach, 0, across, reach }, spot);
        CutPlate(cuts, { 0, reach, w, inside }, spot);
        CutPlate(cuts, { reach, h - reach, across, reach }, spot);
    }
    if (washed)
    {
        const size_t plates = cuts.size();
        for (size_t i = 0; i < plates; ++i)
        {
            cuts.push_back({ .area = cuts[i].area, .from = GlazeCut::From::Wash, .painted = {} });
        }
    }
    std::ranges::copy(CornersOf(size, round), std::back_inserter(cuts));
    const auto lay = [&](Sides sides, const std::array<GlazePart, 4>& areas)
    {
        for (size_t i = 0; i < sides.size(); ++i)
        {
            sides[i].area = areas[i];
            // So that its dither goes on where that of the corner ends
            sides[i].fromX = sides[i].painted.width > areas[i].width ? reach & 7 : 0;
            sides[i].fromY = sides[i].painted.height > areas[i].height ? reach & 7 : 0;
            cuts.push_back(sides[i]);
        }
    };
    const int side = GlazeSize::kSide;
    const int above = GlazeSize::kAbove;
    lay(ShadowsOf(size), { GlazePart{ reach, -above, across, above }, GlazePart{ reach, h, across, size.below },
                           GlazePart{ -side, reach, side, inside }, GlazePart{ w, reach, side, inside } });
    lay(LightsOf(size),
        { GlazePart{ reach, 0, across, kEdgeRows }, GlazePart{ reach, h - kEdgeRows, across, kEdgeRows },
          GlazePart{ 0, reach, kEdgeColumns, inside }, GlazePart{ w - kEdgeColumns, reach, kEdgeColumns, inside } });
    const GlazeShine shine = ShineOf(size);
    cuts.push_back({ .area = { 0, 0, shine.width, shine.height }, .from = GlazeCut::From::Shine, .painted = {} });
    return cuts;
}

size_t CornersBytes(const GlazeSize& size, float round)
{
    return After(CornersOf(size, round).back());
}

void PaintCorners(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out)
{
    for (const GlazeCut& corner : CornersOf(size, look.round))
    {
        PaintGlazePart(look, size, corner.painted, speckles, out + corner.at);
    }
}

size_t FrameBytes(const GlazeSize& size)
{
    return After(ShadowsOf(size).back());
}

void PaintFrame(const GlazeLook& look, const GlazeSize& size, const uint8_t* speckles, uint8_t* out)
{
    const GlazeSize frame = FrameSize(size);
    Glazer glazer(look, frame, speckles);
    for (const GlazeCut& light : LightsOf(size))
    {
        glazer.PaintLight(light.painted, out + light.at);
    }
    glazer.TakeStrips();
    for (const GlazeCut& shadow : ShadowsOf(size))
    {
        glazer.PaintPart(shadow.painted, out + shadow.at, nullptr);
    }
}

}  // namespace Home
