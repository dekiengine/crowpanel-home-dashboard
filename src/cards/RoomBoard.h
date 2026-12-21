#pragma once

// The page of tiles. At home it has the rooms, each a tile with its light on
// it, and a tap goes into the room. Every other page has a tile for each
// device: of one room, of one kind (the lights, the heating, the blinds, the
// plugs and fans), or those somebody put on a page of their own, where a tile
// can be larger. A tap on one picks it, for the inspector beside the tiles;
// its round button switches it right there.
//
// A home with more than one floor has them as words over the tiles, and shows
// one at a time; more tiles than fit scroll under the finger (Deki's Scroll
// Component, which spawns rows of tiles and uses them again).

#include "cards/TileGrid.h"
#include "cards/TileLook.h"
#include "common/IconArt.h"
#include "common/RoomArt.h"
#include "common/Parts.h"
#include "common/Settle.h"
#include "common/Style.h"
#include "ha/HomeSetup.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "home/House.h"
#include "live/LiveStills.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace Deki2D
{
class ClipComponent;
class ScrollComponent;
class ScrollElement;
}
namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class TouchFeedback;

class RoomBoard
{
public:
    enum class View
    {
        Home,
        // Inside one
        Room,
        Lights,
        Heating,
        Blinds,
        Others,
        Security,
        Media,
        Own,
    };
    // A tile tapped to be changed: a room, or a device; or neither, for
    // something new.
    struct Edited
    {
        View view = View::Home;
        int room = -1;
        std::string device{};
        // The floor that shows; empty without any
        std::string floor{};
    };

    struct Events
    {
        // The page is of these from now on (Sources::things)
        std::function<void(std::vector<Spot> spots)> shows;
        // Into a room, and out of it
        std::function<void(int room)> enter;
        std::function<void()> back;
        // A room's lights, or a device, switched on its tile
        std::function<void(int room)> light;
        std::function<void(int tile)> tap;
        // A camera to see large
        std::function<void(int tile)> watch;
        // Another tile is picked, or none (-1)
        std::function<void(int tile)> picked;
        // The lights of the floor shown off; every blind open, or closed
        std::function<void(const std::vector<int>& rooms)> lightsOff;
        std::function<void(bool open)> blinds;
        std::function<void(const Edited& edited)> edit;
    };

    struct Sources
    {
        const House& house;
        const HomeSetup& setup;
        // Of the devices it said it shows
        const std::vector<ThingState>& things;
        const IconArt& art;
        const RoomArt& rooms;
    };

    // What a page is of, and what it leaves room for.
    struct Page
    {
        View view = View::Home;
        // Over the tiles, when there are no floors there
        std::string title{};
        // The room, inside one
        int room = -1;
        // Somebody's own
        MenuPage own{};
        // Something is beside the tiles, or under them
        bool narrow = false;
        bool low = false;
        // A pencil on every tile and one tile more, for something new: a tap
        // changes what it is of
        bool editing = false;

        bool operator==(const Page&) const = default;
    };

    // The house has its rooms by now.
    void Wire(const Parts& parts, const Sources& sources, TouchFeedback& touch, Events events);
    void Update(float seconds, float fadeSpeed);

    void Show(const Page& page);
    // The house has other rooms or devices: the next Show, of the same page,
    // stays at its floor, where it was scrolled to and with the tile picked.
    void Reload();
    // The tiles shown next settle into place (Settle.h): from below with 1,
    // from above with -1.
    void SettleIn(int from) { m_Settle.Start(from); }
    const Page& Shown() const { return m_Page; }
    // The same devices, changed.
    void RefreshThings();
    // The room as the house has it now.
    void ShowStatus(int room);

    // Something lies where what is beside the tiles goes: they move out from
    // under it, to beside it.
    void SetCovered(bool covered);

    // The device picked: its place among those shown, -1 for none.
    void Pick(int tile);
    int Picked() const { return m_Picked; }

    // The pictures of the cameras it shows now
    void AddWants(std::vector<LiveStills::Want>& wants) const;
    void ShowPictures(const LiveStills& stills);

private:
    // On a row of the scroll. A page of somebody's own has two rows of tiles on
    // each, so that a large one is never in two of them
    static constexpr int kTiles = 8;
    static constexpr int kButtons = 6;

    // What a tile is of: a room, or a device; neither for something new.
    struct Item
    {
        int room = -1;
        int thing = -1;
        Cell cell{};
        // How lit its tile is drawn, 0 to 1
        float shown = 0.0f;

        bool IsNew() const { return room < 0 && thing < 0; }
    };

