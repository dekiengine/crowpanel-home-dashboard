#include "cards/RoomBoard.h"

#include "cards/Sizing.h"
#include "cards/TileLook.h"
#include "ScrollComponent.h"
#include "ScrollElement.h"
#include "common/CeramicComponent.h"
#include "common/Fingers.h"
#include "common/Scrolling.h"
#include "ha/Words.h"
#include "screen/TouchFeedback.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
// In pixels, on the screen the scene is laid out for (gen_scene.py)
constexpr float kScreenWidth = 1024.0f;
constexpr float kScreenHeight = 600.0f;
constexpr float kLeft = TileGrid::kLeft;
constexpr float kGap = TileGrid::kGap;
// Under the last row when there are more than fit: clear of the fade
constexpr float kPadding = 30.0f;
// Of the tiles' shadows below them (pageBelow in tools/gen_scene.py)
constexpr float kShadowRoom = 10.0f;
// One of the buttons for all, at the top right
constexpr float kAllWidth = 108.0f;
// How bright or how far open it is, at the top right
constexpr float kLevelWide = 16.0f;
constexpr float kLevelTall = 56.0f;
// A camera's picture: this far inside its tile, and dark under its name
constexpr float kPictureIn = 8.0f;
constexpr float kPictureRound = 11.0f;
constexpr int kPictureShade = 56;

// An even number of pixels, so its middle is on a whole one.
float Even(float pixels)
{
    return std::floor(pixels * 0.5f) * 2.0f;
}

// Where rooms without a floor are, in a home that has some
constexpr const char* kOtherFloor = "Other";


// While the home cannot be reached: how much of its colour a tile gives up, and
// how fast it does, a second
constexpr float kRestDims = 0.6f;
constexpr float kRestSpeed = 2.0f;

// Nothing to set on it but to run it: a tap anywhere does.
bool OnlyRuns(const Spot& spot)
{
    const std::string_view domain = DomainOf(spot.ids.front());
    return domain == "scene" || domain == "script" || domain == "button" || domain == "input_button";
}
}

void RoomBoard::Wire(const Parts& parts, const Sources& sources, TouchFeedback& touch, Events events)
{
    m_House = &sources.house;
    m_Setup = &sources.setup;
    m_Things = &sources.things;
    m_Art = &sources.art;
    m_Faces = &sources.faces;
    m_Touch = &touch;
    m_Events = std::move(events);

    m_Scroll = parts.Get<Deki2D::ScrollComponent>("Board scroll");
    m_Hit = parts.Get<DekiInput::InputCollider>("Board scroll");
    Deki::Object* clip = m_Scroll ? m_Scroll->GetOwner()->FindChildByName("Clip") : nullptr;
    m_Clip = clip ? clip->GetComponent<Deki2D::ClipComponent>() : nullptr;
    m_Element = In<Deki2D::ScrollElement>(clip, "Template");
    m_Veil = parts.Get<Deki2D::ShapeComponent>("Board veil dark");
    if (m_Scroll)
    {
        m_Scroll->SetOnBindItem([this](Deki::Object* slot, int32_t index) { FillRow(slot, index); });
    }
    for (int b = 0; b < kButtons; ++b)
    {
        const std::string name = std::format("Level {}", b);
        parts.Button(name, [this, b] { PressButton(b); });
        m_Buttons[b] = { .shape = parts.Get<Deki2D::ShapeComponent>(name),
                         .text = parts.Get<Deki2D::TextComponent>(name + " text") };
    }
    m_AllButtons = { ObjectOf(parts.HomeButton("Board all 1",
                                           [this]
                                           {
                                               if (m_Page.view == View::Lights)
                                               {
                                                   m_Events.lightsOff(m_Floors[m_Floor].rooms);
                                               }
                                               else
                                               {
                                                   m_Events.blinds(false);
                                               }
                                           })),
                     ObjectOf(parts.HomeButton("Board all 0", [this] { m_Events.blinds(true); })) };
    m_AllTexts = { parts.Get<Deki2D::TextComponent>("Board all 1 text"),
                   parts.Get<Deki2D::TextComponent>("Board all 0 text") };
    m_Back = ObjectOf(parts.Button("Board back", [this] { m_Events.back(); }));
    m_Crumb = parts.Get<Deki2D::ShapeComponent>("Board crumb");
    m_CrumbText = parts.Get<Deki2D::TextComponent>("Board crumb text");
    m_CrumbNext = parts.Find("Board crumb next");
    parts.Button("Board crumb", [this] { m_Events.back(); });
    m_Title = parts.Get<Deki2D::TextComponent>("Board title");
    m_Info = parts.Get<Deki2D::TextComponent>("Board info");
    m_Fades = { { { parts.Find("Fade low left"), parts.Find("Fade low right") },
                  { parts.Find("Fade left"), parts.Find("Fade right") } } };
    m_TopFades = { parts.Get<Deki2D::SpriteComponent>("Fade top left"),
                   parts.Get<Deki2D::SpriteComponent>("Fade top right") };
    m_Note = parts.Get<Deki2D::TextComponent>("Board note");
    m_Held = TileOf(parts.Find("Board held"));
    SetShown(ObjectOf(m_Held.shape), false);
    m_Pull = parts.Find("Board pull");
    m_PullFrame = parts.Get<Deki2D::ShapeComponent>("Board pull frame");
    m_PullGrip = parts.Find("Board pull grip");
    SetShown(m_Pull, false);
    FindFloors();
}

// The floors in the order their rooms come. Rooms with none, in a home that
// has some, are last, as "Other".
void RoomBoard::FindFloors()
{
    std::vector<int> other;
    for (int i = 0; i < m_House->Count(); ++i)
    {
        const std::string& name = (*m_House)[i].floor;
        if (name.empty())
        {
            other.push_back(i);
            continue;
        }
        auto floor = std::ranges::find(m_Floors, name, &Floor::name);
        if (floor == m_Floors.end())
        {
            floor = m_Floors.insert(m_Floors.end(), { .name = name });
        }
        floor->rooms.push_back(i);
    }
    if (!other.empty() || m_Floors.empty())
    {
        m_Floors.push_back({ .name = kOtherFloor, .rooms = std::move(other) });
    }
}

int RoomBoard::Floors() const
{
    return m_Used.size() < 2 ? 0 : static_cast<int>(m_Used.size());
}

void RoomBoard::FindUsed()
{
    using Kind = MenuPage::Kind;
    const View view = m_Page.view;
    const std::optional<Kind> kind = view == View::Lights    ? std::optional(Kind::Lights)
                                     : view == View::Heating ? std::optional(Kind::Heating)
                                     : view == View::Others  ? std::optional(Kind::Plugs)
                                                             : std::nullopt;
    m_Used.clear();
    for (size_t f = 0; (kind || view == View::Rooms) && f < m_Floors.size(); ++f)
    {
        if (!kind || HasIn(*m_Setup, *kind, m_Floors[f].rooms))
        {
            m_Used.push_back(static_cast<int>(f));
        }
    }
    if (!m_Used.empty() && !std::ranges::contains(m_Used, m_Floor))
    {
        m_Floor = m_Used.front();
    }
    if (m_FirstButton >= static_cast<int>(m_Used.size()))
    {
        m_FirstButton = 0;
    }
}

bool RoomBoard::Narrow() const
{
    return m_Page.narrow || m_Covered;
}

float RoomBoard::Width() const
{
    return TileGrid::WidthOf(Narrow());
}

void RoomBoard::SetCovered(bool covered)
{
    m_Moved = m_Moved || covered != m_Covered;
    m_Covered = covered;
}

float RoomBoard::Foot() const
{
    return TileGrid::FootOf(m_Page.low);
}

