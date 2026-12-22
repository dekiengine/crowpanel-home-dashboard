#include "cards/TileGrid.h"

#include <algorithm>
#include <cmath>

namespace Home
{

namespace
{
constexpr float kTop = 84.0f;
constexpr float kTopUnderButtons = 130.0f;
// Across the page, or with something beside the tiles
constexpr float kWide = 904.0f;
constexpr float kNarrow = 520.0f;
// Down to what is under the tiles, or to the foot of the page
constexpr float kOverButtons = 506.0f;
constexpr float kFoot = 584.0f;
// Fewer rows do not fill the page: tiles would be taller than wide
constexpr float kTallest = 146.0f;
constexpr float kTallestRoom = 182.0f;

// An even number of pixels, so its middle is on a whole one.
float Even(float pixels)
{
    return std::floor(pixels * 0.5f) * 2.0f;
}
}

float TileGrid::WidthOf(bool narrow)
{
    return narrow ? kNarrow : kWide;
}

float TileGrid::FootOf(bool low)
{
    return low ? kOverButtons : kFoot;
}

TileGrid TileGrid::Of(const Ask& ask)
{
    TileGrid grid;
    // In places: a large tile takes more than one
    int count = 0;
    for (const TileSize size : ask.sizes)
    {
        count += size == TileSize::Small ? 1 : size == TileSize::Wide ? 2 : 4;
    }
    // The rooms fill the page; everywhere else the tiles keep one size, so that
    // each finds its place
    grid.columns = ask.narrow ? 3 : !ask.rooms ? 4 : count <= 2 || count == 4 ? 2 : count <= 6 ? 3 : 4;
    grid.bands = ask.own || std::ranges::contains(ask.sizes, TileSize::Big) ? 2 : 1;
    grid.cells = Pack(ask.sizes, grid.columns);
    for (const Cell& cell : grid.cells)
    {
        grid.rows = std::max(grid.rows, cell.row + cell.tall);
    }

    grid.top = ask.underButtons ? kTopUnderButtons : kTop;
    grid.height = FootOf(ask.low) - grid.top;
    grid.width = WidthOf(ask.narrow);
    const int fit = ask.low ? 2 : 3;
    grid.more = grid.rows > fit;
    const auto fill = static_cast<float>(std::clamp(grid.rows, 1, fit));
    grid.tileWidth =
        Even((grid.width - kGap * static_cast<float>(grid.columns - 1)) / static_cast<float>(grid.columns));
    // With more rows than fit, the part of one that shows says so
    grid.tileHeight =
        grid.more ? Even((grid.height - static_cast<float>(fit) * kGap) / (static_cast<float>(fit) + 0.4f))
                  : std::min(ask.rooms ? kTallestRoom : kTallest, Even((grid.height - kGap * (fill - 1.0f)) / fill));
    return grid;
}

}