    struct Tile
    {
        Deki2D::ShapeComponent* shape = nullptr;
        DekiInput::InputCollider* hit = nullptr;
        Deki2D::ShapeComponent* badge = nullptr;
        DekiInput::InputCollider* badgeHit = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::SpriteComponent* picture = nullptr;
        // A room's, beside its button
        Deki2D::SpriteComponent* side = nullptr;
        // Round the picked one while the page is changed: a picture hides its colour
        Deki2D::ShapeComponent* frame = nullptr;
        Deki2D::TextComponent* corner = nullptr;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::TextComponent* state = nullptr;
        // Of m_Items; -1 for none
        int item = -1;
    };
    // It gets another row's tiles as that scrolls away.
    struct Row
    {
        Deki::Object* slot = nullptr;
        // Keeps the tiles on whole pixels while the slot moves between them
        Deki::Object* body = nullptr;
        std::array<Tile, kTiles> tiles{};
    };
    struct Floor
    {
        std::string name{};
        std::vector<int> rooms{};
    };
    struct Button
    {
        Deki2D::ShapeComponent* shape = nullptr;
        Deki2D::TextComponent* text = nullptr;
    };

    void FindFloors();
    // What the page has, on the floor shown.
    std::vector<Spot> SpotsNow() const;
    // The floors to pick from now: none with one, or for what is of one room or
    // of the whole home, the blinds and somebody's own pages.
    int Floors() const;
    TileLook LookOf(const Item& item) const;
    float LitOf(const Item& item) const;
    void Press(const Item& item, bool badge);
    void ShowFloor(int floor);
    // The tiles of it: what they are of, and where they go.
    void Fill(bool fromTop);
    // What is over the tiles: the floors or a title, and the buttons for all.
    void ShowTop();
    void ShowFloors(float room);
    void ShowRoomInfo();
    void ShowNote();
    void PressButton(int button);
    size_t RowOf(Deki::Object* slot);
    void FillRow(Deki::Object* slot, int index);
    void PlaceTile(Tile& tile, const Item& item);
    // On the row, as far off its place as it is while the tiles settle.
    void PutTile(Tile& tile, const Item& item);
    void ShowTile(Tile& tile);
    void ColourTile(Tile& tile);
    void PlaceRow(Row& row);
    const Item& ItemOn(const Tile& tile) const { return m_Items[static_cast<size_t>(tile.item)]; }
    const Spot& SpotOf(const Item& item) const { return m_Spots[static_cast<size_t>(item.thing)]; }
    bool IsCamera(const Item& item) const;
    LiveStills::Want WantOf(const Tile& tile) const;
    bool Narrow() const;
    float Width() const;
    float Foot() const;

    template <typename Run>
    void EachTile(Run&& run)
    {
        for (Row& row : m_Rows)
        {
            for (Tile& tile : row.tiles)
            {
                if (tile.item >= 0)
                {
                    run(tile, ItemOn(tile));
                }
            }
        }
    }

    const House* m_House = nullptr;
    const HomeSetup* m_Setup = nullptr;
    const std::vector<ThingState>* m_Things = nullptr;
    const IconArt* m_Art = nullptr;
    const RoomArt* m_RoomArt = nullptr;
    TouchFeedback* m_Touch = nullptr;
    Events m_Events;

    Deki2D::ScrollComponent* m_Scroll = nullptr;
    Deki2D::ClipComponent* m_Clip = nullptr;
    Deki2D::ScrollElement* m_Element = nullptr;
    DekiInput::InputCollider* m_Hit = nullptr;
    std::vector<Row> m_Rows;
    std::array<Button, kButtons> m_Buttons{};

    std::vector<Floor> m_Floors;
    // Reload: the next Show has other devices; the one picked before
    bool m_Reloaded = false;
    std::string m_WasPicked;
    int m_Floor = 0;
    // The floor the first button shows: there can be more than buttons
    int m_FirstButton = 0;

    Page m_Page;
    std::vector<Spot> m_Spots;
    std::vector<Item> m_Items;
    int m_Picked = -1;
    bool m_HasCameras = false;
    bool m_Covered = false;
    // Covered or uncovered since the last frame: the tiles move next frame,
    // not in the middle of the tap that did it
    bool m_Moved = false;

    // Where the tiles go
    TileGrid m_Grid;
    Settle m_Settle{ 0.05f, 0.09f };

    Deki::Object* m_Back = nullptr;
    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Info = nullptr;
    // For everything shown at once, from the right
    std::array<Deki2D::TextComponent*, 2> m_AllTexts{};
    std::array<Deki::Object*, 2> m_AllButtons{};
    // Fades what goes on below: over what is under the tiles, and at the foot of
    // the page; left and right
    std::array<std::array<Deki::Object*, 2>, 2> m_Fades{};
    Deki2D::TextComponent* m_Note = nullptr;
};

}