std::vector<Spot> RoomBoard::SpotsNow() const
{
    const std::vector<int>& rooms = m_Floors[m_Floor].rooms;
    switch (m_Page.view)
    {
        case View::Room: return InRoom(*m_Setup, m_Page.room);
        case View::Lights: return OfKind(*m_Setup, MenuPage::Kind::Lights, rooms);
        case View::Heating: return OfKind(*m_Setup, MenuPage::Kind::Heating, rooms);
        case View::Blinds: return OfKind(*m_Setup, MenuPage::Kind::Blinds, rooms);
        case View::Others: return OfKind(*m_Setup, MenuPage::Kind::Plugs, rooms);
        case View::Security: return OfKind(*m_Setup, MenuPage::Kind::Security, rooms);
        case View::Media: return OfKind(*m_Setup, MenuPage::Kind::Media, rooms);
        case View::Home:
        case View::Own: return OnPage(m_Page.own);
        default: break;
    }
    // What there is to switch in the rooms, on their tiles
    std::vector<Spot> spots;
    for (const int room : rooms)
    {
        for (Spot& spot : InRoom(*m_Setup, room))
        {
            const std::string_view domain = DomainOf(spot.ids.front());
            if (spot.ids.size() == 1 && (domain == "light" || domain == "cover" || domain == "climate" ||
                                         domain == "media_player" || Switches(domain)))
            {
                spots.push_back(std::move(spot));
            }
        }
    }
    return spots;
}

void RoomBoard::Reload()
{
    const std::string floor = m_Floors[m_Floor].name;
    m_Floors.clear();
    FindFloors();
    const auto same = std::ranges::find(m_Floors, floor, &Floor::name);
    m_Floor = same != m_Floors.end() ? static_cast<int>(same - m_Floors.begin()) : 0;
    m_WasPicked =
        m_Picked >= 0 && m_Picked < static_cast<int>(m_Spots.size()) ? m_Spots[m_Picked].ids.front() : std::string();
    m_Reloaded = true;
}

void RoomBoard::Show(const Page& page)
{
    DropHold();
    if (std::exchange(m_Reloaded, false) && page.view == m_Page.view && page.room == m_Page.room &&
        page.own.name == m_Page.own.name && page.editing == m_Page.editing && page.narrow == m_Page.narrow)
    {
        m_Page = page;
        FindUsed();
        m_Spots = SpotsNow();
        m_Picked = -1;
        m_Events.shows(m_Spots);
        Fill(false);
        ShowTop();
        const auto was = std::ranges::find_if(m_Spots, [this](const Spot& s) { return s.ids.front() == m_WasPicked; });
        Pick(was != m_Spots.end()                          ? static_cast<int>(was - m_Spots.begin())
             : m_Page.narrow && !m_Page.editing && Picks() ? 0
                                                           : -1);
        return;
    }
    // The same page, with its tiles moved or made larger, stays where it is
    Page moved = page;
    moved.own = m_Page.own;
    const bool same = m_Page == moved && page.own != m_Page.own && page.own.name == m_Page.own.name;
    // As it is, but to be changed now, or no longer
    const bool stays = page.title == m_Page.title && page.room == m_Page.room;
    if (!stays || !page.editing)
    {
        m_PickedRoom.clear();
    }
    m_Page = page;
    FindUsed();
    if (!same)
    {
        ShowFloor(m_Floor, !stays);
        return;
    }
    // Somebody let go of a tile: what they see is what it is to be already
    const auto before = Shows();
    const std::vector<Item> items = m_Items;
    m_Spots = SpotsNow();
    m_Events.shows(m_Spots);
    MakeItems();
    if (Shows() == before)
    {
        for (size_t i = 0; i < items.size(); ++i)
        {
            m_Items[i].cell = items[i].cell;
            m_Items[i].off = items[i].off;
        }
    }
    else
    {
        ShowNote();
        Lay(false);
    }
    Pick(m_Picked < static_cast<int>(m_Spots.size()) ? m_Picked : -1);
}

void RoomBoard::ShowFloor(int floor, bool fromTop)
{
    m_Floor = floor;
    m_Spots = SpotsNow();
    // None before these are in their places
    m_Picked = -1;
    m_Events.shows(m_Spots);
    Fill(fromTop);
    ShowTop();
    // Beside the tiles there is always something to show, when there is a tile:
    // the first that answers
    const auto first = std::ranges::find_if(*m_Things, [](const ThingState& t) { return t.known; });
    const int start = first != m_Things->end() ? static_cast<int>(first - m_Things->begin()) : 0;
    Pick(m_Page.narrow && !m_Page.editing && Picks() ? start : -1);
}

void RoomBoard::ShowNote()
{
    SetShown(ObjectOf(m_Note), m_Items.empty());
    SetText(m_Note, IsBoard() ? m_Page.editing ? "Nothing here yet. Tap Show more."
                                               : "Nothing here yet. Hold the menu, then tap Show more."
                    : m_Page.view == View::Room     ? "Everything in this room is hidden"
                    : m_House->Count() == 0         ? "No rooms yet. They come from the areas in Home Assistant."
                    : m_Page.view == View::Lights   ? "No lights on this floor"
                    : m_Page.view == View::Heating  ? "No heating or cooling on this floor"
                    : m_Page.view == View::Blinds   ? "No blinds yet"
                    : m_Page.view == View::Security ? "No locks, alarm or cameras yet"
                    : m_Page.view == View::Media    ? "Nothing that plays yet"
                                                    : "No plugs or fans on this floor");
}

std::vector<std::pair<std::string, TileSize>> RoomBoard::Shows() const
{
    std::vector<std::pair<std::string, TileSize>> out;
    for (const Item& item : m_Items)
    {
        out.emplace_back(item.thing >= 0  ? std::string(KeyOf(SpotOf(item)))
                         : item.room >= 0 ? std::to_string(item.room)
                                          : std::string(),
                         item.size);
    }
    return out;
}

void RoomBoard::Fill(bool fromTop)
{
    MakeItems();
    ShowNote();
    Lay(fromTop);
}

void RoomBoard::MakeItems()
{
    const View view = m_Page.view;
    m_Items.clear();
    if (view == View::Rooms)
    {
        for (const int room : m_Floors[m_Floor].rooms)
        {
            m_Items.push_back({ .room = room, .size = m_Setup->rooms[static_cast<size_t>(room)].size });
        }
    }
    for (size_t i = 0; view != View::Rooms && i < m_Spots.size(); ++i)
    {
        const bool sized = IsBoard() || view == View::Room;
        m_Items.push_back({ .thing = static_cast<int>(i), .size = sized ? m_Spots[i].size : TileSize::Small });
    }
    m_HasCameras = std::ranges::any_of(m_Spots, [](const Spot& s) { return DomainOf(s.ids.front()) == "camera"; });
    if (m_Page.editing && Fills())
    {
        m_Items.push_back({});
    }
    for (Item& item : m_Items)
    {
        // As it is: only what changes from here on fades
        item.shown = LitOf(item);
    }
}

std::vector<TileSize> RoomBoard::SizesNow() const
{
    std::vector<TileSize> sizes;
    std::ranges::transform(m_Items, std::back_inserter(sizes), &Item::size);
    return sizes;
}

TileGrid RoomBoard::GridFor(std::vector<TileSize> sizes) const
{
    const View view = m_Page.view;
    const bool home = view == View::Home;
    return TileGrid::Of({ .rooms = view == View::Rooms,
                          .home = home,
                          .bare = home && !m_Page.editing,
                          .own = IsBoard(),
                          .narrow = Narrow(),
                          .low = m_Page.low,
                          .underButtons = !home && (view != View::Rooms || Floors() > 0),
                          .sizes = std::move(sizes) });
}

