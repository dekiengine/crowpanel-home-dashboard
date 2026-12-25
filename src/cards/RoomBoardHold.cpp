#include "cards/RoomBoard.h"

#include "ClipComponent.h"
#include "InputCollider.h"
#include "InputDispatch.h"
#include "ScrollComponent.h"

#include <algorithm>
#include <cmath>
#include <utility>

// The part of the board that moves and sizes its tiles under a finger. While a
// tile is held the list is in the order it would have; it is kept when the
// tile is let go (Events::arrange).

namespace Home
{

namespace
{
constexpr float kGap = TileGrid::kGap;
// Held this long, a tile is to be moved: longer where a tap does something
// else, as nobody asked to change the page yet
constexpr float kHoldSeconds = 0.5f;
constexpr float kHoldEditing = 0.25f;
// In pixels: further is no tap
constexpr float kSlop = 10.0f;
// The corner to pull, from the tile's edges in
constexpr float kCorner = 52.0f;
// This near to the edge of the window the tiles scroll under the finger, and
// how fast they do, a second
constexpr float kEdge = 36.0f;
constexpr float kScrollSpeed = 320.0f;
// How quickly tiles take their places
constexpr float kSlideRate = 16.0f;
constexpr float kLandRate = 22.0f;
constexpr float kLandMost = 0.35f;
// The frame at a pulled corner goes this far past the largest tile, and is
// never smaller than this part of a small one
constexpr float kPullPast = 14.0f;
constexpr float kPullLeast = 0.7f;
}

bool RoomBoard::IsPicked(const Item& item) const
{
    return item.thing >= 0  ? item.thing == m_Picked
           : item.room >= 0 ? !m_PickedRoom.empty() && (*m_House)[item.room].name == m_PickedRoom
                            : false;
}

// `on`: where on the tile that is.
int RoomBoard::ItemAt(Point at, Point& on, bool& corner) const
{
    for (const Row& row : m_Rows)
    {
        if (!row.slot->IsActive())
        {
            continue;
        }
        for (const Tile& tile : row.tiles)
        {
            if (tile.item < 0 || !tile.hit || !tile.hit->HitTest(at.x, at.y) || ItemOn(tile).IsNew())
            {
                continue;
            }
            const Deki::Object* o = tile.hit->GetOwner();
            on = { (at.x - o->GetWorldX()) / tile.hit->width, (at.y - o->GetWorldY()) / tile.hit->height };
            const float reach = kCorner * OnePixel();
            corner = (0.5f - on.x) * tile.hit->width < reach && (0.5f + on.y) * tile.hit->height < reach;
            return tile.item;
        }
    }
    return -1;
}

int RoomBoard::SameItem(const Item& item, const std::string& key) const
{
    const auto same = std::ranges::find_if(m_Items,
                                           [&](const Item& now)
                                           {
                                               return item.thing >= 0 ? now.thing >= 0 && KeyOf(SpotOf(now)) == key
                                                                      : now.room >= 0 && now.room == item.room;
                                           });
    return same != m_Items.end() ? static_cast<int>(same - m_Items.begin()) : -1;
}

void RoomBoard::TouchDown(Point at)
{
    if (m_Hold.kind == Hold::Kind::Landing || m_Hold.kind == Hold::Kind::Fitting)
    {
        LetGo();
    }
    DropHold();
    if (!m_Scroll || !m_Clip || !m_Hit || !m_Held.hit || !m_Scroll->GetOwner()->IsActiveInHierarchy())
    {
        return;
    }
    Hold hold{ .kind = Hold::Kind::Waiting, .editing = m_Page.editing, .down = at, .now = at };
    hold.item = ItemAt(at, hold.on, hold.corner);
    if (hold.item < 0)
    {
        return;
    }
    hold.from = m_Items[static_cast<size_t>(hold.item)].size;
    hold.placeWide = m_Grid.tileWidth + kGap;
    hold.placeTall = m_Grid.tileHeight + kGap;
    m_Hold = hold;
    if (m_Page.editing && hold.corner)
    {
        Take();
        m_Hold.kind = Hold::Kind::Sizing;
        m_Hold.was = m_Hold.frame = SizeOf(m_Grid, m_Items[static_cast<size_t>(hold.item)].cell);
        ShowItem(hold.item);
        PlacePull();
        SetShown(m_Pull, true);
    }
}

void RoomBoard::TouchMove(Point at)
{
    m_Hold.now = at;
    if (m_Hold.kind != Hold::Kind::Waiting)
    {
        return;
    }
    const float right = std::fabs(at.x - m_Hold.down.x) * PixelsPerMeter();
    const float down = std::fabs(at.y - m_Hold.down.y) * PixelsPerMeter();
    if (std::max(right, down) < kSlop)
    {
        return;
    }
    // Up and down is to scroll, where there is more than fits
    const bool scrolls = m_Grid.more && down >= right && !IsPicked(m_Items[static_cast<size_t>(m_Hold.item)]);
    if (m_Page.editing && !scrolls)
    {
        PickUp();
        return;
    }
    m_Hold.kind = Hold::Kind::None;
}

void RoomBoard::TouchUp()
{
    using Kind = Hold::Kind;
    if (m_Hold.kind == Kind::Moving || m_Hold.kind == Kind::Sizing)
    {
        DekiInput::InputDispatch::ReleaseGesture();
        const float moved = std::hypot(m_Hold.now.x - m_Hold.down.x, m_Hold.now.y - m_Hold.down.y);
        if (m_Hold.editing && !m_Hold.changed && moved < kSlop * OnePixel())
        {
            // A tap, though a slow one, or one on the corner
            const Item item = m_Items[static_cast<size_t>(m_Hold.item)];
            LetGo();
            Press(item, false);
            return;
        }
    }
    switch (m_Hold.kind)
    {
        case Kind::Waiting: m_Hold.kind = Kind::None; break;
        case Kind::Moving:
            m_Hold.kind = Kind::Landing;
            m_Hold.seconds = 0.0f;
            break;
        case Kind::Sizing:
            m_Hold.kind = Kind::Fitting;
            m_Hold.seconds = 0.0f;
            break;
        default: break;
    }
}

// The finger is the board's from here on: neither the scroll nor a button has it.
void RoomBoard::Take()
{
    for (Row& row : m_Rows)
    {
        for (Tile& tile : row.tiles)
        {
            for (DekiInput::InputCollider* hit : { tile.hit, tile.badgeHit })
            {
                if (hit)
                {
                    hit->CancelInput();
                }
            }
            for (const Part& part : tile.parts)
            {
                if (part.hit)
                {
                    part.hit->CancelInput();
                }
            }
        }
    }
    m_Faces->CancelInput();
    m_Hit->CancelInput();
    DekiInput::InputDispatch::ClaimGesture(this);
}

void RoomBoard::PickUp()
{
    Take();
    if (!m_Page.editing)
    {
        const Hold hold = m_Hold;
        const Item item = m_Items[static_cast<size_t>(hold.item)];
        const std::string key(item.thing >= 0 ? KeyOf(SpotOf(item)) : std::string_view());
        // The page shows anew, to be changed: with other places for its tiles
        m_Events.hold();
        const int same = m_Page.editing ? SameItem(item, key) : -1;
        if (same < 0)
        {
            DekiInput::InputDispatch::ReleaseGesture();
            return;
        }
        m_Hold = hold;
        m_Hold.item = same;
        DekiInput::InputDispatch::ClaimGesture(this);
        // Its place there can be out of sight. Else nothing moves under the
        // finger: the tile would come down in another place than it was let go
        ShowRowOf(m_Hold.item);
    }
    const Item& item = m_Items[static_cast<size_t>(m_Hold.item)];
    m_Hold.kind = Hold::Kind::Moving;
    m_Hold.from = item.size;
    m_PickedRoom = item.room >= 0 ? (*m_House)[item.room].name : std::string();
    m_Held.item = m_Hold.item;
    m_Held.faced = false;
    Pick(item.thing);
    if (m_Held.shape)
    {
        PlaceTile(m_Held, item);
        ShowTile(m_Held);
        ColourTile(m_Held);
        SetShown(ObjectOf(m_Held.picture), false);
        SetShown(ObjectOf(m_Held.shape), true);
    }
    EachTile(
        [this](Tile& tile, const Item& on)
        {
            if (IsHeld(on))
            {
                ShowTile(tile);
                ColourTile(tile);
            }
        });
    PlaceHeld({ m_Hold.now.x - m_Hold.on.x * m_Held.hit->width, m_Hold.now.y - m_Hold.on.y * m_Held.hit->height });
}

void RoomBoard::UpdateHold(float seconds)
{
    using Kind = Hold::Kind;
    switch (m_Hold.kind)
    {
        case Kind::Waiting:
            if (DekiInput::InputDispatch::IsGestureClaimed())
            {
                // It scrolls, or it is on a bar
                m_Hold.kind = Kind::None;
                break;
            }
            m_Hold.seconds += seconds;
            if (m_Hold.seconds >= (m_Page.editing ? kHoldEditing : kHoldSeconds))
            {
                PickUp();
            }
            break;
        case Kind::Moving: Carry(seconds); break;
        case Kind::Sizing: Pull(); break;
        case Kind::Landing: Land(seconds); break;
        case Kind::Fitting: Fit(seconds); break;
        default: break;
    }
}

void RoomBoard::PlaceHeld(Point middle)
{
    if (Deki::Object* o = ObjectOf(m_Held.shape))
    {
        o->SetWorldPosition(WholePixels(middle.x), WholePixels(middle.y));
    }
}

// The tile goes with the finger, and to the place the finger is over.
void RoomBoard::Carry(float seconds)
{
    const float px = OnePixel();
    const Item& item = m_Items[static_cast<size_t>(m_Hold.item)];
    if (const float width = TileGrid::Span(m_Grid.tileWidth, item.cell.wide) * px;
        std::fabs(m_Held.hit->width - width) > 0.5f * px)
    {
        PlaceTile(m_Held, item);
    }
    PlaceHeld({ m_Hold.now.x - m_Hold.on.x * m_Held.hit->width, m_Hold.now.y - m_Hold.on.y * m_Held.hit->height });

    const Deki::Object* window = m_Clip->GetOwner();
    const float top = window->GetWorldY() + m_WindowHeight * 0.5f;
    const float left = window->GetWorldX() - m_Clip->width * 0.5f;
    if (m_Grid.more)
    {
        const float at = m_Scroll->GetScrollPosition();
        const float by = kScrollSpeed * px * seconds;
        const bool above = m_Hold.now.y > top - kEdge * px;
        const bool below = m_Hold.now.y < top - m_WindowHeight + kEdge * px;
        if (above || below)
        {
            m_Scroll->ScrollTo(at + (below ? by : -by), false);
        }
    }

    const float right = (m_Hold.now.x - left) / px;
    const float down = (top - m_Hold.now.y + m_Scroll->GetScrollPosition()) / px;
    const int column = std::clamp(static_cast<int>(right / (m_Grid.tileWidth + kGap)), 0, m_Grid.columns - 1);
    const int row = std::max(0, static_cast<int>(down / (m_Grid.tileHeight + kGap)));
    if (row == m_Hold.row && column == m_Hold.column)
    {
        return;
    }
    // Only when the finger comes to another place: with tiles of several sizes
    // the ones that made room can come back under it, and would again
    const bool first = m_Hold.row < 0;
    m_Hold.row = row;
    m_Hold.column = column;
    const auto held = static_cast<size_t>(m_Hold.item);
    std::vector<Cell> cells;
    for (const Item& one : m_Items)
    {
        if (!one.IsNew())
        {
            cells.push_back(one.cell);
        }
    }
    const size_t to = PlaceAt(cells, held, row, column);
    // Where it was picked up it stays, though the page may have moved under it
    if (first || to == held)
    {
        return;
    }
    std::vector<Point> were = PlacesNow();
    const auto turn = [held, to](auto& list)
    {
        const auto at = list.begin();
        const auto from = static_cast<std::ptrdiff_t>(held);
        const auto goal = static_cast<std::ptrdiff_t>(to);
        from < goal ? std::rotate(at + from, at + from + 1, at + goal + 1)
                    : std::rotate(at + goal, at + from, at + from + 1);
    };
    turn(m_Items);
    turn(were);
    const auto placeOf = [held, to](int was)
    {
        const auto i = static_cast<size_t>(was);
        return static_cast<int>(i == held                          ? to
                                : held < to && i > held && i <= to ? i - 1
                                : to < held && i >= to && i < held ? i + 1
                                                                   : i);
    };
    for (Row& one : m_Rows)
    {
        for (Tile& tile : one.tiles)
        {
            tile.item = tile.item >= 0 ? placeOf(tile.item) : -1;
        }
    }
    m_Hold.item = m_Held.item = static_cast<int>(to);
    m_Hold.changed = true;
    Reflow(were);
}

// The frame goes with the finger; the tile in it already has the size it would
// get, and the others make room for that.
void RoomBoard::Pull()
{
    const float ppm = PixelsPerMeter();
    const auto pulled = [](float was, float by, float one)
    { return std::clamp(was + by, one * kPullLeast, TileGrid::Span(one, 2) + kPullPast); };
    m_Hold.frame = { pulled(m_Hold.was.x, (m_Hold.now.x - m_Hold.down.x) * ppm, m_Hold.placeWide - kGap),
                     pulled(m_Hold.was.y, (m_Hold.down.y - m_Hold.now.y) * ppm, m_Hold.placeTall - kGap) };
    PlacePull();
    // A little more than a third of a tile is enough
    const auto steps = [](float pixels, float one) { return static_cast<int>(std::lround(pixels / one * 1.3f)); };
    const int wide = steps((m_Hold.now.x - m_Hold.down.x) * ppm, m_Hold.placeWide);
    const int tall = steps((m_Hold.down.y - m_Hold.now.y) * ppm, m_Hold.placeTall);
    Item& item = m_Items[static_cast<size_t>(m_Hold.item)];
    const TileSize size = Pulled(m_Hold.from, wide, tall);
    if (size == item.size)
    {
        return;
    }
    const std::vector<Point> were = PlacesNow();
    item.size = size;
    m_Hold.changed = true;
    Reflow(were);
}

// Let go: the frame takes the size of the tile in it.
void RoomBoard::Fit(float seconds)
{
    const Point goal = SizeOf(m_Grid, m_Items[static_cast<size_t>(m_Hold.item)].cell);
    m_Hold.seconds += seconds;
    if (m_Hold.seconds > kLandMost || std::hypot(goal.x - m_Hold.frame.x, goal.y - m_Hold.frame.y) < 1.5f)
    {
        LetGo();
        return;
    }
    m_Hold.frame = { Approach(m_Hold.frame.x, goal.x, kLandRate, seconds),
                     Approach(m_Hold.frame.y, goal.y, kLandRate, seconds) };
    PlacePull();
}

// From the top left of the tile, wherever that is by now.
void RoomBoard::PlacePull()
{
    if (!m_Pull || !m_PullFrame || !m_PullGrip)
    {
        return;
    }
    const float px = OnePixel();
    const float width = std::round(m_Hold.frame.x) * px;
    const float height = std::round(m_Hold.frame.y) * px;
    m_PullFrame->width = width;
    m_PullFrame->height = height;
    m_PullGrip->SetLocalPosition(WholePixels(width * 0.5f - 16.0f * px), WholePixels(16.0f * px - height * 0.5f));
    const Item& item = m_Items[static_cast<size_t>(m_Hold.item)];
    const Point corner = CornerOf(m_Grid, item.cell);
    const Deki::Object* window = m_Clip->GetOwner();
    m_Pull->SetWorldPosition(
        WholePixels(window->GetWorldX() + (corner.x + item.off.x) * px + (width - m_Clip->width) * 0.5f),
        WholePixels(window->GetWorldY() + m_WindowHeight * 0.5f + m_Scroll->GetScrollPosition() -
                    (corner.y + item.off.y) * px - height * 0.5f));
}

// The tile of that one shows as it is now: held or not.
void RoomBoard::ShowItem(int item)
{
    EachTile(
        [this, item](Tile& tile, const Item&)
        {
            if (tile.item == item)
            {
                ShowTile(tile);
                ColourTile(tile);
            }
        });
}

Point RoomBoard::CornerOf(const TileGrid& grid, const Cell& cell)
{
    return { static_cast<float>(cell.column) * (grid.tileWidth + kGap),
             static_cast<float>(cell.row) * (grid.tileHeight + kGap) };
}

Point RoomBoard::SizeOf(const TileGrid& grid, const Cell& cell)
{
    return { TileGrid::Span(grid.tileWidth, cell.wide), TileGrid::Span(grid.tileHeight, cell.tall) };
}

// The middle of its place, in pixels from the top left of all the tiles.
Point RoomBoard::PlaceOf(const Item& item) const
{
    const Point corner = CornerOf(m_Grid, item.cell);
    const Point size = SizeOf(m_Grid, item.cell);
    return { corner.x + size.x * 0.5f, corner.y + size.y * 0.5f };
}

std::vector<Point> RoomBoard::PlacesNow() const
{
    std::vector<Point> out;
    for (const Item& item : m_Items)
    {
        const Point at = PlaceOf(item);
        out.push_back({ at.x + item.off.x, at.y + item.off.y });
    }
    return out;
}

void RoomBoard::Reflow(const std::vector<Point>& were)
{
    const TileGrid before = std::exchange(m_Grid, GridFor(SizesNow()));
    for (size_t i = 0; i < m_Items.size(); ++i)
    {
        Item& item = m_Items[i];
        if (IsSized(item))
        {
            // It grows from its top left, not from its middle
            const Point was = CornerOf(before, item.cell);
            item.cell = m_Grid.cells[i];
            const Point now = CornerOf(m_Grid, item.cell);
            item.off = { was.x + item.off.x - now.x, was.y + item.off.y - now.y };
            continue;
        }
        item.cell = m_Grid.cells[i];
        const Point at = PlaceOf(item);
        item.off = IsHeld(item) ? Point{} : Point{ were[i].x - at.x, were[i].y - at.y };
    }
    if (before.rows != m_Grid.rows || before.bands != m_Grid.bands || before.columns != m_Grid.columns ||
        before.tileHeight != m_Grid.tileHeight || before.more != m_Grid.more)
    {
        Lay(false, false);
        return;
    }
    for (Row& row : m_Rows)
    {
        if (row.slot->IsActive() && row.index >= 0)
        {
            FillRow(row.slot, row.index);
        }
    }
}

// True while any tile is on its way.
bool RoomBoard::Slide(float seconds)
{
    bool any = false;
    for (Item& item : m_Items)
    {
        for (float* off : { &item.off.x, &item.off.y })
        {
            if (*off != 0.0f)
            {
                any = true;
                *off = Approach(*off, 0.0f, kSlideRate, seconds);
                *off = std::fabs(*off) < 0.5f ? 0.0f : *off;
            }
        }
    }
    return any;
}

void RoomBoard::Land(float seconds)
{
    const float px = OnePixel();
    const Deki::Object* window = m_Clip->GetOwner();
    const Point place = PlaceOf(m_Items[static_cast<size_t>(m_Hold.item)]);
    const Point goal{ window->GetWorldX() - m_Clip->width * 0.5f + place.x * px,
                      window->GetWorldY() + m_WindowHeight * 0.5f + m_Scroll->GetScrollPosition() - place.y * px };
    m_Hold.seconds += seconds;
    Deki::Object* o = ObjectOf(m_Held.shape);
    if (!o || m_Hold.seconds > kLandMost || std::hypot(goal.x - o->GetWorldX(), goal.y - o->GetWorldY()) < 1.5f * px)
    {
        LetGo();
        return;
    }
    PlaceHeld(
        { Approach(o->GetWorldX(), goal.x, kLandRate, seconds), Approach(o->GetWorldY(), goal.y, kLandRate, seconds) });
}

void RoomBoard::LetGo()
{
    const bool changed = m_Hold.changed;
    const int held = m_Hold.item;
    if (m_Hold.kind == Hold::Kind::Sizing || m_Hold.kind == Hold::Kind::Fitting)
    {
        const Item& item = m_Items[static_cast<size_t>(held)];
        m_PickedRoom = item.room >= 0 ? (*m_House)[item.room].name : std::string();
        Pick(item.thing);
    }
    DropHold();
    ShowItem(held);
    if (!changed)
    {
        return;
    }
    std::vector<Placed> tiles;
    for (const Item& item : m_Items)
    {
        if (!item.IsNew())
        {
            tiles.push_back({ .room = item.room,
                              .key = std::string(item.thing >= 0 ? KeyOf(SpotOf(item)) : std::string_view()),
                              .size = item.size });
        }
    }
    m_Events.arrange(tiles);
}

// Nothing is held any more; what was moved stays as it shows.
void RoomBoard::DropHold()
{
    if (DekiInput::InputDispatch::IsGestureClaimedBy(this))
    {
        DekiInput::InputDispatch::ReleaseGesture();
    }
    m_Hold = {};
    m_Held.item = -1;
    if (m_Held.picture)
    {
        m_Held.picture->sprite = nullptr;
    }
    SetShown(ObjectOf(m_Held.shape), false);
    SetShown(m_Pull, false);
}

}
