#include "live/ScaledPart.h"

#include <algorithm>
#include <cmath>

namespace Home
{

namespace
{
// The scaler's steps: sixteenths
constexpr int kSteps = 16;
// The blocks it reads, and the width of them that it writes at once
constexpr int kBlock = 16;
constexpr int kBatch = 64;
// The least the last it writes may be, in bits: over the 1536 it can lose
constexpr int kLeastLast = 2048;
constexpr int kPixelBits = 16;
// How much closer than needed a picture may be shown, in steps
constexpr int kMostCloser = 8;
// What may be left at the right and at the bottom, in pixels
constexpr int kMostLeft = 3;

int Last(int pixels, int of)
{
    const int left = pixels % of;
    return left == 0 ? of : left;
}

// The most of `has` pixels that comes out no longer than `want`
int Most(int want, int has, int steps)
{
    int block = std::min(has, want * kSteps / steps);
    while (block < has && ScaledPart::Scaled(block + 1, steps) <= want)
    {
        ++block;
    }
    return block;
}
}  // namespace

float ScaledPart::Closer(int wantWide, int wantHigh, int hasWide, int hasHigh) const
{
    const float cover = std::max(static_cast<float>(wantWide) / static_cast<float>(hasWide),
                                 static_cast<float>(wantHigh) / static_cast<float>(hasHigh));
    return static_cast<float>(steps) / static_cast<float>(kSteps) / cover;
}

int ScaledPart::Scaled(int pixels, int steps)
{
    return pixels * (steps / kSteps) + pixels * (steps % kSteps) / kSteps;
}

std::optional<ScaledPart> FitForScaler(int wantWide, int wantHigh, int hasWide, int hasHigh)
{
    if (wantWide < 1 || wantHigh < 1 || hasWide < 1 || hasHigh < 1)
    {
        return std::nullopt;
    }
    const float cover = std::max(static_cast<float>(wantWide) / static_cast<float>(hasWide),
                                 static_cast<float>(wantHigh) / static_cast<float>(hasHigh));
    const int least = std::max(static_cast<int>(std::ceil(cover * kSteps)), 1);
    for (int steps = least; steps < least + kMostCloser && steps < kSteps * 16; ++steps)
    {
        std::optional<ScaledPart> best;
        int bestLeft = 0;
        for (int wide = Most(wantWide, hasWide, steps); wide > 0; --wide)
        {
            const int leftWide = wantWide - ScaledPart::Scaled(wide, steps);
            if (leftWide > kMostLeft || leftWide >= wantWide)
            {
                break;
            }
            for (int high = Most(wantHigh, hasHigh, steps); high > 0; --high)
            {
                const int leftHigh = wantHigh - ScaledPart::Scaled(high, steps);
                if (leftHigh > kMostLeft || leftHigh >= wantHigh)
                {
                    break;
                }
                const int last = ScaledPart::Scaled(Last(wide, kBatch), steps) *
                                 ScaledPart::Scaled(Last(high, kBlock), steps) * kPixelBits;
                if (last >= kLeastLast && (!best || leftWide + leftHigh < bestLeft))
                {
                    best = ScaledPart{ steps, wide, high };
                    bestLeft = leftWide + leftHigh;
                }
            }
        }
        if (best)
        {
            return best;
        }
    }
    return std::nullopt;
}

}  // namespace Home