// The tiles there are, each in its place.
void RoomBoard::Lay(bool fromTop, bool anew)
{
    if (!m_Scroll || !m_Clip || !m_Element || !m_Hit)
    {
        return;
    }
    if (m_Rows.empty())
    {
        MakeRows();
    }
    m_Grid = GridFor(SizesNow());
    for (size_t i = 0; i < m_Items.size(); ++i)
    {
        m_Items[i].cell = m_Grid.cells[i];
    }
    const float px = OnePixel();
    const float top = m_Grid.top;
    const float height = m_Grid.height;
    const float width = m_Grid.width;
    const bool more = m_Grid.more;
    const int rows = m_Grid.rows;

    // The window the rows scroll in, and what catches the drag
    const float gap = kGap * px;
    Deki::Object* board = m_Scroll->GetOwner();
    board->SetWorldPosition((kLeft + width * 0.5f - kScreenWidth * 0.5f) * px,
                            (kScreenHeight * 0.5f - (top + Foot()) * 0.5f) * px);
    m_Clip->width = m_Hit->width = m_Element->width = width * px;
    if (m_Veil)
    {
        // From the first tiles down, over the scenes too: not over what leads
        // to another page
        constexpr float kAbove = 4.0f;
        constexpr float kPast = 20.0f;
        Deki::Object* veil = m_Veil->GetOwner()->GetParent();
        m_Veil->height = (kScreenHeight - top + kAbove + kPast) * px;
        veil->SetWorldPosition(veil->GetWorldTransform().x, (kAbove - kPast - top) * 0.5f * px);
    }
    m_WindowHeight = m_Hit->height = height * px;
    // Where nothing goes on below, the last tiles' shadows show
    m_Clip->height = m_WindowHeight + (more ? 0.0f : 2.0f * kShadowRoom * px);
    m_Element->height = TileGrid::Span(m_Grid.tileHeight, m_Grid.bands) * px;
    const int bands = (rows + m_Grid.bands - 1) / m_Grid.bands;
    // The scroll's last row can be half empty
    const float missing = static_cast<float>(bands * m_Grid.bands - rows) * (m_Grid.tileHeight + kGap) * px;
    // The rows begin at the top of what shows, which is so much higher then
    m_Scroll->paddingTop = more ? 0.0f : kShadowRoom * px;
    m_Scroll->paddingBottom = (more ? kPadding * px : 0.0f) - missing;
    m_Scroll->itemSpacing = gap;
    // What fits stays put
    m_Scroll->enableBounce = more;
    for (int foot = 0; foot < 2; ++foot)
    {
        const bool here = more && (foot == 0) == m_Page.low;
        SetShown(m_Fades[foot][0], here);
        SetShown(m_Fades[foot][1], here && !Narrow());
    }
    // Anew: the rows' height, and with it how many rows it needs, changed
    const float at = m_Scroll->GetScrollPosition();
    m_Scroll->EnsureChildObjects(board);
    const auto forget = [this](auto which)
    {
        for (Row& row : m_Rows)
        {
            for (Tile& tile : row.tiles)
            {
                tile.item = which(row) ? -1 : tile.item;
            }
        }
    };
    if (anew)
    {
        forget([](const Row&) { return true; });
    }
    m_Scroll->SetItemCount(bands);
    forget([](const Row& row) { return !row.slot->IsActive(); });
    m_Scroll->ScrollTo(fromTop ? 0.0f : at, false);
}

// What the page is, with a way back out of a room; or the floors.
void RoomBoard::ShowTop()
{
    const float px = OnePixel();
    const bool inside = m_Page.view == View::Room;
    const bool lights = m_Page.view == View::Lights;
    const bool blinds = m_Page.view == View::Blinds;
    const int all = m_Page.editing || m_Spots.empty() ? 0 : lights ? 1 : blinds ? 2 : 0;
    const float room = Width() - static_cast<float>(all) * kAllWidth;
    SetText(m_AllTexts[0], lights ? "All off" : "Close all");
    for (int b = 0; b < 2; ++b)
    {
        SetShown(m_AllButtons[b], b < all);
        if (Deki::Object* o = m_AllButtons[b])
        {
            const float x = kLeft + Width() - (static_cast<float>(b) + 0.5f) * kAllWidth;
            o->SetWorldPosition((x - kScreenWidth * 0.5f) * px, o->GetWorldY());
        }
    }

    SetShown(m_Back, inside);
    SetShown(ObjectOf(m_Info), inside);
    SetShown(ObjectOf(m_Title), Floors() == 0 && m_Page.view != View::Rooms && m_Page.view != View::Home);
    ShowRoomInfo();
    const float from = ShowCrumb(inside);
    if (m_Title)
    {
        const float info = inside && m_Info ? static_cast<float>(m_Info->GetTextWidth()) + 24.0f : 0.0f;
        m_Title->width = std::floor(room - from - info) * px;
        Deki::Object* o = m_Title->GetOwner();
        o->SetWorldPosition((kLeft + from - kScreenWidth * 0.5f) * px + m_Title->width * 0.5f, o->GetWorldY());
        SetTextFit(m_Title, m_Page.title);
    }
    ShowFloors(room);
}

// As plain words, each as wide as it is, from the tiles' left edge on.
float RoomBoard::ShowCrumb(bool shown)
{
    SetShown(ObjectOf(m_Crumb), shown);
    SetShown(m_CrumbNext, shown);
    // After the arrow back
    constexpr float kFrom = 52.0f;
    if (!shown || !m_Crumb || !m_CrumbText || !m_CrumbNext)
    {
        return shown ? kFrom : 4.0f;
    }
    // Either side of the name, for the finger; and the mark after it
    constexpr float kSide = 8.0f;
    constexpr float kMost = 150.0f;
    constexpr float kNext = 24.0f;
    const float px = OnePixel();
    m_CrumbText->width = kMost * px;
    SetTextFit(m_CrumbText, m_Page.from);
    const float width = Even(static_cast<float>(m_CrumbText->GetTextWidth()) + 1.0f) + 2.0f * kSide;
    const auto put = [px](Deki::Object* o, float middle)
    { o->SetWorldPosition((kLeft + middle - kScreenWidth * 0.5f) * px, o->GetWorldY()); };
    Deki::Object* o = m_Crumb->GetOwner();
    put(o, kFrom - kSide + width * 0.5f);
    m_Touch->SetSize(m_Crumb, width * px, m_Crumb->height);
    if (auto* hit = o->GetComponent<DekiInput::InputCollider>())
    {
        hit->width = width * px;
    }
    const float after = kFrom + width - 2.0f * kSide;
    put(m_CrumbNext, after + kNext * 0.5f);
    return after + kNext;
}

void RoomBoard::ShowFloors(float room)
{
    const float px = OnePixel();
    // Either side of the name, for the finger
    constexpr float kSide = 13.0f;
    const int floors = Floors();
    const int used = std::min(floors, kButtons);
    const float most = used == 0 ? 0.0f : std::floor((room + 2.0f * kSide) / static_cast<float>(used)) - 2.0f * kSide;
    float left = kLeft + 4.0f - kSide;
    for (int b = 0; b < kButtons; ++b)
    {
        const Button& button = m_Buttons[b];
        Deki::Object* o = ObjectOf(button.shape);
        SetShown(o, b < used);
        if (b >= used || !o || !button.text)
        {
            continue;
        }
        // With more floors than buttons the last one goes on to the next
        const bool more = floors > kButtons && b == kButtons - 1;
        const int at = m_FirstButton + b;
        const int floor = at < floors ? m_Used[at] : -1;
        button.text->width = most * px;
        SetTextFit(button.text, more ? std::string("More") : floor >= 0 ? m_Floors[floor].name : std::string("-"));
        const float width = Even(static_cast<float>(button.text->GetTextWidth()) + 1.0f) + 2.0f * kSide;
        o->SetWorldPosition((left + width * 0.5f - kScreenWidth * 0.5f) * px, o->GetWorldY());
        left += width;
        m_Touch->SetSize(button.shape, width * px, button.shape->height);
        if (auto* hit = o->GetComponent<DekiInput::InputCollider>())
        {
            hit->width = width * px;
        }
        button.text->SetColor(!more && floor == m_Floor ? kText : kDim);
    }
}

