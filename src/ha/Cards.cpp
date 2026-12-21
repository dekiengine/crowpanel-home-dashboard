#include "ha/Cards.h"

#include <algorithm>
#include <tuple>

namespace Home
{

namespace
{
// tools/gen_scene.py draws them there
constexpr std::array kDrawn{
    CardBox{ Card::Door, 100, 84, 620, 412 },   CardBox{ Card::Media, 632, 84, 1004, 292 },
    CardBox{ Card::Vacuum, 632, 304, 1004, 412 }, CardBox{ Card::Energy, 100, 424, 620, 584 },
    CardBox{ Card::Power, 632, 424, 1004, 584 },
};
constexpr int kDoorFoot = 84;
constexpr int kLeft = 100;
constexpr int kTop = 84;
constexpr int kGap = 12;

bool IsWide(const CardBox& box)
{
    return box.x0 == kLeft;
}
}

bool HasCard(const HomeSetup& setup, Card card)
{
    switch (card)
    {
        case Card::Door: return !setup.camera.empty() || !setup.lock.empty() || !setup.doorbell.empty();
        case Card::Media: return !setup.media.empty();
        case Card::Vacuum: return !setup.vacuum.empty();
        case Card::Energy: return !setup.grid.empty() || !setup.solar.empty();
        case Card::Power: return !setup.power.empty();
    }
    return false;
}

bool SameCards(const HomeSetup& a, const HomeSetup& b)
{
    const auto of = [](const HomeSetup& s)
    {
        return std::tie(s.server, s.token, s.media, s.weather, s.vacuum, s.lock, s.doorbell, s.camera, s.power, s.grid,
                        s.solar, s.returned);
    };
    return of(a) == of(b);
}

CardBox DrawnAt(const HomeSetup& setup, Card card)
{
    CardBox box = *std::ranges::find(kDrawn, card, &CardBox::card);
    if (card == Card::Door && setup.camera.empty())
    {
        box.y0 = box.y1 - kDoorFoot;
    }
    return box;
}

std::vector<CardBox> CardsOf(const HomeSetup& setup)
{
    std::vector<CardBox> out;
    for (const CardBox& drawn : kDrawn)
    {
        if (HasCard(setup, drawn.card))
        {
            out.push_back(DrawnAt(setup, drawn.card));
        }
    }
    // Two columns, the wide ones in the first. With none of those the others
    // take both, each where there is more room.
    const bool wide = std::ranges::any_of(out, IsWide);
    const CardBox& narrow = kDrawn[1];
    const std::array<int, 2> x{ kLeft, wide ? narrow.x0 : kLeft + (narrow.x1 - narrow.x0) + kGap };
    std::array<int, 2> y{ kTop, kTop };
    for (CardBox& box : out)
    {
        const size_t column = wide ? (IsWide(box) ? 0 : 1) : (y[0] <= y[1] ? 0 : 1);
        box = { .card = box.card,
                .x0 = x[column],
                .y0 = y[column],
                .x1 = x[column] + (box.x1 - box.x0),
                .y1 = y[column] + (box.y1 - box.y0) };
        y[column] = box.y1 + kGap;
    }
    return out;
}

}
