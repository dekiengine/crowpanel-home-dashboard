#include "cards/TileFill.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Home
{

namespace
{
// Few sizes: each is painted once, and shared
constexpr std::array<float, 7> kSides{ 112.0f, 96.0f, 84.0f, 72.0f, 60.0f, 52.0f, 44.0f };
// Beside its words it is as large as those of the fullest rooms: the rooms are
// next to each other, and one with a single lamp is not worth a larger button
constexpr float kMostBeside = 72.0f;
// A name beside its button wants that much
constexpr float kNameWide = 96.0f;
constexpr float kNameGap = 12.0f;
constexpr float kLeastWide = 80.0f;
// From this size on there is room for how it is, too
constexpr float kSaysFrom = 72.0f;
// With fewer than that named, the buttons do without names, that far apart
constexpr int kFewNamed = 3;
constexpr float kBare = 52.0f;

float Under(float side)
{
    return side >= kSaysFrom ? 48.0f : 22.0f;
}
}

PartGrid PartGrid::Of(float wide, float tall, int count)
{
    PartGrid best;
    if (count <= 0)
    {
        return best;
    }
    float most = -1000.0f;
    const int wanted = std::min(count, kMost);
    for (int columns = 1; columns <= kMost; ++columns)
    {
        for (int rows = 1; rows * columns < wanted + columns; ++rows)
        {
            const float cellWide = wide / static_cast<float>(columns);
            const float cellTall = tall / static_cast<float>(rows);
            // Of two as large the words beside it: they have more room
            for (const bool beside : { true, false })
            {
                const auto fits = [&](float side)
                {
                    return beside ? side <= kMostBeside && side + kNameGap + kNameWide <= cellWide &&
                                        side + 8.0f <= cellTall
                                  : std::max(side + 12.0f, kLeastWide) <= cellWide && side + Under(side) <= cellTall;
                };
                const auto side = std::ranges::find_if(kSides, fits);
                if (side == kSides.end())
                {
                    continue;
                }
                const int shown = std::min(wanted, rows * columns);
                // All of them first, then large, and no holes
                const float worth = static_cast<float>(shown) * 200.0f + *side -
                                    static_cast<float>(rows * columns - shown) * 14.0f;
                if (worth > most)
                {
                    most = worth;
                    best = { .shown = shown,
                             .columns = columns,
                             .rows = rows,
                             .side = *side,
                             .beside = beside,
                             .says = *side >= kSaysFrom || (beside && *side >= 44.0f),
                             .cellWide = cellWide,
                             .cellTall = cellTall };
                }
            }
        }
    }
    if (best.shown < wanted && best.shown < kFewNamed)
    {
        // As many across and down in every room as small, so that the rooms
        // look alike
        const int columns = std::max(1, static_cast<int>(wide / kBare));
        const int rows = std::max(1, static_cast<int>(tall / kBare));
        const float cellWide = wide / static_cast<float>(columns);
        const float cellTall = tall / static_cast<float>(rows);
        const auto side =
            std::ranges::find_if(kSides, [&](float s) { return s + 8.0f <= std::min(cellWide, cellTall); });
        if (const int shown = std::min(wanted, rows * columns); shown > best.shown && side != kSides.end())
        {
            best = { .shown = shown,
                     .columns = columns,
                     .rows = rows,
                     .side = *side,
                     .names = false,
                     .cellWide = cellWide,
                     .cellTall = cellTall };
        }
    }
    return best;
}

PartGrid::Spot PartGrid::SpotOf(int part) const
{
    const float left = cellWide * static_cast<float>(part % columns);
    const float middle = cellTall * (static_cast<float>(part / columns) + 0.5f);
    if (!names)
    {
        return { .x = left + cellWide * 0.5f, .y = middle, .left = left, .right = left + cellWide };
    }
    if (beside)
    {
        const float apart = static_cast<float>(NamePixels()) * 0.68f;
        return { .x = left + side * 0.5f,
                 .y = middle,
                 .left = left + side + kNameGap,
                 .right = left + cellWide - 4.0f,
                 .name = middle - apart,
                 .under = middle + apart };
    }
    const float y = middle - Under(side) * 0.5f + 2.0f;
    const float name = y + side * 0.5f + (says ? 17.0f : 15.0f);
    return { .x = left + cellWide * 0.5f,
             .y = y,
             .left = left + 2.0f,
             .right = left + cellWide - 2.0f,
             .name = name,
             .under = name + 20.0f };
}

PlainFill PlainFill::Of(float width, float height, bool measures, bool silent)
{
    const bool wide = width > 300.0f;
    const bool tall = height > 200.0f;
    PlainFill fill;
    fill.right = width - 12.0f;
    if (!wide && !tall)
    {
        fill.nameY = height - (silent ? 27.0f : 45.0f);
        fill.saysY = height - 23.0f;
        return fill;
    }
    const float middle = height * 0.5f;
    if (!tall)
    {
        fill.badge = 72.0f;
        fill.badgeX = 60.0f;
        fill.badgeY = middle;
        fill.left = 116.0f;
        // Clear of how bright it is, at the right
        fill.right = width - 48.0f;
        fill.name = measures ? 17 : 22;
        fill.says = measures ? 38 : 16;
        fill.nameY = silent ? middle : middle - (measures ? 28.0f : 15.0f);
        fill.saysY = middle + (measures ? 12.0f : 16.0f);
        return fill;
    }
    fill.middle = true;
    fill.left = 14.0f;
    fill.right = width - 14.0f;
    fill.badgeX = width * 0.5f;
    fill.badge = measures ? 72.0f : wide ? 112.0f : 96.0f;
    fill.name = wide ? 24 : 19;
    fill.says = measures ? (wide ? 60 : 38) : wide ? 18 : 15;
    // All of it together is in the middle of the tile
    const float nameTall = static_cast<float>(fill.name) * 1.4f;
    const float saysTall = silent ? 0.0f : static_cast<float>(fill.says) * 1.4f;
    constexpr float kApart = 14.0f;
    const float top = middle - (fill.badge + kApart + nameTall + saysTall) * 0.5f;
    fill.badgeY = top + fill.badge * 0.5f;
    const float words = top + fill.badge + kApart;
    // What it measures comes first
    fill.nameY = words + (measures ? saysTall : 0.0f) + nameTall * 0.5f;
    fill.saysY = words + (measures ? 0.0f : nameTall) + saysTall * 0.5f;
    return fill;
}

}