void RoomBoard::ShowRoomInfo()
{
    if (m_Page.view != View::Room || !m_Info)
    {
        return;
    }
    const House::Room& r = (*m_House)[m_Page.room];
    std::string info = r.now ? Degrees(*r.now) : std::string();
    if (r.humidity)
    {
        info += std::format("{}{:.0f}% humidity", info.empty() ? "" : "  ·  ", *r.humidity);
    }
    SetText(m_Info, info);
    Deki::Object* o = m_Info->GetOwner();
    o->SetWorldPosition((kLeft + Width() - 4.0f - kScreenWidth * 0.5f) * OnePixel() - m_Info->width * 0.5f,
                        o->GetWorldY());
}

void RoomBoard::PressButton(int button)
{
    const int floors = Floors();
    if (floors > kButtons && button == kButtons - 1)
    {
        m_FirstButton += kButtons - 1;
        if (m_FirstButton >= floors)
        {
            m_FirstButton = 0;
        }
        ShowTop();
        return;
    }
    const int at = m_FirstButton + button;
    if (at < floors && m_Used[at] != m_Floor)
    {
        ShowFloor(m_Used[at]);
    }
}

void RoomBoard::Pick(int tile)
{
    m_Picked = tile;
    EachTile([this](Tile& t, const Item&) { ColourTile(t); });
    m_Events.picked(tile);
}

void RoomBoard::PickDevice(std::string_view id)
{
    // Not the lights of the room as one, which begin with one of them
    const auto here = std::ranges::find_if(
        m_Items, [&](const Item& item)
        { return item.thing >= 0 && SpotOf(item).ids.size() == 1 && SpotOf(item).ids.front() == id; });
    if (here == m_Items.end())
    {
        return;
    }
    ShowRowOf(static_cast<int>(here - m_Items.begin()));
    Pick(here->thing);
}

RoomBoard::Tile RoomBoard::TileOf(Deki::Object* o)
{
    Tile tile;
    Deki::Object* badge = o ? o->FindChildByName("Badge") : nullptr;
    if (badge)
    {
        tile.shape = o->GetComponent<Deki2D::ShapeComponent>();
        tile.ceramic = o->GetComponent<CeramicComponent>();
        tile.hit = o->GetComponent<DekiInput::InputCollider>();
        tile.badge = badge->GetComponent<Deki2D::ShapeComponent>();
        tile.badgeHit = badge->GetComponent<DekiInput::InputCollider>();
        tile.icon = In<Deki2D::SpriteComponent>(badge, "Icon");
        tile.picture = In<Deki2D::SpriteComponent>(o, "Picture");
        tile.live = o->FindChildByName("Live");
        tile.level = In<Deki2D::ShapeComponent>(o, "Level");
        tile.levelNow = In<Deki2D::ShapeComponent>(ObjectOf(tile.level), "Level now");
        tile.grip = In<Deki2D::SpriteComponent>(o, "Grip");
        tile.frame = In<Deki2D::ShapeComponent>(o, "Frame");
        tile.corner = In<Deki2D::TextComponent>(o, "Corner");
        tile.name = In<Deki2D::TextComponent>(o, "Name");
        tile.state = In<Deki2D::TextComponent>(o, "State");
        for (size_t p = 0; p < tile.parts.size(); ++p)
        {
            if (Deki::Object* part = o->FindChildByName(std::format("Part {}", p)))
            {
                tile.parts[p] = { .shape = part->GetComponent<Deki2D::ShapeComponent>(),
                                  .hit = part->GetComponent<DekiInput::InputCollider>(),
                                  .icon = In<Deki2D::SpriteComponent>(part, "Part icon"),
                                  .name = In<Deki2D::TextComponent>(part, "Part name"),
                                  .says = In<Deki2D::TextComponent>(part, "Part says") };
            }
        }
    }
    return tile;
}

// All rows a page can need, made with the first page: made with the page that
// needs them, they kept a finger waiting for half a second.
void RoomBoard::MakeRows()
{
    // Three rows and a part of a fourth is the most that shows
    m_Element->height = kScreenHeight / 3.5f * OnePixel();
    m_Clip->height = kScreenHeight * OnePixel();
    m_Scroll->EnsureChildObjects(m_Scroll->GetOwner());
    const std::vector<Deki::Object*> slots = m_Clip->GetOwner()->GetChildren();
    for (Deki::Object* slot : slots)
    {
        if (slot->GetName().starts_with("Slot"))
        {
            RowOf(slot);
        }
    }
}

// The row in `slot`, found and wired the first time it is asked for.
size_t RoomBoard::RowOf(Deki::Object* slot)
{
    const auto known = std::ranges::find(m_Rows, slot, &Row::slot);
    if (known != m_Rows.end())
    {
        return static_cast<size_t>(known - m_Rows.begin());
    }
    DressNew(slot);
    const size_t r = m_Rows.size();
    Row row{ .slot = slot, .body = slot->FindChildByName("Row body") };
    for (int t = 0; t < kTiles; ++t)
    {
        Deki::Object* o = row.body ? row.body->FindChildByName(std::format("Tile {}", t)) : nullptr;
        Deki::Object* badge = o ? o->FindChildByName("Badge") : nullptr;
        if (!badge)
        {
            continue;
        }
        Tile& tile = row.tiles[t];
        tile = TileOf(o);
        const auto press = [this, r, t](bool onBadge)
        {
            if (const Tile& pressed = m_Rows[r].tiles[t]; pressed.item >= 0)
            {
                // A copy: the press can change the list
                Press(Item(ItemOn(pressed)), onBadge);
            }
        };
        if (auto* button = o->GetComponent<Deki2D::ButtonComponent>())
        {
            button->AddOnClickCallback([press] { press(false); });
            m_Touch->AddPress(button, tile.shape);
        }
        if (auto* button = badge->GetComponent<Deki2D::ButtonComponent>())
        {
            button->AddOnClickCallback([press] { press(true); });
            m_Touch->AddPress(button, tile.badge);
        }
        for (size_t p = 0; p < tile.parts.size(); ++p)
        {
            Deki::Object* part = ObjectOf(tile.parts[p].shape);
            if (auto* button = part ? part->GetComponent<Deki2D::ButtonComponent>() : nullptr)
            {
                button->AddOnClickCallback(
                    [this, r, t, p]
                    {
                        // A copy: the press can change the list
                        const Tile pressed = m_Rows[r].tiles[t];
                        PressPart(pressed, pressed.parts[p]);
                    });
                m_Touch->AddPress(button, tile.parts[p].shape);
            }
        }
    }
    m_Rows.push_back(std::move(row));
    return r;
}

