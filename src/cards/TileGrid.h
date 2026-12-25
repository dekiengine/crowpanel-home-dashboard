#pragma once

// Where the tiles of the board go: how many across, how large, and in which
// cell each is. In pixels of the screen the scene is laid out for.

#include "ha/Places.h"

#include <vector>

namespace Home
{

struct TileGrid
{
    // Between two tiles
    static constexpr float kGap = 12.0f;
    // The left edge of the tiles
    static constexpr float kLeft = 92.0f;

    struct Ask
    {
        // The page of rooms, which they fill; elsewhere tiles keep one size
        bool rooms = false;
        // Home, which has the whole screen unless something is over it
        bool home = false;
        bool bare = false;
        // Somebody's own page, where a tile can be larger
        bool own = false;
        // Something is beside the tiles, or under them
        bool narrow = false;
        bool low = false;
        // There are buttons over the tiles: the floors
        bool underButtons = false;
        // One for each tile
        std::vector<TileSize> sizes{};
    };
    static TileGrid Of(const Ask& ask);
    // How wide the tiles are together, and where they end below.
    static float WidthOf(bool narrow);
    static float FootOf(bool low);

    int columns = 1;
    // The rows of tiles in one row of the scroll: two where a tile can be that
    // tall, so that it is never in two of them
    int bands = 1;
    int rows = 0;
    std::vector<Cell> cells{};
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float tileWidth = 0.0f;
    float tileHeight = 0.0f;
    // More rows than fit: they scroll
    bool more = false;

    // So many tiles of that size side by side, with the gaps between them.
    static float Span(float one, int many)
    {
        return one * static_cast<float>(many) + kGap * static_cast<float>(many - 1);
    }
};

}
