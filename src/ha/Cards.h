#pragma once

// The cards of the page "More": the front door, the music player, the vacuum
// and the energy. Only those the home has something for are there, and they
// close up, so that none leaves a hole.

#include "ha/HomeSetup.h"

#include <array>
#include <vector>

namespace Home
{

enum class Card : uint8_t
{
    Door,
    Media,
    Vacuum,
    Energy,
    Power,
};
inline constexpr std::array kAllCards{ Card::Door, Card::Media, Card::Vacuum, Card::Energy, Card::Power };

// On the screen, in pixels: from x0, y0 up to x1, y1.
struct CardBox
{
    Card card = Card::Door;
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;

    bool operator==(const CardBox&) const = default;
};

bool HasCard(const HomeSetup& setup, Card card);
// Where the scene has it. A front door without a camera is only its foot.
CardBox DrawnAt(const HomeSetup& setup, Card card);
// Those there are, each in its place.
std::vector<CardBox> CardsOf(const HomeSetup& setup);
// Whether the cards, and the home, are the same in both: then the rooms, the
// menu and the devices can change under the screen as it is.
bool SameCards(const HomeSetup& a, const HomeSetup& b);

}