// The scroll gives `slot` the tiles of row `index`.
void RoomBoard::FillRow(Deki::Object* slot, int index)
{
    Row& row = m_Rows[RowOf(slot)];
    row.index = index;
    const auto isHere = [&](int item)
    {
        return item >= 0 && item < static_cast<int>(m_Items.size()) &&
               m_Items[static_cast<size_t>(item)].cell.row / m_Grid.bands == index;
    };
    // One that is on this row already keeps its tile: nothing on it is written
    // anew when the others make room
    std::array<int, kTiles> had{};
    std::ranges::transform(row.tiles, had.begin(), &Tile::item);
    for (Tile& tile : row.tiles)
    {
        tile.item = isHere(tile.item) ? tile.item : -1;
    }
    for (int i = 0; i < static_cast<int>(m_Items.size()); ++i)
    {
        const auto free = std::ranges::find(row.tiles, -1, &Tile::item);
        if (isHere(i) && !std::ranges::contains(row.tiles, i, &Tile::item) && free != row.tiles.end())
        {
            free->item = i;
        }
    }
    for (size_t t = 0; t < row.tiles.size(); ++t)
    {
        Tile& tile = row.tiles[t];
        if (tile.item != had[t] || tile.item < 0)
        {
            tile.faced = false;
            m_Faces->Leave(ObjectOf(tile.shape));
        }
        SetShown(ObjectOf(tile.shape), tile.item >= 0);
        if (tile.item < 0)
        {
            continue;
        }
        PlaceTile(tile, ItemOn(tile));
        ShowTile(tile);
        ColourTile(tile);
    }
}

// The tile in its place on the row, and its parts in its corners.
void RoomBoard::PlaceTile(Tile& tile, const Item& item)
{
    if (!tile.shape || !tile.badge || !tile.corner || !tile.name || !tile.state)
    {
        return;
    }
    const float px = OnePixel();
    const Cell& cell = item.cell;
    const TileGrid& grid = m_Grid;
    const float width = TileGrid::Span(grid.tileWidth, cell.wide) * px;
    const float height = TileGrid::Span(grid.tileHeight, cell.tall) * px;
    PutTile(tile, item);
    m_Touch->SetSize(tile.shape, width, height);
    tile.hit->width = width;
    tile.hit->height = height;
    if (tile.picture)
    {
        tile.picture->width = width - 2.0f * kPictureIn * px;
        tile.picture->height = height - 2.0f * kPictureIn * px;
    }
    if (tile.frame)
    {
        tile.frame->width = width;
        tile.frame->height = height;
    }

    const float left = -width * 0.5f;
    const float top = height * 0.5f;
    // Its name is on the dark foot of its picture, and over it why there is none
    const bool camera = IsCamera(item);
    const bool room = item.thing < 0 && !item.IsNew();
    // The pencil of a room is where its warmth is: its name is at the left
    tile.badge->GetOwner()->SetLocalPosition(WholePixels(room ? -left - 40.0f * px : left + 40.0f * px),
                                             WholePixels(top - 40.0f * px));
    const auto place = [px](Deki2D::TextComponent* text, float from, float to, float at)
    {
        text->width = to - from;
        text->GetOwner()->SetLocalPosition(WholePixels((from + to) * 0.5f), at);
    };
    if (tile.live)
    {
        tile.live->SetLocalPosition(WholePixels(left + 28.0f * px), WholePixels(top - 28.0f * px));
    }
    if (tile.grip)
    {
        tile.grip->GetOwner()->SetLocalPosition(WholePixels(-left - 16.0f * px), WholePixels(-top + 16.0f * px));
    }
    place(tile.corner, left + 72.0f * px, -left - 18.0f * px, top - (room ? 30.0f : 40.0f) * px);
    if (tile.level)
    {
        tile.level->GetOwner()->SetLocalPosition(WholePixels(-left - 22.0f * px),
                                                 top - (12.0f + kLevelTall * 0.5f) * px);
    }
    const float right = -left - 12.0f * px;
    if (room)
    {
        place(tile.name, left + 18.0f * px, -left - 80.0f * px, top - 30.0f * px);
        place(tile.state, left + 18.0f * px, -left - 80.0f * px, top - 53.0f * px);
        return;
    }
    // Clear of the lock at the front door
    place(tile.name, left + (camera ? 26.0f : 18.0f) * px, right - (camera ? 76.0f : 0.0f) * px,
          -top + (camera ? 32.0f : 45.0f) * px);
    place(tile.state, left + (camera ? 26.0f : 18.0f) * px, right, -top + (camera ? 57.0f : 23.0f) * px);
}

void RoomBoard::PutTile(Tile& tile, const Item& item)
{
    const float px = OnePixel();
    const Cell& cell = item.cell;
    const TileGrid& grid = m_Grid;
    const float width = TileGrid::Span(grid.tileWidth, cell.wide) * px;
    const float height = TileGrid::Span(grid.tileHeight, cell.tall) * px;
    const float x = (static_cast<float>(cell.column) * (grid.tileWidth + kGap) + item.off.x) * px;
    const float y = (static_cast<float>(cell.row % grid.bands) * (grid.tileHeight + kGap) + item.off.y) * px;
    // A wave from the top left: a tile's turn is how far right and down it is
    const float lift = static_cast<float>(m_Settle.LiftOf(cell.column + cell.row)) * px;
    tile.shape->GetOwner()->SetLocalPosition(x + (width - TileGrid::Span(grid.tileWidth, grid.columns) * px) * 0.5f,
                                             (TileGrid::Span(grid.tileHeight, grid.bands) * px - height) * 0.5f - y -
                                                 lift);
    if (tile.ceramic)
    {
        tile.ceramic->SetLift(lift);
    }
}

// A tap goes to what the tile is of, and its round button switches it.
void RoomBoard::Press(const Item& item, bool badge)
{
    if (m_Page.editing)
    {
        if (Fills() && item.thing >= 0)
        {
            Pick(item.thing);
            return;
        }
        const std::string floor = Floors() > 0 ? m_Floors[m_Floor].name : std::string();
        m_Events.edit({ .view = m_Page.view,
                        .room = item.thing >= 0 ? SpotOf(item).roomAt : item.room,
                        .device = item.thing >= 0 ? SpotOf(item).ids.front() : std::string(),
                        .floor = floor == kOtherFloor ? std::string() : floor });
        return;
    }
    if (item.thing < 0)
    {
        badge && (*m_House)[item.room].hasLight ? m_Events.light(item.room) : m_Events.enter(item.room, {});
        return;
    }
    if ((badge || OnlyRuns(SpotOf(item))) && (*m_Things)[static_cast<size_t>(item.thing)].taps)
    {
        m_Events.tap(item.thing);
        return;
    }
    if (IsBoard() && IsCamera(item))
    {
        m_Events.watch(item.thing);
        return;
    }
    if (const std::string& id = SpotOf(item).ids.front(); IsOurs(id) && id != kEnergyToday)
    {
        if (id == kClockTile)
        {
            m_Events.weather();
        }
        return;
    }
    Pick(item.thing);
}

TileLook RoomBoard::LookOf(const Item& item) const
{
    if (item.IsNew())
    {
        return LookOfNew();
    }
    const ThingState* thing = item.thing >= 0 ? &(*m_Things)[static_cast<size_t>(item.thing)] : nullptr;
    const House::Room* room = thing ? nullptr : &(*m_House)[item.room];
    TileLook look = thing ? Home::LookOf(*thing) : Home::LookOf(*room);
    if (m_Rests && (thing ? !thing->known : room->hasLight && !room->lightKnown))
    {
        // Nobody can answer now: the line at the top says so for all of them
        look.says.clear();
    }
    return look;
}

float RoomBoard::LitOf(const Item& item) const
{
    return item.thing >= 0  ? Home::LitOf((*m_Things)[static_cast<size_t>(item.thing)])
           : item.room >= 0 ? Home::LitOf((*m_House)[item.room])
                            : 0.0f;
}

