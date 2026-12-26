#pragma once

// The page of tiles. One has the rooms, each a tile with what is in it, and a
// tap goes into the room. Every other page has a tile for each
// device: of one room, of one kind (the lights, the heating, the blinds, the
// plugs and fans), or those somebody put on Home or a page of their own, where a
// tile can be larger. A tap on one picks it, for the inspector beside the tiles;
// its round button switches it right there.
//
// A home with more than one floor has them as words over the tiles, and shows
// one at a time; more tiles than fit scroll under the finger (Deki's Scroll
// Component, which spawns rows of tiles and uses them again).

#include "cards/TileFill.h"
#include "cards/TileGrid.h"
#include "cards/TileLook.h"
#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Settle.h"
#include "common/Style.h"
#include "ha/HomeSetup.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "home/House.h"
#include "live/LiveFaces.h"
#include "live/LiveStills.h"

#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class CeramicComponent;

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
        // Tiles somebody chose, or the panel for them, on the whole screen
        Home,
        Rooms,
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

    // A tile in its place, as somebody dragged them
    struct Placed
    {
        // The room it is of; -1 for a device
        int room = -1;
        // KeyOf the device's
        std::string key{};
        TileSize size = TileSize::Small;
    };

    struct Events
    {
        // The page is of these from now on (Sources::things)
        std::function<void(std::vector<Spot> spots)> shows;
        // Into a room, with `device` picked there when it is not empty, and out
        // of it
        std::function<void(int room, const std::string& device)> enter;
        std::function<void()> back;
        // A room's lights, or a device, switched on its tile
        std::function<void(int room)> light;
        std::function<void(int tile)> tap;
        // A camera to see large
        std::function<void(int tile)> watch;
        // The clock and the weather were tapped
        std::function<void()> weather;
        // Another tile is picked, or none (-1)
        std::function<void(int tile)> picked;
        // The lights of the floor shown off; every blind open, or closed
        std::function<void(const std::vector<int>& rooms)> lightsOff;
        std::function<void(bool open)> blinds;
        std::function<void(const Edited& edited)> edit;
        // A tile was held down: the page is to be changed (Page::editing)
        std::function<void()> hold;
        // The tiles that show, in their new order and sizes
        std::function<void(const std::vector<Placed>& tiles)> arrange;
    };
    // The home cannot be reached: the tiles show how it was, dimmer.
    void Rest(bool rests);

    struct Sources
    {
        const House& house;
        const HomeSetup& setup;
        // Of the devices it said it shows
        const std::vector<ThingState>& things;
        const IconArt& art;
        // What the large tiles show
        LiveFaces& faces;
    };

    // What a page is of, and what it leaves room for.
    struct Page
    {
        View view = View::Home;
        // Over the tiles, when there are no floors there
        std::string title{};
        // The page a room is on: it is before the title, and leads back there
        std::string from{};
        // The room, inside one
        int room = -1;
        // Somebody's own
        MenuPage own{};
        // Something is beside the tiles, or under them
        bool narrow = false;
        bool low = false;
        // A pencil on every tile, and one tile more on a page somebody fills,
        // for something new: a tap changes what it is of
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
    // The panel has other colours
    void Recolour();
    // The room as the house has it now.
    void ShowStatus(int room);

    // Something lies where what is beside the tiles goes: they move out from
    // under it, to beside it.
    void SetCovered(bool covered);

    // The device picked: its place among those shown, -1 for none.
    void Pick(int tile);
    // The same by what it is, when it is here, and into view
    void PickDevice(std::string_view id);
    int Picked() const { return m_Picked; }

    // Moving and sizing the tiles with a finger, in the scene: a tile that is
    // held comes off its place and goes where the finger takes it, and the
    // others make room; its corner makes it larger and smaller. These see
    // every touch while nothing is over the page.
    void TouchDown(Point at);
    void TouchMove(Point at);
    void TouchUp();
    // A tile is under the finger, or on its way to its place
    bool Holding() const { return m_Hold.kind != Hold::Kind::None; }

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
        TileSize size = TileSize::Small;
        // How far off its place it still is, in pixels, right and down
        Point off{};
        // How lit its tile is drawn, 0 to 1
        float shown = 0.0f;

        bool IsNew() const { return room < 0 && thing < 0; }
    };

    static constexpr size_t kParts = PartGrid::kMost;
    // A button for one device of a room
    struct Part
    {
        Deki2D::ShapeComponent* shape = nullptr;
        DekiInput::InputCollider* hit = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::TextComponent* says = nullptr;
        // What the letters of its name were chosen for
        std::string fitted{};
        float room = 0.0f;
        int letters = 0;
        // Those it has room for
        int fits = 0;
        // Of m_Spots; -1 for the room itself, which has more than fits
        int thing = -1;
    };
    struct Tile
    {
        Deki2D::ShapeComponent* shape = nullptr;
        CeramicComponent* ceramic = nullptr;
        DekiInput::InputCollider* hit = nullptr;
        Deki2D::ShapeComponent* badge = nullptr;
        DekiInput::InputCollider* badgeHit = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::SpriteComponent* picture = nullptr;
        // On a camera's picture
        Deki::Object* live = nullptr;
        // How bright or how far open it is
        Deki2D::ShapeComponent* level = nullptr;
        Deki2D::ShapeComponent* levelNow = nullptr;
        // The corner to pull, while the page is changed
        Deki2D::SpriteComponent* grip = nullptr;
        // Round the picked one while the page is changed: a picture hides its colour
        Deki2D::ShapeComponent* frame = nullptr;
        Deki2D::TextComponent* corner = nullptr;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::TextComponent* state = nullptr;
        // What is in a room, on the room's tile
        std::array<Part, kParts> parts{};
        // Of m_Items; -1 for none
        int item = -1;
        // It shows more than its name (LiveFaces)
        bool faced = false;
    };
    // It gets another row's tiles as that scrolls away.
    struct Row
    {
        Deki::Object* slot = nullptr;
        // Keeps the tiles on whole pixels while the slot moves between them
        Deki::Object* body = nullptr;
        std::array<Tile, kTiles> tiles{};
        // Of the scroll
        int index = -1;
    };
    // The finger on a tile, and what it does to it.
    struct Hold
    {
        enum class Kind : uint8_t
        {
            None,
            // Down, and not yet long enough or far enough for either
            Waiting,
            Moving,
            Sizing,
            // Let go: it glides onto its place
            Landing,
            // The same after sizing, for the frame that went with the finger
            Fitting,
        };
        Kind kind = Kind::None;
        // Of m_Items
        int item = -1;
        // Its corner is what is held
        bool corner = false;
        // The page was to be changed already
        bool editing = false;
        Point down{};
        Point now{};
        float seconds = 0.0f;
        // Where on the tile the finger is: -0.5 to 0.5
        Point on{};
        // The size it had, and a place's then, in pixels: with a larger tile the
        // others can become less tall, and the finger would be elsewhere
        TileSize from = TileSize::Small;
        float placeWide = 0.0f;
        float placeTall = 0.0f;
        // How large the tile was, and how large the frame is that goes with the
        // finger, in pixels
        Point was{};
        Point frame{};
        // The cell that was looked at last
        int row = -1;
        int column = -1;
        // Something is in another place now, or another size
        bool changed = false;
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
    // Which of them have something on the page shown; the floor shown is one
    void FindUsed();
    // What the page has, on the floor shown.
    std::vector<Spot> SpotsNow() const;
    // How many floors there are to pick from now: none with one, or for what is
    // of one room or of the whole home, the blinds and somebody's own pages.
    int Floors() const;
    TileLook LookOf(const Item& item) const;
    float LitOf(const Item& item) const;
    void Press(const Item& item, bool badge);
    void ShowFloor(int floor, bool fromTop = true);
    // The tiles of it: what they are of, and where they go.
    void Fill(bool fromTop);
    void MakeItems();
    // With `anew` the tiles are of something else now. Those of the same items
    // keep what they show, but for where they are.
    void Lay(bool fromTop, bool anew = true);
    // What the tiles are of, and how large, in their order
    std::vector<std::pair<std::string, TileSize>> Shows() const;
    std::vector<TileSize> SizesNow() const;
    TileGrid GridFor(std::vector<TileSize> sizes) const;
    static Tile TileOf(Deki::Object* o);
    void ShowRowOf(int item);

    // Moving and sizing (RoomBoardHold.cpp)
    int ItemAt(Point at, Point& on, bool& corner) const;
    // The same tile, after the list was made anew
    int SameItem(const Item& item, const std::string& key) const;
    void PickUp();
    void Take();
    void UpdateHold(float seconds);
    void Carry(float seconds);
    void Pull();
    void Fit(float seconds);
    void PlacePull();
    void Land(float seconds);
    void LetGo();
    void ShowItem(int item);
    void DropHold();
    // The tiles where they go now, on their way there from where they were.
    void Reflow(const std::vector<Point>& were);
    std::vector<Point> PlacesNow() const;
    Point PlaceOf(const Item& item) const;
    // Its top left there, and its size
    static Point CornerOf(const TileGrid& grid, const Cell& cell);
    static Point SizeOf(const TileGrid& grid, const Cell& cell);
    void PlaceHeld(Point middle);
    bool Slide(float seconds);
    bool IsHeld(const Item& item) const
    {
        return (m_Hold.kind == Hold::Kind::Moving || m_Hold.kind == Hold::Kind::Landing) && m_Hold.item >= 0 &&
               &item == &m_Items[static_cast<size_t>(m_Hold.item)];
    }
    // The frame under the finger is round it, not its own
    bool IsSized(const Item& item) const
    {
        return (m_Hold.kind == Hold::Kind::Sizing || m_Hold.kind == Hold::Kind::Fitting) && m_Hold.item >= 0 &&
               &item == &m_Items[static_cast<size_t>(m_Hold.item)];
    }
    bool IsPicked(const Item& item) const;
    // What is over the tiles: the floors or a title, and the buttons for all.
    void ShowTop();
    // Gives how far from the left the title begins
    float ShowCrumb(bool shown);
    void ShowFloors(float room);
    void ShowRoomInfo();
    void ShowNote();
    void PressButton(int button);
    size_t RowOf(Deki::Object* slot);
    void MakeRows();
    void FillRow(Deki::Object* slot, int index);
    void PlaceTile(Tile& tile, const Item& item);
    // On the row, as far off its place as it is while the tiles settle.
    void PutTile(Tile& tile, const Item& item);
    void ShowTile(Tile& tile);
    void ColourTile(Tile& tile);
    void ShowTopFade();
    void ShowParts(Tile& tile);
    // Its icon and its words, as large as the tile lets them be
    void FillPlain(Tile& tile, const Item& item, const TileLook& look);
    void ColourParts(Tile& tile);
    void PressPart(const Tile& tile, const Part& part);
    void ShowLevel(Tile& tile, std::optional<float> level);
    void PlaceRow(Row& row);
    const Item& ItemOn(const Tile& tile) const { return m_Items[static_cast<size_t>(tile.item)]; }
    const Spot& SpotOf(const Item& item) const { return m_Spots[static_cast<size_t>(item.thing)]; }
    // One of the tiles can be picked: not a room
    bool Picks() const { return m_Page.view != View::Rooms && !m_Spots.empty(); }
    // Every page but the rooms and what is in them is somebody's to fill
    bool Fills() const { return m_Page.view != View::Rooms && m_Page.view != View::Room; }
    // Its tiles have the sizes somebody gave them, and are there one by one
    bool IsBoard() const { return m_Page.view == View::Home || m_Page.view == View::Own; }
    void ShowFaces();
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
    LiveFaces* m_Faces = nullptr;
    TouchFeedback* m_Touch = nullptr;
    Events m_Events;

    Deki2D::ScrollComponent* m_Scroll = nullptr;
    Deki2D::ClipComponent* m_Clip = nullptr;
    // Of the window the tiles are in, without the shadows below it
    float m_WindowHeight = 0.0f;
    Deki2D::ScrollElement* m_Element = nullptr;
    DekiInput::InputCollider* m_Hit = nullptr;
    std::vector<Row> m_Rows;
    std::array<Button, kButtons> m_Buttons{};

    std::vector<Floor> m_Floors;
    // Those to pick from on this page, as places in m_Floors
    std::vector<int> m_Used;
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
    // The room somebody last moved or sized, by its name: it has the frame
    std::string m_PickedRoom;
    Hold m_Hold;
    // What is under the finger, over all the others
    Tile m_Held;
    // Round the tile whose corner is pulled, as large as the finger makes it
    Deki::Object* m_Pull = nullptr;
    Deki2D::ShapeComponent* m_PullFrame = nullptr;
    Deki::Object* m_PullGrip = nullptr;
    bool m_HasCameras = false;
    // The home cannot be reached; and how far the tiles are on the way to
    // showing it, 0 to 1
    bool m_Rests = false;
    float m_Rest = 0.0f;
    // Over the tiles then
    Deki2D::ShapeComponent* m_Veil = nullptr;
    bool m_Covered = false;
    // Covered or uncovered since the last frame: the tiles move next frame,
    // not in the middle of the tap that did it
    bool m_Moved = false;

    // Where the tiles go
    TileGrid m_Grid;
    Settle m_Settle{ 0.05f, 0.09f };

    Deki::Object* m_Back = nullptr;
    // The page before the room's name, and the mark between them
    Deki2D::ShapeComponent* m_Crumb = nullptr;
    Deki2D::TextComponent* m_CrumbText = nullptr;
    Deki::Object* m_CrumbNext = nullptr;
    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Info = nullptr;
    // For everything shown at once, from the right
    std::array<Deki2D::TextComponent*, 2> m_AllTexts{};
    std::array<Deki::Object*, 2> m_AllButtons{};
    // Fades what goes on below: over what is under the tiles, and at the foot of
    // the page; left and right
    std::array<std::array<Deki::Object*, 2>, 2> m_Fades{};
    // Over the tiles, as far as they are scrolled
    std::array<Deki2D::SpriteComponent*, 2> m_TopFades{};
    Deki2D::TextComponent* m_Note = nullptr;
};

}
