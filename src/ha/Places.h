#pragma once

// What has a tile: which devices of the home a page of the panel shows, put
// together from what somebody set up. A tile is of one device, or of a room's
// lights as one.

#include "ha/HomeSetup.h"

#include <algorithm>
#include <span>
#include <string>
#include <vector>

namespace Home
{

struct Spot
{
    // One, or a room's lights
    std::vector<std::string> ids;
    // Empty for the device's own
    std::string name{};
    // The room it is in, and its place in the setup; -1 for none
    std::string room{};
    int roomAt = -1;
    // Among those of other rooms: it says which is its own
    bool tellsRoom = false;
    TileSize size = TileSize::Small;

    bool operator==(const Spot&) const = default;
};

// Switched on and off and that is all, or nearly: a plug, a fan.
bool Switches(std::string_view domain);
bool Heats(std::string_view domain);

// Everything in a room: its lights, as one first when there are several, its
// heating, and the rest.
std::vector<Spot> InRoom(const HomeSetup& setup, int room);
// What a room's order and sizes call it
std::string_view KeyOf(const Spot& spot);
// Every device of one kind in `rooms`. The blinds, what keeps the home safe and
// what plays are of the whole home.
std::vector<Spot> OfKind(const HomeSetup& setup, MenuPage::Kind kind, std::span<const int> rooms);
// What somebody put on a page.
std::vector<Spot> OnPage(const MenuPage& page);
// A page of a kind as one of somebody's own, with the devices it has now, its
// name and its icon.
MenuPage Arranged(const HomeSetup& setup, const MenuPage& page);
// What `after` shows that `before` did not goes on the arranged pages of its
// kind, after what is there.
void JoinPages(const HomeSetup& before, HomeSetup& after);
// The first page of `menu` that shows the device: its name, empty for none.
std::string PageWith(const HomeSetup& setup, std::span<const MenuPage> menu, std::string_view id);
// How many devices of a kind the home has; for "More", how many cards.
int CountOf(const HomeSetup& setup, MenuPage::Kind kind);
// Whether the home has any of a kind.
bool HasKind(const HomeSetup& setup, MenuPage::Kind kind);

// Where each tile of a page goes: as many columns as `across`, each tile at the
// first place it fits, in the order they are. One of two rows starts on an even
// one: the panel draws a page two rows at a time.
struct Cell
{
    int row = 0;
    int column = 0;
    int wide = 1;
    int tall = 1;

    bool operator==(const Cell&) const = default;
};
std::vector<Cell> Pack(std::span<const TileSize> sizes, int across);
// Which place among those tiles one has that is held over that cell; `held` is
// the place it has now.
size_t PlaceAt(std::span<const Cell> cells, size_t held, int row, int column);
// A tile whose corner is pulled so many places to the right and down.
TileSize Pulled(TileSize from, int wide, int tall);

// `all` with some of it in another order: `order` has their places in it, as
// they are to come. The others stay where they are.
template <typename T>
void Reorder(std::vector<T>& all, std::vector<size_t> order)
{
    std::vector<T> moved;
    for (const size_t at : order)
    {
        moved.push_back(all[at]);
    }
    std::ranges::sort(order);
    for (size_t i = 0; i < order.size(); ++i)
    {
        all[order[i]] = std::move(moved[i]);
    }
}
}