void RoomBoard::ShowTile(Tile& tile)
{
    const Item& item = ItemOn(tile);
    SetShown(ObjectOf(tile.grip), m_Page.editing && !item.IsNew() && !IsHeld(item) && !IsSized(item));
    if (IsHeld(item) && &tile != &m_Held)
    {
        // Its place is empty: it is under the finger
        for (Deki2D::TextComponent* text : { tile.name, tile.corner, tile.state })
        {
            SetText(text, "");
        }
        SetShown(ObjectOf(tile.level), false);
        SetShown(ObjectOf(tile.levelNow), false);
        SetShown(ObjectOf(tile.badge), false);
        for (const Part& part : tile.parts)
        {
            SetShown(ObjectOf(part.shape), false);
        }
        return;
    }
    const TileLook look = LookOf(item);
    SetTextFit(tile.name, look.name);
    SetText(tile.corner, look.corner);
    ShowLevel(tile, item.thing < 0 || tile.faced || IsCamera(item) || !look.corner.empty() ? std::nullopt : look.level);
    for (Deki2D::TextComponent* text : { tile.name, tile.corner, tile.state })
    {
        SetShown(ObjectOf(text), !tile.faced);
    }
    const bool pencil = m_Page.editing && !item.IsNew();
    m_Art->Put(tile.icon, pencil ? "pencil" : look.icon);
    // ShowPictures has the rest of a camera's
    if (!IsCamera(item))
    {
        const bool room = item.thing < 0 && !item.IsNew();
        SetTextFit(tile.state, look.says);
        if (room)
        {
            SetShown(ObjectOf(tile.corner), !m_Page.editing);
            SetShown(ObjectOf(tile.badge), m_Page.editing);
        }
        else
        {
            SetShown(ObjectOf(tile.badge), !tile.faced || m_Page.editing);
        }
    }
    FillPlain(tile, item, look);
    ShowParts(tile);
}

// What is scrolled off above fades out, as it does below.
void RoomBoard::ShowTopFade()
{
    if (!m_Scroll)
    {
        return;
    }
    constexpr float kFull = 24.0f;
    const float past = m_Grid.more ? m_Scroll->GetScrollPosition() / OnePixel() : 0.0f;
    const auto alpha = static_cast<uint8_t>(std::clamp(past / kFull, 0.0f, 1.0f) * 255.0f);
    for (size_t i = 0; i < m_TopFades.size(); ++i)
    {
        Deki2D::SpriteComponent* fade = m_TopFades[i];
        if (!fade)
        {
            continue;
        }
        const bool here = alpha > 0 && (i == 0 || !Narrow());
        SetShown(fade->GetOwner(), here);
        if (here)
        {
            fade->tintColor.a = alpha;
            Deki::Object* o = fade->GetOwner();
            o->SetLocalPosition(o->GetX(), (kScreenHeight * 0.5f - m_Grid.top - 21.0f) * OnePixel());
        }
    }
}

void RoomBoard::ShowLevel(Tile& tile, std::optional<float> level)
{
    SetShown(ObjectOf(tile.level), level.has_value());
    SetShown(ObjectOf(tile.levelNow), level && *level > 0.0f);
    if (!level || !tile.level || !tile.levelNow)
    {
        return;
    }
    const float px = OnePixel();
    const float tall = std::lerp(kLevelWide, kLevelTall, std::clamp(*level, 0.0f, 1.0f));
    tile.levelNow->height = WholePixels(tall * px);
    tile.levelNow->GetOwner()->SetLocalPosition(0.0f, -(kLevelTall * px - tile.levelNow->height) * 0.5f);
}

void RoomBoard::Rest(bool rests)
{
    if (m_Rests != rests)
    {
        m_Rests = rests;
        for (Deki2D::TextComponent* text : m_AllTexts)
        {
            if (text)
            {
                text->SetColor(rests ? kDim : kAccent);
            }
        }
        EachTile([this](Tile& tile, const Item&) { ShowTile(tile); });
    }
}

void RoomBoard::RefreshThings()
{
    EachTile(
        [this](Tile& tile, const Item& item)
        {
            if (item.thing >= 0)
            {
                ShowTile(tile);
            }
            else
            {
                ShowParts(tile);
            }
            ColourTile(tile);
        });
}

void RoomBoard::Recolour()
{
    EachTile([this](Tile& tile, const Item&) { ColourTile(tile); });
}

void RoomBoard::ShowStatus(int room)
{
    EachTile(
        [this, room](Tile& tile, const Item& item)
        {
            if (item.room == room)
            {
                ShowTile(tile);
                ColourTile(tile);
            }
        });
    if (room == m_Page.room)
    {
        ShowRoomInfo();
    }
}

// What is in the room, as many as there is room for.
void RoomBoard::FillPlain(Tile& tile, const Item& item, const TileLook& look)
{
    if (!tile.hit || !tile.name || !tile.state || !tile.badge || !tile.corner)
    {
        return;
    }
    const float px = OnePixel();
    const float width = tile.hit->width / px;
    const float height = tile.hit->height / px;
    const bool room = item.thing < 0 && !item.IsNew();
    const bool plain = !tile.faced && !room && !IsCamera(item);
    const ThingState* thing = item.thing >= 0 ? &(*m_Things)[static_cast<size_t>(item.thing)] : nullptr;
    const bool measures = thing && thing->known && !thing->taps && !look.says.empty() &&
                          (std::isdigit(static_cast<unsigned char>(look.says.front())) != 0 || look.says[0] == '-');
    // As small as it was where something else fills the tile
    const PlainFill fill = plain ? PlainFill::Of(width, height, measures, look.says.empty()) : PlainFill{};
    // The pencil has one place on all of them
    const bool pencil = !plain || (m_Page.editing && !item.IsNew());
    const float badge = pencil ? PlainFill{}.badge : fill.badge;
    m_Touch->SetSize(tile.badge, badge * px, badge * px);
    // Without a button round it, it is larger
    const bool bare = thing && !thing->taps;
    SetIcon(tile.icon, pencil || badge < 60.0f ? 28.0f : bare ? 56.0f : badge * 0.5f);
    if (tile.badgeHit)
    {
        tile.badgeHit->width = tile.badgeHit->height = (badge + 16.0f) * px;
    }
    SetLetters(tile.name, fill.name);
    SetLetters(tile.state, fill.says);
    const Deki2D::TextAlign align = fill.middle ? Deki2D::TextAlign::Center : Deki2D::TextAlign::Left;
    tile.name->SetAlign(align);
    tile.state->SetAlign(align);
    if (!plain)
    {
        return;
    }
    const auto x = [&](float at) { return WholePixels((at - width * 0.5f) * px); };
    const auto y = [&](float at) { return WholePixels((height * 0.5f - at) * px); };
    tile.badge->GetOwner()->SetLocalPosition(x(pencil ? PlainFill{}.badgeX : fill.badgeX),
                                             y(pencil ? PlainFill{}.badgeY : fill.badgeY));
    const float wide = std::floor((fill.right - fill.left) * 0.5f) * 2.0f;
    tile.name->width = tile.state->width = wide * px;
    tile.name->GetOwner()->SetLocalPosition(x(fill.left + wide * 0.5f), y(fill.nameY));
    tile.state->GetOwner()->SetLocalPosition(x(fill.left + wide * 0.5f), y(fill.saysY));
}

