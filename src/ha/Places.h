#pragma once

// What has a tile: which devices of the home a page of the panel shows, put
// together from what somebody set up. A tile is of one device, or of a room's
// lights as one.

#include "ha/HomeList.h"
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
// heating, and the rest by their kind.
std::vector<Spot> InRoom(const HomeSetup& setup, int room);
// As large as a device is when somebody puts it on a page: what has more to
// show than a name gets the room for it.
TileSize SizeToStart(const HomeSetup& setup, std::string_view id);
// Home as the panel fills it: what the front door's camera sees, the time, the
// music, the to-do list, the scenes, a lamp and the heating, each large enough
// to be used there, and in the places left some more to switch. One somebody
// arranged is as it was.
MenuPage HomePage(const HomeSetup& setup, const MenuPage& page);
// The panel as it comes, for that home.
HomeSetup FirstSetup(const HomeList& home, const std::string& server, const std::string& token);
// The devices on a page now. One of a kind has every one of that kind.
std::vector<std::string> DevicesOn(const HomeSetup& setup, const MenuPage& page);
// Puts a device on that page of the setup's menu, last, or takes it off. A page
// of a kind is somebody's own from then on; the rooms follow the home, and stay.
void PutOn(HomeSetup& setup, size_t page, std::string_view id);
void TakeOff(HomeSetup& setup, size_t page, std::string_view id);
// What a room's order and sizes call it
std::string_view KeyOf(const Spot& spot);
// Every device of one kind in `rooms`. The blinds, what keeps the home safe and
// what plays are of the whole home.
std::vector<Spot> OfKind(const HomeSetup& setup, MenuPage::Kind kind, std::span<const int> rooms);
// Whether one of `rooms` has something of that kind.
bool HasIn(const HomeSetup& setup, MenuPage::Kind kind, std::span<const int> rooms);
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
// Whether both are of the same home, with the same at the top of the screen and
// the same meters: then the screen can stay as the rest changes.
bool SameTop(const HomeSetup& a, const HomeSetup& b);
// How many devices of a kind the home has.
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
