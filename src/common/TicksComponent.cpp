#include "common/TicksComponent.h"

#include "common/Style.h"

#include "deki-rendering/Fingerprint.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Home;

namespace
{
// Of colour (RGB565), and of how much it covers
constexpr int kBytes = 3;
// Side by side, one is this far from the next, in pixels
constexpr float kApart = 9.0f;
// A dial goes from the lower left over the top to the lower right
constexpr float kFrom = 3.92699f;
constexpr float kRound = 4.71239f;

uint32_t Number(const Deki::Color& c)
{
    return static_cast<uint32_t>(c.r) << 16 | static_cast<uint32_t>(c.g) << 8 | c.b;
}
}  // namespace

TicksComponent::~TicksComponent()
{
    if (m_Pixels)
    {
        QuadBlit::ForgetScaled(m_Pixels.Data(), m_Pixels.Count());
    }
}

int TicksComponent::Count() const
{
    const float wide = width * PixelsPerMeter();
    // About as far from each other on a small dial as on a large one
    return std::max(2, static_cast<int>(dial ? wide * 0.33f : wide / kApart));
}

int TicksComponent::Lit() const
{
    return static_cast<int>(std::lround(std::clamp(share, 0.0f, 1.0f) * static_cast<float>(Count())));
}

bool TicksComponent::GetContentExtents(float& outWidth, float& outHeight) const
{
    outWidth = width;
    outHeight = height;
    return width > 0.0f && height > 0.0f;
}

bool TicksComponent::GetDrawKey(uint64_t& outKey) const
{
    DekiRendering::Fingerprint f;
    f.Add(width);
    f.Add(height);
    f.Add(static_cast<uint32_t>(Lit()));
    f.Add(static_cast<uint32_t>(dial) | static_cast<uint32_t>(cool) << 1 | static_cast<uint32_t>(away) << 2);
    f.Add(dial ? 0u : seed);
    f.Add(Number(cool ? kCool : kAccent));
    f.Add(Number(kGroove));
    f.Add(Number(kText));
    outKey = f.Value();
    return true;
}

bool TicksComponent::GetContentVersion(uint32_t& outVersion) const
{
    outVersion = m_Revision;
    return true;
}