void RoomBoard::ShowParts(Tile& tile)
{
    const Item& item = ItemOn(tile);
    std::vector<int> things;
    for (size_t i = 0; item.thing < 0 && !item.IsNew() && i < m_Spots.size() && i < m_Things->size(); ++i)
    {
        if (m_Spots[i].roomAt == item.room)
        {
            things.push_back(static_cast<int>(i));
        }
    }
    if (!tile.hit)
    {
        return;
    }
    // Under the name of the room, and under how it is where it says something
    const float px = OnePixel();
    const float width = tile.hit->width / px;
    const float height = tile.hit->height / px;
    const bool told = tile.state && !tile.state->GetText().empty();
    // While the page is changed the pencil has its place there
    const float top = told || m_Page.editing ? 68.0f : 48.0f;
    constexpr float kSide = 16.0f;
    const PartGrid grid = PartGrid::Of(width - 2.0f * kSide, height - top - 12.0f, static_cast<int>(things.size()));
    const auto fit = static_cast<size_t>(grid.shown);
    int letters = grid.NamePixels();
    for (size_t p = 0; p < tile.parts.size(); ++p)
    {
        Part& part = tile.parts[p];
        const bool shown = p < fit;
        SetShown(ObjectOf(part.shape), shown);
        if (!shown || !part.icon)
        {
            continue;
        }
        const bool more = things.size() > fit && p + 1 == fit;
        part.thing = more ? -1 : things[p];
        const ThingState* thing = more ? nullptr : &(*m_Things)[static_cast<size_t>(part.thing)];
        m_Art->Put(part.icon, thing ? thing->icon : std::string_view("dots"));
        SetTextFit(part.name, thing ? thing->name : std::format("{} more", things.size() - p));
        SetShown(ObjectOf(part.name), grid.names);
        SetShown(ObjectOf(part.says), grid.says);
        if (grid.says)
        {
            // The first of what it says: there is no room for all
            const std::string_view says = thing && thing->known ? std::string_view(thing->says) : std::string_view();
            // The name of a song would slide by, all the time
            const bool plays = thing && thing->on && thing->icon == "pause";
            SetTextFit(part.says, plays                             ? std::string_view("Playing")
                                  : thing && !thing->corner.empty() ? std::string_view(thing->corner)
                                                                    : says.substr(0, says.find(" · ")));
        }
        const PartGrid::Spot spot = grid.SpotOf(static_cast<int>(p));
        Deki::Object* o = part.shape->GetOwner();
        o->SetLocalPosition(WholePixels((kSide + spot.x - width * 0.5f) * px),
                            WholePixels((height * 0.5f - top - spot.y) * px));
        m_Touch->SetSize(part.shape, grid.side * px, grid.side * px);
        SetIcon(part.icon, grid.side * 0.5f);
        if (part.hit)
        {
            part.hit->width = std::min(grid.side + 16.0f, grid.cellWide) * px;
            part.hit->height =
                (grid.beside || !grid.names ? std::min(grid.side + 16.0f, grid.cellTall) : grid.side + 24.0f) * px;
        }
        const auto put = [&](Deki2D::TextComponent* text, float y)
        {
            if (text)
            {
                text->SetAlign(grid.beside ? Deki2D::TextAlign::Left : Deki2D::TextAlign::Center);
                const float wide = std::floor((spot.right - spot.left) * 0.5f) * 2.0f;
                text->width = wide * px;
                text->GetOwner()->SetLocalPosition(WholePixels((spot.left + wide * 0.5f - spot.x) * px),
                                                   WholePixels((spot.y - y) * px));
            }
        };
        put(part.name, grid.beside && more ? spot.y : spot.name);
        // A long name in smaller letters, before it has to slide
        if (part.name && (part.fitted != part.name->GetText() || part.room != spot.right - spot.left ||
                          part.letters != grid.NamePixels()))
        {
            part.fitted = part.name->GetText();
            part.room = spot.right - spot.left;
            part.letters = grid.NamePixels();
            SetLetters(part.name, part.letters);
            Shrink(part.name, part.letters);
            part.fits = part.name->fontSize;
        }
        letters = std::min(letters, part.fits);
        put(part.says, spot.under);
        SetLetters(part.says, grid.SaysPixels());
    }
    // All in the same letters: one smaller than the rest looks like a mistake
    for (size_t p = 0; p < fit; ++p)
    {
        if (tile.parts[p].name)
        {
            tile.parts[p].name->SetFontSize(letters);
        }
    }
    ColourParts(tile);
}

void RoomBoard::ColourParts(Tile& tile)
{
    for (Part& part : tile.parts)
    {
        const Deki::Object* o = ObjectOf(part.shape);
        if (!o || !o->IsActive() || !part.icon || part.thing >= static_cast<int>(m_Things->size()))
        {
            continue;
        }
        const ThingState* thing = part.thing >= 0 ? &(*m_Things)[static_cast<size_t>(part.thing)] : nullptr;
        const bool lit = !m_Rests && thing && Home::LitOf(*thing) > 0.0f;
        const Deki::Color colour = lit ? LitColour(Home::LookOf(*thing)) : kTrack;
        part.shape->color = colour;
        part.icon->tintColor = lit ? InkOn(colour) : kDim;
        if (part.name)
        {
            part.name->SetColor(lit || m_Rests ? kText : kDim);
        }
        if (part.says)
        {
            part.says->SetColor(kDim);
        }
    }
}

void RoomBoard::PressPart(const Tile& tile, const Part& part)
{
    if (tile.item < 0)
    {
        return;
    }
    const ThingState* thing =
        !m_Page.editing && part.thing >= 0 ? &(*m_Things)[static_cast<size_t>(part.thing)] : nullptr;
    // What heats, or opens the house, is worked inside the room, where it is
    // picked then
    if (thing && thing->taps && !thing->asks &&
        DomainOf(m_Spots[static_cast<size_t>(part.thing)].ids.front()) != "climate")
    {
        m_Events.tap(part.thing);
        return;
    }
    if (const Item& item = ItemOn(tile); thing && item.room >= 0)
    {
        // A copy: another page has other spots
        const std::string device = m_Spots[static_cast<size_t>(part.thing)].ids.front();
        m_Events.enter(item.room, device);
        return;
    }
    Press(Item(ItemOn(tile)), false);
}

// The button of what is switched on is lit, and the bar beside it: the tile
// itself stays as it is, or a home with its lights on is all one colour.
void RoomBoard::ColourTile(Tile& tile)
{
    if (tile.item < 0 || !tile.shape || !tile.badge || !tile.state || !tile.name || !tile.corner || !tile.icon)
    {
        return;
    }
    const Item& item = ItemOn(tile);
    const bool picked = IsPicked(item);
    const bool empty = IsHeld(item) && &tile != &m_Held;
    const TileLook look = LookOf(item);
    const bool fills = look.fills && !m_Rests;
    // The scenes are buttons side by side, each its own tile
    const bool bare = tile.faced && !m_Page.editing && SpotOf(item).ids.front() == kScenesTile;
    tile.shape->color = empty ? WithAlpha(kAccent, 0.12f) : bare ? WithAlpha(kChip, 0.0f) : picked ? kPicked : kChip;
    SetShown(ObjectOf(tile.frame), m_Page.editing && picked && !IsSized(item));
    if (tile.grip)
    {
        tile.grip->tintColor = picked ? kAccent : kDim;
    }
    // A camera's picture is always dark under them
    const bool onPicture = IsCamera(item) && tile.picture && tile.picture->sprite.Get();
    tile.name->SetColor(onPicture ? kWhite : kText);
    tile.corner->SetColor(kDim);
    ColourParts(tile);
    if (tile.level && tile.levelNow)
    {
        tile.levelNow->color = fills ? LitColour(look) : kDim;
    }
    if (m_Page.editing)
    {
        tile.badge->color = item.IsNew() ? kBadgeOff : kAccent;
        tile.icon->tintColor = item.IsNew() ? kText : kDarkText;
        tile.state->SetColor(onPicture ? kWhite : kDim);
        return;
    }
    const ThingState* thing = item.thing >= 0 ? &(*m_Things)[static_cast<size_t>(item.thing)] : nullptr;
    // At once, not little by little: its glaze is drawn anew for every colour
    const Deki::Color colour = LitColour(look);
    tile.badge->color = fills ? colour : thing && thing->taps ? kTrack : WithAlpha(kTrack, 0.0f);
    const bool lit = !m_Rests && LitOf(item) > 0.0f;
    tile.icon->tintColor = fills ? InkOn(colour) : lit ? look.colour : kDim;
    // What a sensor says is all there is to it
    tile.state->SetColor(onPicture                                                      ? kWhite
                         : !m_Rests && (lit || (thing && thing->known && !thing->taps)) ? kTold
                                                                                        : kDim);
}

