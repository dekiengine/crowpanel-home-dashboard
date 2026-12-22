#include "art/ColourPaint.h"

#include "art/Photo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace Home
{

namespace
{
constexpr float kHues = 360.0f;
constexpr float kFull = 100.0f;

// 0 to 255 of red, green and blue, by how far each is from the hue
std::array<int, 3> Pure(float hue)
{
    std::array<int, 3> out{};
    for (size_t i = 0; i < out.size(); ++i)
    {
        const float apart = std::fabs(std::remainder(hue - static_cast<float>(i) * 120.0f, kHues));
        out[i] = static_cast<int>(std::lround(std::clamp(2.0f - apart / 60.0f, 0.0f, 1.0f) * 255.0f));
    }
    return out;
}
}

Swatch ColourAt(float across, float down)
{
    return { .hue = static_cast<int>(std::lround(std::clamp(across, 0.0f, 1.0f) * kHues)),
             .saturation = static_cast<int>(std::lround((1.0f - std::clamp(down, 0.0f, 1.0f)) * kFull)) };
}

ColourPlace PlaceOf(const Swatch& colour)
{
    return { .across = std::clamp(static_cast<float>(colour.hue) / kHues, 0.0f, 1.0f),
             .down = 1.0f - std::clamp(static_cast<float>(colour.saturation) / kFull, 0.0f, 1.0f) };
}

void PaintColours(uint8_t* out, int width, int height, float round, float inset)
{
    constexpr size_t kEach = 3;
    // Five and six bits show steps in so slow a change: they are mixed
    static constexpr int kMix[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    // 0 to 1 between the insets
    const auto part = [inset](int at, int size)
    {
        const float span = std::max(static_cast<float>(size) - 2.0f * inset, 1.0f);
        return std::clamp((static_cast<float>(at) + 0.5f - inset) / span, 0.0f, 1.0f);
    };
    std::vector<std::array<int, 3>> pure(static_cast<size_t>(width));
    for (int x = 0; x < width; ++x)
    {
        pure[static_cast<size_t>(x)] = Pure(part(x, width) * kHues);
    }
    for (int y = 0; y < height; ++y)
    {
        const int white = static_cast<int>(std::lround(part(y, height) * 256.0f));
        for (int x = 0; x < width; ++x, out += kEach)
        {
            const std::array<int, 3>& full = pure[static_cast<size_t>(x)];
            const int mix = kMix[y & 3][x & 3];
            const auto channel = [&](size_t i, int bits)
            {
                const int value = full[i] + (255 - full[i]) * white / 256;
                return std::min(value + (mix >> (bits - 4)), 255) >> (8 - bits);
            };
            const auto pixel = static_cast<uint16_t>(channel(0, 5) << 11 | channel(1, 6) << 5 | channel(2, 5));
            std::memcpy(out, &pixel, sizeof(pixel));
            out[2] = static_cast<uint8_t>(Rounded(x, y, width, height, round) * 255.0f + 0.5f);
        }
    }
}

}