// A line with round ends, soft at its edge.
void TicksComponent::Draw(const Stroke& stroke, const Deki::Color& colour)
{
    const uint16_t pixel =
        static_cast<uint16_t>((colour.r >> 3) << 11 | (colour.g >> 2) << 5 | static_cast<int>(colour.b >> 3));
    const float reach = stroke.thick * 0.5f + 1.0f;
    const float along = stroke.x1 - stroke.x0;
    const float down = stroke.y1 - stroke.y0;
    const float length = std::max(0.001f, along * along + down * down);
    const int left = std::max(0, static_cast<int>(std::min(stroke.x0, stroke.x1) - reach));
    const int right = std::min(m_Wide - 1, static_cast<int>(std::max(stroke.x0, stroke.x1) + reach));
    const int top = std::max(0, static_cast<int>(std::min(stroke.y0, stroke.y1) - reach));
    const int foot = std::min(m_Tall - 1, static_cast<int>(std::max(stroke.y0, stroke.y1) + reach));
    for (int y = top; y <= foot; ++y)
    {
        uint8_t* out = m_Pixels.Data() + static_cast<size_t>(y * m_Wide + left) * kBytes;
        for (int x = left; x <= right; ++x, out += kBytes)
        {
            const float px = static_cast<float>(x) + 0.5f - stroke.x0;
            const float py = static_cast<float>(y) + 0.5f - stroke.y0;
            const float t = std::clamp((px * along + py * down) / length, 0.0f, 1.0f);
            const float dx = px - t * along;
            const float dy = py - t * down;
            const float covers = std::clamp(reach - 0.5f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            const auto alpha = static_cast<uint8_t>(covers * 255.0f + 0.5f);
            if (alpha > 0 && alpha >= out[2])
            {
                out[0] = static_cast<uint8_t>(pixel & 0xFF);
                out[1] = static_cast<uint8_t>(pixel >> 8);
                out[2] = alpha;
            }
        }
    }
}

void TicksComponent::Paint()
{
    std::memset(m_Pixels.Data(), 0, m_Pixels.Count());
    const int count = Count();
    const int lit = Lit();
    const Deki::Color own = cool ? kCool : kAccent;
    const Deki::Color on = away ? Asleep(own) : own;
    const auto wide = static_cast<float>(m_Wide);
    const auto tall = static_cast<float>(m_Tall);
    if (dial)
    {
        const float middle = wide * 0.5f;
        const auto line = [&](float turn, float from, float to, float thick)
        {
            const float angle = kFrom - turn * kRound;
            const float x = std::cos(angle);
            const float y = -std::sin(angle);
            return Stroke{ middle + x * from, middle + y * from, middle + x * to, middle + y * to, thick };
        };
        // Clear of the edge for the longer one
        const float out = middle - 5.0f;
        const float in = out - wide * 0.1f;
        const float thick = std::max(2.6f, wide * 0.0135f);
        for (int i = 0; i <= count; ++i)
        {
            Draw(line(static_cast<float>(i) / static_cast<float>(count), in, out, thick), i < lit ? on : kGroove);
        }
        Draw(line(static_cast<float>(lit) / static_cast<float>(count), in - 4.0f, out + 3.0f, thick + 2.0f),
             away ? on : kText);
        return;
    }
    uint32_t dice = seed | 1u;
    for (int i = 0; i < count; ++i)
    {
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        // Quiet at both ends, and in waves between
        const float at = (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
        const float swell = std::sqrt(std::sin(at * 3.14159f)) * (0.72f + 0.28f * std::sin(at * 19.0f));
        const float loud = std::max(0.12f, swell * (0.45f + 0.55f * static_cast<float>(dice % 97) / 96.0f));
        const float x = std::floor((static_cast<float>(i) + 0.5f) * kApart) + 0.5f;
        const float half = (tall * 0.5f - 2.0f) * loud;
        Draw({ x, tall * 0.5f - half, x, tall * 0.5f + half, 4.0f }, i < lit ? on : kGroove);
    }
}

bool TicksComponent::RenderContent([[maybe_unused]] const Deki::Object* owner, QuadBlit::Source& outSource,
                                   float& outPivotX, float& outPivotY, uint8_t& outTintR, uint8_t& outTintG,
                                   uint8_t& outTintB, uint8_t& outTintA)
{
    uint64_t key = 0;
    GetDrawKey(key);
    if (!m_Pixels || key != m_Painted)
    {
        const float ppm = PixelsPerMeter();
        const int wide = static_cast<int>(std::lround(width * ppm));
        const int tall = static_cast<int>(std::lround(height * ppm));
        if (wide <= 0 || tall <= 0)
        {
            return false;
        }
        if (m_Pixels)
        {
            // The board's blender keeps a copy by the address alone
            QuadBlit::ForgetScaled(m_Pixels.Data(), m_Pixels.Count());
        }
        if (!m_Pixels || wide != m_Wide || tall != m_Tall)
        {
            m_Pixels = {};
            if (!m_Pixels.Allocate(static_cast<size_t>(wide) * static_cast<size_t>(tall) * kBytes,
                                   Deki::Memory::External))
            {
                return false;
            }
            m_Wide = wide;
            m_Tall = tall;
        }
        Paint();
        m_Painted = key;
        m_Revision = QuadBlit::NextRevision();
    }
    outSource = QuadBlit::MakeSource(m_Pixels.Data(), m_Wide, m_Tall, QuadBlit::PixelLayout::RGB565A8(), false);
    outSource.pixelsPerMeter = PixelsPerMeter();
    outSource.revision = m_Revision;
    outPivotX = outPivotY = 0.5f;
    outTintR = outTintG = outTintB = outTintA = 255;
    return true;
}
