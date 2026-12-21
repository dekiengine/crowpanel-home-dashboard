#pragma once

// What opens and closes at home, drawn as far open as it is: a blind, curtains,
// a window, a door, a garage, a gate, an awning.

#include "art/Painter.h"
#include "ha/Details.h"

namespace Home
{

// What the drawings are laid out on. Another size gets the same, smaller, with
// more wall around it.
inline constexpr int kOpeningWide = 324;
inline constexpr int kOpeningTall = 190;

// Where PaintOpening draws: the rest stays as PaintAround left it. `width`
// and `height` are the whole picture's.
Region MovesIn(int width, int height, Opening::Kind kind);

// What stays as it is, over the whole picture.
void PaintAround(const Canvas& canvas, Opening::Kind kind, bool night);

// What moves, over what PaintAround drew. `open` and `slats` go from 0 to 1; at
// 1 the slats lie flat and let the light in.
void PaintOpening(const Canvas& canvas, Opening::Kind kind, float open, float slats, bool night);

// Lets `from`, the same part of the same drawing, shine through: 0 not at all,
// 1 is all of it. So a blind on its way shows where it goes.
void ShineThrough(const Canvas& canvas, const Canvas& from, float strength);
}
