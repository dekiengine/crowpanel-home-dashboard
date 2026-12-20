#pragma once

// Letters that belong to the photo they are on: in its own colour, just
// as much lighter or darker as it takes to read them, and where the photo is too busy for that a
// haze of the same colour behind them.

#include <vector>

namespace Home
{

struct Tint
{
    // 0 to 255
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

struct Blend
{
    Tint ink{ 255.0f, 255.0f, 255.0f };
    Tint haze{};
    // How much of the photo it covers, 0 to 1
    float hazeStrength = 0.5f;
    // How far the ink is from the photo's colour, 0 to 1
    float tone = 1.0f;
};

// How well one can be read on the other: 1 not at all, 21 black on white.
float Contrast(const Tint& a, const Tint& b);
Tint MeanOf(const std::vector<Tint>& pixels);
// `under`: the pixels where the letters go. `photo`: the colour of all of it, for
// where those are too dark to have one.
Blend BlendInto(std::vector<Tint> under, const Tint& photo);

}
