#include "art/Blend.h"

#include <algorithm>
#include <cmath>

namespace Home
{

namespace
{
// What small letters need (WCAG AA)
constexpr float kReadable = 4.5f;
// What they get where their colour alone can do it: the panel is read from
// further away than a phone
constexpr float kClear = 6.5f;
// Darker than this a colour says little about the photo
constexpr float kDarkest = 48.0f;
constexpr float kMostHaze = 0.85f;
// Never quite white or black
constexpr float kMostTone = 0.9f;
constexpr Tint kWhiteTint{ 255.0f, 255.0f, 255.0f };
constexpr Tint kBlackTint{ 0.0f, 0.0f, 0.0f };

float Linear(float channel)
{
    const float c = channel / 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float Luminance(const Tint& t)
{
    return 0.2126f * Linear(t.r) + 0.7152f * Linear(t.g) + 0.0722f * Linear(t.b);
}

Tint Mix(const Tint& a, const Tint& b, float t)
{
    return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

// The light that has this colour: lightening towards white alone would leave
// the dark ones grey.
Tint LightOf(const Tint& t)
{
    const float most = std::max({ t.r, t.g, t.b, 1.0f });
    const float up = 255.0f / most;
    return Mix({ t.r * up, t.g * up, t.b * up }, kWhiteTint, 0.45f);
}

// As bright, to sort by
float Brightness(const Tint& t)
{
    return 0.3f * t.r + 0.59f * t.g + 0.11f * t.b;
}
}

float Contrast(const Tint& a, const Tint& b)
{
    const float la = Luminance(a);
    const float lb = Luminance(b);
    return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

Tint MeanOf(const std::vector<Tint>& pixels)
{
    Tint sum;
    for (const Tint& t : pixels)
    {
        sum = { sum.r + t.r, sum.g + t.g, sum.b + t.b };
    }
    const auto count = static_cast<float>(std::max<size_t>(1, pixels.size()));
    return { sum.r / count, sum.g / count, sum.b / count };
}

Blend BlendInto(std::vector<Tint> under, const Tint& photo)
{
    if (under.empty())
    {
        return {};
    }
    const Tint mean = MeanOf(under);
    std::ranges::sort(under, {}, Brightness);
    const float known = std::min(1.0f, std::max({ mean.r, mean.g, mean.b }) / kDarkest);
    const Tint lighter = Mix(LightOf(photo), LightOf(mean), known);

    // Its own colour, moved only as far as it takes to be read; where that is
    // not enough, with the least haze that is. `worst` is the pixel hardest to
    // read on.
    const auto with = [&mean](const Tint& towards, const Tint& away, const Tint& worst)
    {
        Blend blend{ .haze = Mix(mean, away, 0.7f), .hazeStrength = 0.0f };
        for (blend.tone = 0.3f;; blend.tone += 0.02f)
        {
            blend.ink = Mix(mean, towards, blend.tone);
            if (blend.tone >= kMostTone || Contrast(blend.ink, worst) >= kClear)
            {
                break;
            }
        }
        while (blend.hazeStrength < kMostHaze &&
               Contrast(blend.ink, Mix(worst, blend.haze, blend.hazeStrength)) < kReadable)
        {
            blend.hazeStrength += 0.05f;
        }
        return blend;
    };
    // A few pixels that stand out do not count
    const Tint& bright = under[(under.size() - 1) * 92 / 100];
    const Tint& dark = under[(under.size() - 1) * 8 / 100];
    const Blend light = with(lighter, kBlackTint, bright);
    const Blend deep = with(kBlackTint, kWhiteTint, dark);
    if (light.hazeStrength != deep.hazeStrength)
    {
        return light.hazeStrength < deep.hazeStrength ? light : deep;
    }
    // The one nearer to the photo
    return light.tone <= deep.tone ? light : deep;
}

}