void RoomBoard::Update(float seconds, float fadeSpeed)
{
    if (std::exchange(m_Moved, false))
    {
        Fill(false);
        ShowTop();
        if (const auto picked = std::ranges::find(m_Items, m_Picked, &Item::thing);
            m_Picked >= 0 && picked != m_Items.end())
        {
            ShowRowOf(static_cast<int>(picked - m_Items.begin()));
        }
    }
    if (m_Hit && m_Clip)
    {
        CatchDrags(*m_Hit, m_Clip->width);
    }
    ShowTopFade();
    UpdateHold(seconds);
    const bool sliding = Slide(seconds);
    const float step = fadeSpeed * 0.67f * seconds;
    const float rest = std::exchange(m_Rest, MoveTowards(m_Rest, m_Rests ? 1.0f : 0.0f, kRestSpeed * seconds));
    if (m_Veil)
    {
        // The tiles can still be moved
        const float share = m_Page.editing ? 0.0f : m_Rest;
        SetShown(m_Veil->GetOwner()->GetParent(), share > 0.0f);
        m_Veil->color = WithAlpha(g_Look[Palette::Page], share * kVeil);
    }
    const bool settling = m_Settle.Running();
    m_Settle.Update(seconds);
    for (Row& row : m_Rows)
    {
        if (!row.slot->IsActive())
        {
            continue;
        }
        PlaceRow(row);
        for (Tile& tile : row.tiles)
        {
            if (tile.item < 0)
            {
                continue;
            }
            Item& item = m_Items[static_cast<size_t>(tile.item)];
            if ((settling || sliding) && tile.shape)
            {
                PutTile(tile, item);
            }
            if (const float goal = LitOf(item); item.shown != goal || rest != m_Rest)
            {
                item.shown = MoveTowards(item.shown, goal, step);
                ColourTile(tile);
            }
        }
    }
    ShowFaces();
}

// What the large tiles show of their device, on the tiles that are there now.
void RoomBoard::ShowFaces()
{
    if (!m_Clip)
    {
        return;
    }
    m_Faces->Begin(m_Page.editing);
    for (Row& row : m_Rows)
    {
        for (Tile& tile : row.tiles)
        {
            if (!row.slot->IsActive() || tile.item < 0 || !tile.hit)
            {
                continue;
            }
            const Item& item = ItemOn(tile);
            // On the one under the finger, while that is this one
            const bool held = IsHeld(item);
            Tile& on = held && m_Held.hit ? m_Held : tile;
            // What is on a camera's picture leaves its name there
            const bool faced =
                item.thing >= 0 && m_Faces->Has(SpotOf(item), item.size) &&
                m_Faces->Show(SpotOf(item), ObjectOf(on.shape), on.hit->width, on.hit->height, *m_Clip) &&
                !IsCamera(item);
            if (on.faced != faced)
            {
                on.faced = faced;
                ShowTile(on);
                ColourTile(on);
            }
        }
    }
    m_Faces->End();
}

// Scrolls to that tile, when it is not in view.
void RoomBoard::ShowRowOf(int item)
{
    if (!m_Scroll || !m_Element || !m_Clip)
    {
        return;
    }
    const int band = m_Items[static_cast<size_t>(item)].cell.row / m_Grid.bands;
    const float top = static_cast<float>(band) * (m_Element->height + m_Scroll->itemSpacing);
    const float at = m_Scroll->GetScrollPosition();
    if (top < at || top + m_Element->height > at + m_WindowHeight)
    {
        m_Scroll->ScrollToItem(band, false);
    }
}

void RoomBoard::PlaceRow(Row& row)
{
    if (!row.body || !m_Clip)
    {
        return;
    }
    KeepSharp(row.slot, row.body);
    for (Tile& tile : row.tiles)
    {
        CutHit(tile.hit, *m_Clip);
        CutHit(tile.badgeHit, *m_Clip);
        for (const Part& part : tile.parts)
        {
            CutHit(part.hit, *m_Clip);
        }
    }
}

// ---------------------------------------------------------------------------
// Cameras

bool RoomBoard::IsCamera(const Item& item) const
{
    return m_HasCameras && item.thing >= 0 && DomainOf(SpotOf(item).ids.front()) == "camera";
}

LiveStills::Want RoomBoard::WantOf(const Tile& tile) const
{
    const auto pixels = [](float meters) { return static_cast<int>(std::lround(meters * PixelsPerMeter())); };
    return { .camera = SpotOf(ItemOn(tile)).ids.front(),
             .width = pixels(tile.hit->width) - static_cast<int>(2.0f * kPictureIn),
             .height = pixels(tile.hit->height) - static_cast<int>(2.0f * kPictureIn),
             .round = kPictureRound,
             .shade = kPictureShade };
}

void RoomBoard::AddWants(std::vector<LiveStills::Want>& wants) const
{
    if (!m_HasCameras || !m_Scroll || !m_Scroll->GetOwner()->IsActiveInHierarchy())
    {
        return;
    }
    const float above = m_Clip->GetOwner()->GetWorldY() + m_WindowHeight * 0.5f;
    const float below = above - m_WindowHeight;
    for (const Row& row : m_Rows)
    {
        for (const Tile& tile : row.tiles)
        {
            if (!row.slot->IsActive() || tile.item < 0 || !tile.hit || !IsCamera(ItemOn(tile)))
            {
                continue;
            }
            const float y = tile.hit->GetOwner()->GetWorldY();
            if (y - tile.hit->height * 0.5f < above && y + tile.hit->height * 0.5f > below)
            {
                wants.push_back(WantOf(tile));
            }
        }
    }
}

void RoomBoard::ShowPictures(const LiveStills& stills)
{
    for (Row& row : m_Rows)
    {
        for (Tile& tile : row.tiles)
        {
            if (!tile.picture)
            {
                continue;
            }
            // Also off a tile that is not shown: the picture is gone next frame
            Deki2D::Sprite* picture = nullptr;
            if (tile.item >= 0 && IsCamera(ItemOn(tile)))
            {
                const LiveStills::Want want = WantOf(tile);
                picture = stills.Of(want);
                if (IsHeld(ItemOn(tile)))
                {
                    // On the one under the finger
                    if (m_Held.picture)
                    {
                        m_Held.picture->sprite = picture;
                        SetShown(ObjectOf(m_Held.picture), picture != nullptr);
                        SetText(m_Held.state, stills.Says(want));
                    }
                    picture = nullptr;
                }
                else
                {
                    SetText(tile.state, stills.Says(want));
                    SetShown(ObjectOf(tile.badge), !picture || m_Page.editing);
                }
            }
            const bool had = tile.picture->sprite.Get() != nullptr;
            if (tile.picture->sprite.Get() != picture)
            {
                tile.picture->sprite = picture;
            }
            if (had != (picture != nullptr))
            {
                // Its name is white on a picture only
                ColourTile(tile);
            }
            SetShown(ObjectOf(tile.picture), picture != nullptr);
            SetShown(tile.live, picture != nullptr && !m_Page.editing);
        }
    }
}

}
