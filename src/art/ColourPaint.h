#pragma once

// All colours to pick one from: every hue from left to right, full at the top
// and white at the bottom.

#include "ha/Entity.h"

#include <cstdint>

namespace Home
{

// The colour at a place on it: 0 to 1 from the left and from the top; beyond
// its edges it is the one at the edge.
Swatch ColourAt(float across, float down);

struct ColourPlace
{
    float across = 0.0f;
    float down = 0.0f;
};
ColourPlace PlaceOf(const Swatch& colour);

// Draws it with round corners: two bytes of colour and one of how much it
// covers for each pixel. The outermost `inset` pixels are as the edge of what
// is inside of them, so that a finger's ring has room there.
void PaintColours(uint8_t* out, int width, int height, float round, float inset);

}
