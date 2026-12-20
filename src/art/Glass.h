#pragma once

// A card's face painted into a picture of the screen behind it: dark glass with
// round corners and a fine light edge, as tools/make_art.py (backdrop) draws
// it. Plain data with nothing of Deki in it, so tests/ can check it.

#include "art/Painter.h"

namespace Home
{

// `box` is in the picture's pixels. `sheen`: how much light falls on its top
// and on its foot, 0 to 1.
void PaintGlass(const Canvas& picture, const Region& box, float sheenTop, float sheenFoot);

}
