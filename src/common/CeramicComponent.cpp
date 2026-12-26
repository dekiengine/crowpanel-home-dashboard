#include "common/CeramicComponent.h"

#include "ShapeComponent.h"
#include "common/CeramicLayersComponent.h"
#include "common/Glaze.h"
#include "common/Look.h"
#include "common/PieceRoom.h"
#include "common/Style.h"

#include "deki-rendering/Fingerprint.h"

#include <deki/providers/Buffer.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

using namespace Home;

struct CeramicComponent::Piece
{
    // What it is painted for
    struct Key
    {
        Key() = default;
        Key(const CeramicComponent& tile, const Deki2D::ShapeComponent& shape);

        GlazeSize size;
        float round = 0.0f;
        uint32_t colour = 0;
        bool button = false;
        uint32_t seed = 0;
        bool carved = false;
        bool shade = false;
        bool brow = false;
        float ring = 0.0f;
        float from = 0.0f;
        float to = 0.0f;
        uint32_t ground = 0;
        // All of it, or what there is painted of one that is cut
        enum class Of
        {
            Whole,
            Corners,
            Frame,
            Shine
        };
        Of of = Of::Whole;
        GlazeSpot spot{};
        GlazeShine shine{};

        size_t Bytes() const;
        // That of the light on a tile that is cut
        Key Light() const;
        // Read from what was kept, it may be anything
        bool IsSound() const;
        bool operator==(const Key&) const = default;
    };
    Key key;
    PieceRoom pixels;
    // int16_t each
    PieceRoom spans;

    int16_t* Spans() const { return reinterpret_cast<int16_t*>(spans.Data()); }

    uint32_t revision = 0;
    // How many show it, and when the last of them stopped
    int users = 0;
    uint32_t left = 0;
    // Somebody showed it, it was not only painted ahead
    bool used = false;
    // Of the colours the panel had before: it goes once nobody shows it
    bool old = false;

    // The one there is that looks so; and that or a new one, for one more to
    // show. nullptr for none, and where there is no memory
    static Piece* Kept(const Key& key);
    static Piece* Take(const Key& key);
    // A new one that nobody shows yet
    static Piece* Paint(const Key& key);
    static bool Spare(const Key& key);
};

struct CeramicComponent::Whole
{
    Piece::Key key;
    // The colour of the page, which is around the tile's corners
    uint32_t page = 0;
    PieceRoom memory;
    // On a line of the cache, which the board's blender asks for
    uint8_t* pixels = nullptr;
    size_t bytes = 0;
    uint32_t revision = 0;
    // As for the pieces
    int users = 0;
    uint32_t left = 0;

    bool Shows(const Piece::Key& tile) const;
    static Whole* Kept(const Piece::Key& key);
    // Whether there is room for `bytes` more, once the oldest that nobody shows
    // are gone
    static bool MakeRoom(size_t bytes);
    static void Forget(size_t index);
};

namespace
{
// Smaller ones have no room for the light, and are flat
constexpr float kLeast = 24.0f;
// All pieces together. Every page's, so that going back to one paints nothing
constexpr size_t kMostBytes = 3 * 1024 * 1024;
// So many of them ahead of time, which leaves room for what a page brings along
constexpr size_t kAheadBytes = 3 * 1024 * 1024 / 2;
// Smaller ones are painted in time when they are needed: one alone is, but a
// page has many of them
constexpr int kAheadPixels = 1500;
// The tiles as one picture each: enough for all of a page, and for the one or
// two before it, which then come back as fast as they can be copied
constexpr size_t kMostWhole = 3 * 1024 * 1024 / 2;
// What was needed before is painted up to here; the rest is for what is new
constexpr size_t kKnownBytes = kMostBytes - 256 * 1024;
// Fewer new ones are not worth writing down
constexpr int kNews = 6;
// So many different parts of the speckles there are to see
constexpr uint32_t kParts = 4;
// Smaller tiles have a light of their own, on all of them
constexpr int kCutWidth = 100;
constexpr int kCutHeight = 50;

std::vector<CeramicComponent*> s_All;
std::vector<std::unique_ptr<CeramicComponent::Piece>> s_Pieces;
std::vector<std::unique_ptr<CeramicComponent::Whole>> s_Wholes;
size_t s_Bytes = 0;
size_t s_WholeBytes = 0;
uint32_t s_Turn = 0;
// What was needed before the last start, how many of them were seen to, and how
// many pieces were painted since that are none of them
std::vector<CeramicComponent::Piece::Key> s_Known;
size_t s_KnownDone = 0;
int s_News = 0;
// There may be pieces of the colours before, and in so many frames the copies
// that were made for drawing those go too
bool s_HasOld = false;
int s_CopiesGoIn = 0;
constexpr int kCopiesGoFrames = 30;
// The board's large memory is to have a piece as big as this: a camera's picture
// asks for 760 KB at once, and the panel starts again where something it cannot
// do without gets none. How much is free says little, it is in small pieces.
constexpr size_t kLeastPiece = 1024 * 1024;
// Frames between two looks, and after all copies went for it
constexpr int kLookFrames = 30;
constexpr int kLeaveRoomFrames = 600;

bool HasRoom()
{
#ifdef ESP_PLATFORM
    // Asking for it and giving it back is far quicker than walking the memory
    // deki-alloc-ok: only asks whether there is one
    void* piece = heap_caps_malloc(kLeastPiece, MALLOC_CAP_SPIRAM);
    heap_caps_free(piece);
    return piece != nullptr;
#else
    return true;
#endif
}

// How the known ones are written down: this, and their keys as they are. Of
// another build, or for other colours, they are of no use.
struct KnownHead
{
    uint32_t version = 2;
    uint32_t each = sizeof(CeramicComponent::Piece::Key);
    uint32_t tile = 0;
    uint32_t page = 0;

    bool operator==(const KnownHead&) const = default;
};
static_assert(std::is_trivially_copyable_v<CeramicComponent::Piece::Key>);

const uint8_t* Speckles()
{
    static Deki::Buffer<uint8_t> s_Speckles;
    if (!s_Speckles && s_Speckles.Allocate(static_cast<size_t>(kSpeckleSide) * kSpeckleSide, Deki::Memory::External))
    {
        PaintSpeckles(s_Speckles.Data());
    }
    return s_Speckles.Data();
}

// What the tiles are cut from, in their colour
struct Plate
{
    Deki::Buffer<uint16_t> pixels;
    uint32_t colour = 0;
    uint32_t revision = 0;
};
Plate s_Plate;

int Far(const Deki::Color& a, const Deki::Color& b)
{
    return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
}

uint32_t Number(const Deki::Color& c)
{
    return static_cast<uint32_t>(c.r) << 16 | static_cast<uint32_t>(c.g) << 8 | c.b;
}

// How the plate is laid for a tile that is held, and has another colour just
// then: darker through a tint, lighter with white over it
struct Dye
{
    bool can = false;
    Deki::Color tint{ 255, 255, 255, 255 };
    uint8_t white = 0;
};

Dye DyeFor(const Deki::Color& colour)
{
    const Deki::Color tile = kChip;
    Dye dye;
    // What opens over a page is a shade off, for the theme to tell it from a tile
    if (Far(colour, tile) <= 3)
    {
        dye.can = true;
        return dye;
    }
    // One that is picked stays so, and is painted in just its colour
    if (Number(colour) != Number(Held(tile)))
    {
        return dye;
    }
    if (colour.r <= tile.r && colour.g <= tile.g && colour.b <= tile.b && Far(colour, tile) < 150)
    {
        // Drawn, what is between two of the screen's steps falls to the lower
        // one: half a step more, or it would turn green
        const auto part = [](int of, int all, float step)
        {
            const float want = std::round(static_cast<float>(of) / step) + 0.5f;
            const float most = std::max(std::floor(static_cast<float>(all) / step), 1.0f);
            return static_cast<uint8_t>(std::min(want * 255.0f / most, 255.0f));
        };
        dye.can = true;
        dye.tint = { part(colour.r, tile.r, 8.0f), part(colour.g, tile.g, 4.0f), part(colour.b, tile.b, 8.0f), 255 };
        return dye;
    }
    const int room = 3 * 255 - tile.r - tile.g - tile.b;
    const int more = colour.r + colour.g + colour.b - tile.r - tile.g - tile.b;
    if (more <= 0 || room <= 0)
    {
        return dye;
    }
    const auto off = [&](int is, int was) { return std::abs(was + (255 - was) * more / room - is); };
    dye.can = off(colour.r, tile.r) + off(colour.g, tile.g) + off(colour.b, tile.b) < 12;
    dye.white = static_cast<uint8_t>(more * 255 / room);
    return dye;
}

bool HasPlate()
{
    const Deki::Color tile = kChip;
    if (s_Plate.revision != 0 && s_Plate.colour == Number(tile))
    {
        return true;
    }
    const uint8_t* speckles = Speckles();
    if (!speckles || (!s_Plate.pixels &&
                      !s_Plate.pixels.Allocate(static_cast<size_t>(kPlateWide) * kPlateTall, Deki::Memory::External)))
    {
        return false;
    }
    PaintPlate({ tile.r, tile.g, tile.b }, speckles, s_Plate.pixels.Data());
    s_Plate.colour = Number(tile);
    s_Plate.revision = QuadBlit::NextRevision();
    return true;
}

bool Suits(const Deki2D::ShapeComponent& shape, bool carved)
{
    using Deki2D::ShapeKind;
    if (carved && (shape.kind == ShapeKind::Arc || shape.kind == ShapeKind::Rectangle))
    {
        return shape.width > 0.0f && shape.height > 0.0f;
    }
    const float least = kLeast * OnePixel();
    return (shape.kind == ShapeKind::Rectangle || shape.kind == ShapeKind::Ellipse) && shape.lineWidth <= 0.0f &&
           shape.width >= least && shape.height >= least;
}
}  // namespace

CeramicComponent::CeramicComponent()
{
    s_All.push_back(this);
}

CeramicComponent::~CeramicComponent()
{
    LetGo();
    DropWhole();
    std::erase(s_All, this);
}

Deki2D::ShapeComponent* CeramicComponent::Shape() const
{
    if (!m_Shape && GetOwner())
    {
        m_Shape = GetOwner()->GetComponent<Deki2D::ShapeComponent>();
    }
    return m_Shape;
}

bool CeramicComponent::Layered() const
{
    if (m_Layered < 0)
    {
        m_Layered = std::ranges::any_of(GetOwner()->GetChildren(), [](Deki::Object* child)
                                        { return child->GetComponent<CeramicLayersComponent>() != nullptr; })
                        ? 1
                        : 0;
    }
    return m_Layered == 1;
}

void CeramicComponent::LetGo()
{
    for (Piece** of : { &m_Piece, &m_Frame, &m_Shine })
    {
        if (Piece* piece = std::exchange(*of, nullptr))
        {
            --piece->users;
            piece->left = ++s_Turn;
        }
    }
}

void CeramicComponent::DropWhole() const
{
    if (Whole* whole = std::exchange(m_Whole, nullptr))
    {
        --whole->users;
        whole->left = ++s_Turn;
    }
}

bool CeramicComponent::Whole::Shows(const Piece::Key& tile) const
{
    return key == tile && page == Number(g_Look[Palette::Page]);
}

CeramicComponent::Whole* CeramicComponent::Whole::Kept(const Piece::Key& key)
{
    const auto same = std::ranges::find_if(s_Wholes, [&key](const auto& whole) { return whole->Shows(key); });
    return same != s_Wholes.end() ? same->get() : nullptr;
}

void CeramicComponent::Whole::Forget(size_t index)
{
    const Whole& whole = *s_Wholes[index];
    // The board's blender keeps a copy by the address alone
    QuadBlit::ForgetScaled(whole.pixels, whole.bytes);
    s_WholeBytes -= whole.memory.Count();
    s_Wholes.erase(s_Wholes.begin() + static_cast<std::ptrdiff_t>(index));
}

bool CeramicComponent::Whole::MakeRoom(size_t bytes)
{
    while (s_WholeBytes + bytes > kMostWhole)
    {
        size_t oldest = s_Wholes.size();
        for (size_t i = 0; i < s_Wholes.size(); ++i)
        {
            if (s_Wholes[i]->users == 0 && (oldest == s_Wholes.size() || s_Wholes[i]->left < s_Wholes[oldest]->left))
            {
                oldest = i;
            }
        }
        if (oldest == s_Wholes.size())
        {
            return false;
        }
        Forget(oldest);
    }
    return true;
}

bool CeramicComponent::PutTogether()
{
    const Deki2D::ShapeComponent* shape = Shape();
    if (m_Whole || m_Flat || !m_Piece || !m_Frame || !m_Shine || !shape || shape->color.a != 255 ||
        m_Piece->key.of != Piece::Key::Of::Corners || !m_Piece->key.size.solid)
    {
        return true;
    }
    Piece::Key key(*this, *shape);
    if (key != m_Piece->key || m_CutsFor == 0)
    {
        return true;
    }
    // What the blender writes is dropped from the cache in whole lines
    constexpr size_t kLine = 128;
    const GlazeSize& size = key.size;
    auto whole = std::make_unique<Whole>();
    whole->key = key;
    whole->bytes = size.Bytes();
    const size_t room = (whole->bytes + 2 * kLine - 1) / kLine * kLine + kLine;
    if (!Whole::MakeRoom(room) || !whole->memory.Allocate(room))
    {
        return false;
    }
    void* at = whole->memory.Data();
    size_t left = room;
    whole->pixels = static_cast<uint8_t*>(std::align(kLine, whole->bytes, at, left));
    // The page, where nothing of it is
    const Deki::Color page = g_Look[Palette::Page];
    whole->page = Number(page);
    std::fill_n(reinterpret_cast<uint16_t*>(whole->pixels), whole->bytes / 2,
                static_cast<uint16_t>((page.r >> 3) << 11 | (page.g >> 2) << 5 | page.b >> 3));
    for (size_t i = 0; i < m_Cuts.size(); ++i)
    {
        QuadBlit::Source source;
        Deki::Color tint{ 255, 255, 255, 255 };
        if (!RenderLayer(static_cast<uint32_t>(i), source, tint))
        {
            return true;
        }
        const GlazePart& area = m_Cuts[i].area;
        QuadBlit::Blit(source, whole->pixels, size.Wide(), size.Rows(), Deki::ColorFormat::RGB565,
                       area.x + GlazeSize::kSide, area.y + GlazeSize::kAbove, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, tint.r,
                       tint.g, tint.b, tint.a);
    }
    whole->revision = QuadBlit::NextRevision();
    s_WholeBytes += room;
    whole->users = 1;
    m_Whole = s_Wholes.emplace_back(std::move(whole)).get();
    return true;
}

bool CeramicComponent::DropOldest()
{
    auto oldest = s_Pieces.end();
    for (auto it = s_Pieces.begin(); it != s_Pieces.end(); ++it)
    {
        if ((*it)->users == 0 && (oldest == s_Pieces.end() || (*it)->left < (*oldest)->left))
        {
            oldest = it;
        }
    }
    if (oldest == s_Pieces.end())
    {
        return false;
    }
    Drop(static_cast<size_t>(oldest - s_Pieces.begin()));
    return true;
}

void CeramicComponent::Drop(size_t index)
{
    const PieceRoom& pixels = s_Pieces[index]->pixels;
    // The board's blender keeps a copy by the address alone
    QuadBlit::ForgetScaled(pixels.Data(), pixels.Count());
    s_Bytes -= pixels.Count();
    s_Pieces.erase(s_Pieces.begin() + static_cast<std::ptrdiff_t>(index));
}

void CeramicComponent::MakeRoom(size_t bytes)
{
    for (bool asked = false; s_Bytes + bytes > kMostBytes;)
    {
        if (DropOldest())
        {
            continue;
        }
        if (std::exchange(asked, true))
        {
            return;
        }
        for (CeramicComponent* other : s_All)
        {
            if (other->m_Piece && !other->GetOwner()->IsActiveInHierarchy())
            {
                other->LetGo();
            }
        }
    }
}

CeramicComponent::Piece::Key::Key(const CeramicComponent& tile, const Deki2D::ShapeComponent& shape)
{
    const float ppm = PixelsPerMeter();
    const auto pixels = [ppm](float meters) { return static_cast<int>(std::lround(meters * ppm)); };
    const uint32_t part =
        tile.speckles > 0 ? static_cast<uint32_t>(tile.speckles) : static_cast<uint32_t>(tile.GetOwner()->GetId());
    size.width = pixels(shape.width);
    size.height = pixels(shape.height);
    colour = Number(shape.color);
    // A lamp's button has the lamp's colour
    constexpr int kOther = 150;
    button = Far(shape.color, kAccent) < Far(shape.color, kChip) || Far(shape.color, kChip) > kOther;
    carved = tile.carved;
    shade = tile.carved && tile.shade;
    brow = shade && tile.brow;
    if (carved && shape.kind == Deki2D::ShapeKind::Arc)
    {
        ring = shape.lineWidth * ppm;
        from = shape.startAngle;
        to = shape.endAngle;
    }
    if (tile.OnPage())
    {
        size.below = std::min(tile.pageBelow, GlazeSize::kBelow);
        size.solid = true;
        ground = Number(g_Look[Palette::Page]);
    }
    round = shape.kind == Deki2D::ShapeKind::Ellipse ? static_cast<float>(std::min(size.width, size.height)) * 0.5f
                                                     : shape.cornerRadius * ppm;
    round = std::min({ round, static_cast<float>(size.width) * 0.5f, static_cast<float>(size.height) * 0.5f });
    const int least = LeastCut(round);
    if (tile.Layered() && !button && !carved && DyeFor(shape.color).can && size.width >= std::max(kCutWidth, least) &&
        size.height >= std::max(kCutHeight, least))
    {
        of = Of::Corners;
        spot = tile.m_Spot;
        return;
    }
    seed = carved ? 0 : part % kParts + 1;
}

size_t CeramicComponent::Piece::Key::Bytes() const
{
    switch (of)
    {
        case Of::Corners: return CornersBytes(size, round);
        case Of::Frame: return FrameBytes(size);
        case Of::Shine: return static_cast<size_t>(shine.width) * static_cast<size_t>(shine.height) * 3;
        case Of::Whole: break;
    }
    return size.Bytes();
}

CeramicComponent::Piece* CeramicComponent::Piece::Kept(const Piece::Key& key)
{
    const auto same = std::ranges::find_if(s_Pieces, [&key](const auto& piece) { return piece->key == key; });
    return same != s_Pieces.end() ? same->get() : nullptr;
}

CeramicComponent::Piece::Key CeramicComponent::Piece::Key::Light() const
{
    // The light is that of the plate, whatever the tile is dyed
    Key light;
    light.of = Of::Shine;
    light.colour = Number(kChip);
    light.round = round;
    light.shine = ShineOf(size);
    return light;
}

bool CeramicComponent::Piece::Key::IsSound() const
{
    const auto fits = [](int length, int most) { return length >= 0 && length <= most; };
    return static_cast<uint32_t>(of) <= static_cast<uint32_t>(Of::Shine) && fits(size.width, 1024) &&
           fits(size.height, 600) && fits(size.below, GlazeSize::kBelow) && fits(shine.width, 1024) &&
           fits(shine.height, 600) && round >= 0.0f && round <= 600.0f && ring >= 0.0f && ring <= 600.0f &&
           fits(spot.x, kPlateWide) && fits(spot.y, kPlateTall) && Bytes() > 0;
}

namespace
{
KnownHead HeadNow()
{
    return { .tile = Number(kChip), .page = Number(g_Look[Palette::Page]) };
}
}  // namespace

void CeramicComponent::Remember(std::string_view pieces)
{
    s_Known.clear();
    s_KnownDone = 0;
    KnownHead head;
    if (pieces.size() < sizeof(head) || (pieces.size() - sizeof(head)) % sizeof(Piece::Key) != 0)
    {
        return;
    }
    std::memcpy(&head, pieces.data(), sizeof(head));
    if (head != HeadNow())
    {
        return;
    }
    s_Known.resize((pieces.size() - sizeof(head)) / sizeof(Piece::Key));
    std::memcpy(s_Known.data(), pieces.data() + sizeof(head), pieces.size() - sizeof(head));
    std::erase_if(s_Known, [](const Piece::Key& key) { return !key.IsSound(); });
}

std::optional<std::string> CeramicComponent::Learned()
{
    if (s_News < kNews)
    {
        return std::nullopt;
    }
    s_News = 0;
    s_Known.clear();
    size_t bytes = 0;
    // First what was on the screen, then what only might be
    for (const bool used : { true, false })
    {
        for (const auto& piece : s_Pieces)
        {
            if (piece->used == used && bytes + piece->key.Bytes() <= kKnownBytes)
            {
                bytes += piece->key.Bytes();
                s_Known.push_back(piece->key);
            }
        }
    }
    // They are all there
    s_KnownDone = s_Known.size();
    const KnownHead head = HeadNow();
    std::string text(sizeof(head) + s_Known.size() * sizeof(Piece::Key), '\0');
    std::memcpy(text.data(), &head, sizeof(head));
    std::memcpy(text.data() + sizeof(head), s_Known.data(), s_Known.size() * sizeof(Piece::Key));
    return text;
}

void CeramicComponent::ForgetLearned()
{
    s_Known.clear();
    s_KnownDone = 0;
    s_News = 0;
    // What is on the screen still shows its own until it is drawn anew
    for (CeramicComponent* each : s_All)
    {
        if (!each->GetOwner()->IsActiveInHierarchy())
        {
            each->LetGo();
            each->DropWhole();
        }
    }
    for (const auto& piece : s_Pieces)
    {
        piece->used = false;
        piece->old = true;
    }
    s_HasOld = true;
    s_CopiesGoIn = kCopiesGoFrames;
    DropKept();
}

void CeramicComponent::DropOld()
{
    if (s_HasOld)
    {
        s_HasOld = false;
        for (size_t i = s_Pieces.size(); i-- > 0;)
        {
            if (s_Pieces[i]->old && s_Pieces[i]->users == 0)
            {
                Drop(i);
            }
            else
            {
                s_HasOld = s_HasOld || s_Pieces[i]->old;
            }
        }
    }
    // Once they are done picking: all of them are made anew then
    if (s_CopiesGoIn > 0 && --s_CopiesGoIn == 0)
    {
        QuadBlit::ClearScaledCache();
        DropKept();
    }
}

void CeramicComponent::LeaveRoom()
{
    // The pieces are in a room of their own (PieceRoom): it is the copies made
    // for drawing that take from the rest
    static int s_Wait = kLookFrames;
    if (--s_Wait > 0)
    {
        return;
    }
    s_Wait = kLookFrames;
    if (!HasRoom())
    {
        s_Wait = kLeaveRoomFrames;
        QuadBlit::ClearScaledCache();
    }
}

void CeramicComponent::DropKept()
{
    for (size_t i = s_Wholes.size(); i-- > 0;)
    {
        if (s_Wholes[i]->users == 0)
        {
            Whole::Forget(i);
        }
    }
}

bool CeramicComponent::PaintAhead()
{
    while (s_KnownDone < s_Known.size())
    {
        const Piece::Key key = s_Known[s_KnownDone++];
        if (!Piece::Kept(key) && s_Bytes + key.Bytes() <= kKnownBytes && Speckles() && HasPlate())
        {
            return Piece::Spare(key);
        }
    }
    CeramicComponent* largest = nullptr;
    int most = kAheadPixels;
    for (CeramicComponent* each : s_All)
    {
        const Deki2D::ShapeComponent* shape = each->Shape();
        if (!shape || shape->color.a == 0 || !Suits(*shape, each->carved) || each->GetOwner()->IsActiveInHierarchy())
        {
            continue;
        }
        const Piece::Key key(*each, *shape);
        if (key.of == Piece::Key::Of::Corners)
        {
            // The rest of it depends on where it will be; its light takes the
            // longest, and fits all tiles of about that size
            const Piece::Key shine = key.Light();
            if (s_Bytes + shine.Bytes() <= kAheadBytes && !Piece::Kept(shine))
            {
                return Piece::Spare(shine);
            }
            continue;
        }
        const int pixels = key.size.width * key.size.height;
        if (key.of == Piece::Key::Of::Whole && pixels > most && s_Bytes + key.Bytes() <= kAheadBytes &&
            !Piece::Kept(key))
        {
            largest = each;
            most = pixels;
        }
    }
    return largest && (largest->carved || Speckles()) && Piece::Spare(Piece::Key(*largest, *largest->Shape()));
}

bool CeramicComponent::Piece::Spare(const Piece::Key& key)
{
    Piece* piece = Paint(key);
    if (piece)
    {
        piece->left = ++s_Turn;
    }
    return piece != nullptr;
}

bool CeramicComponent::Bake(const Deki2D::ShapeComponent& shape)
{
    const Piece::Key key(*this, shape);
    if (m_Piece && m_Piece->key == key)
    {
        return true;
    }
    LetGo();
    if ((!carved && !Speckles()) || (key.of == Piece::Key::Of::Corners && !HasPlate()))
    {
        return false;
    }
    m_Piece = Piece::Take(key);
    bool all = m_Piece != nullptr;
    if (all && key.of == Piece::Key::Of::Corners)
    {
        Piece::Key frame;
        frame.of = Piece::Key::Of::Frame;
        frame.colour = Number(kChip);
        frame.ground = key.ground;
        frame.size.below = key.size.below;
        frame.size.solid = key.size.solid;
        m_Frame = Piece::Take(frame);
        m_Shine = Piece::Take(key.Light());
        all = m_Frame && m_Shine;
    }
    if (!all)
    {
        LetGo();
    }
    return all;
}

CeramicComponent::Piece* CeramicComponent::Piece::Take(const Piece::Key& key)
{
    if (Piece* same = Kept(key))
    {
        ++same->users;
        same->used = true;
        same->old = false;
        return same;
    }
    Piece* piece = Paint(key);
    if (piece)
    {
        piece->users = 1;
        piece->used = true;
        // Not those of a lamp's colour: each new one would have all written
        const bool ours = std::ranges::any_of(g_Look, [&key](const Deki::Color& c) { return Number(c) == key.colour; });
        s_News += !ours || std::ranges::contains(s_Known, key) ? 0 : 1;
    }
    return piece;
}

CeramicComponent::Piece* CeramicComponent::Piece::Paint(const Piece::Key& key)
{
    const size_t bytes = key.Bytes();
    MakeRoom(bytes);
    auto piece = std::make_unique<Piece>();
    piece->key = key;
    const bool whole = key.of == Key::Of::Whole;
    // There may be enough and yet no piece of it that is large enough
    while (!piece->pixels.Allocate(bytes))
    {
        if (!DropOldest())
        {
            return nullptr;
        }
    }
    if (whole && !key.size.solid &&
        !piece->spans.Allocate(static_cast<size_t>(key.size.Rows()) * 2 * sizeof(int16_t)))
    {
        return nullptr;
    }
    const auto rgb = [](uint32_t number)
    {
        return Rgb{ static_cast<uint8_t>(number >> 16), static_cast<uint8_t>(number >> 8),
                    static_cast<uint8_t>(number) };
    };
    const GlazeLook look{ .colour = rgb(key.colour),
                          .button = key.button,
                          .round = key.round,
                          .seed = key.seed,
                          .cut = !whole,
                          .spot = key.spot,
                          .carved = key.carved,
                          .shade = key.shade,
                          .brow = key.brow,
                          .ring = key.ring,
                          .from = key.from,
                          .to = key.to,
                          .ground = rgb(key.ground) };
    uint8_t* const out = piece->pixels.Data();
    switch (key.of)
    {
        case Key::Of::Whole:
            PaintGlaze(look, key.size, key.carved ? nullptr : Speckles(), out, piece->Spans());
            break;
        case Key::Of::Corners: PaintCorners(look, key.size, Speckles(), out); break;
        case Key::Of::Frame: PaintFrame(look, key.size, Speckles(), out); break;
        case Key::Of::Shine: PaintShine(look, key.shine, out); break;
    }
    piece->revision = QuadBlit::NextRevision();
    s_Bytes += piece->pixels.Count();
    return s_Pieces.emplace_back(std::move(piece)).get();
}

uint32_t CeramicComponent::LayerCount() const
{
    const Deki2D::ShapeComponent* shape = Shape();
    if (!shape || shape->color.a == 0 || !Suits(*shape, carved))
    {
        return 0;
    }
    Piece::Key key(*this, *shape);
    if (key.of == Piece::Key::Of::Whole)
    {
        m_CutsFor = 0;
        m_Flat = false;
        DropWhole();
        return 0;
    }
    if (std::exchange(m_Away, false))
    {
        // Its corner on the screen, whose middle is the middle of the world
        const auto at = [](float meters, int length, int screen, int plate)
        {
            const int pixels = static_cast<int>(std::lround(meters * PixelsPerMeter())) + (screen - length) / 2;
            return pixels & (plate - 1) & ~7;
        };
        const Deki::WorldTransform place = GetOwner()->GetWorldTransform();
        key.spot = m_Spot = { at(place.x, key.size.width, 1024, kPlateWide),
                              at(-place.y - m_Lift, key.size.height, 600, kPlateTall) };
    }
    if (m_Whole && m_Whole->Shows(key))
    {
        return 1;
    }
    DropWhole();
    if (Whole* kept = shape->color.a == 255 ? Whole::Kept(key) : nullptr)
    {
        ++kept->users;
        m_Whole = kept;
        return 1;
    }
    DekiRendering::Fingerprint f;
    f.Add(static_cast<uint32_t>(key.size.width));
    f.Add(static_cast<uint32_t>(key.size.height));
    f.Add(static_cast<uint32_t>(key.size.below));
    f.Add(static_cast<uint32_t>(key.size.solid));
    f.Add(key.round);
    f.Add(static_cast<uint32_t>(key.spot.x));
    f.Add(static_cast<uint32_t>(key.spot.y));
    const bool washed = DyeFor(shape->color).white > 0;
    f.Add(static_cast<uint32_t>(washed));
    if (m_CutsFor != f.Value())
    {
        m_CutsFor = f.Value();
        m_Cuts = CutsOf(key.size, key.round, key.spot, washed);
        m_Flat = false;
    }
    return m_Flat ? 0 : static_cast<uint32_t>(m_Cuts.size());
}

void CeramicComponent::LookAround()
{
    DropOld();
    LeaveRoom();
    // An eighth of them each time: a page is away for longer than that
    static size_t s_Part = 0;
    s_Part = (s_Part + 1) % 8;
    for (size_t i = s_Part; i < s_All.size(); i += 8)
    {
        CeramicComponent* each = s_All[i];
        if (!each->GetOwner()->IsActiveInHierarchy())
        {
            each->m_Away = true;
            each->DropWhole();
            each->m_SeenAs = 0;
        }
    }
    // One in a frame, and none that is on its way to another colour
    static size_t s_Next = 0;
    for (size_t i = 0; i < s_All.size() / 8 + 1 && !s_All.empty(); ++i)
    {
        s_Next = (s_Next + 1) % s_All.size();
        CeramicComponent* each = s_All[s_Next];
        if (each->m_Away || each->m_Whole || !each->m_Piece || each->m_CutsFor == 0)
        {
            continue;
        }
        const uint64_t looks = each->m_CutsFor ^ (static_cast<uint64_t>(each->m_Piece->revision) << 32);
        if (std::exchange(each->m_SeenAs, looks) == looks)
        {
            each->PutTogether();
            if (each->m_Whole)
            {
                break;
            }
        }
    }
}

GlazePart CeramicComponent::LayerArea(uint32_t index) const
{
    if (m_Whole)
    {
        const GlazeSize& size = m_Whole->key.size;
        return { -GlazeSize::kSide, -GlazeSize::kAbove, size.Wide(), size.Rows() };
    }
    return m_Cuts[index].area;
}

void CeramicComponent::LayerPlace(uint32_t index, float& outX, float& outY) const
{
    // Its corner, and a little further: all of them have to fall on the same
    // side of a half pixel
    constexpr float kFurther = 0.125f;
    const Deki2D::ShapeComponent* shape = Shape();
    const GlazePart area = LayerArea(index);
    const float px = OnePixel();
    outX = (static_cast<float>(area.x) + kFurther) * px - shape->width * 0.5f;
    outY = shape->height * 0.5f - (static_cast<float>(area.y) + kFurther) * px;
}

void CeramicComponent::LayerExtents(uint32_t index, float& outWidth, float& outHeight) const
{
    const GlazePart area = LayerArea(index);
    outWidth = static_cast<float>(area.width) * OnePixel();
    outHeight = static_cast<float>(area.height) * OnePixel();
}

bool CeramicComponent::RenderLayer(uint32_t index, QuadBlit::Source& outSource, Deki::Color& outTint)
{
    if (m_Whole)
    {
        const GlazeSize& size = m_Whole->key.size;
        outTint = { 255, 255, 255, 255 };
        outSource = QuadBlit::MakeSource(m_Whole->pixels, size.Wide(), size.Rows(), QuadBlit::PixelLayout::RGB565());
        outSource.pixelsPerMeter = PixelsPerMeter();
        outSource.revision = m_Whole->revision;
        return true;
    }
    const Deki2D::ShapeComponent* shape = Shape();
    if (!shape || m_Flat || !Bake(*shape) || !m_Frame)
    {
        m_Flat = true;
        return false;
    }
    const GlazeCut& cut = m_Cuts[index];
    static constexpr uint16_t kWhite = 0xFFFF;
    const bool wash = cut.from == GlazeCut::From::Wash;
    const bool one = (wash || cut.painted.width == 1) && cut.area.width > 1;
    const bool row = (wash || cut.painted.height == 1) && cut.area.height > 1;
    const Dye dye = DyeFor(shape->color);
    outTint = { 255, 255, 255, shape->color.a };
    auto layout = cut.through ? QuadBlit::PixelLayout::RGB565A8() : QuadBlit::PixelLayout::RGB565();
    int across = cut.painted.width;
    const uint8_t* pixels = nullptr;
    switch (cut.from)
    {
        case GlazeCut::From::Plate:
            across = kPlateWide;
            pixels = reinterpret_cast<const uint8_t*>(s_Plate.pixels.Data());
            outTint = { dye.tint.r, dye.tint.g, dye.tint.b, shape->color.a };
            break;
        case GlazeCut::From::Wash:
            across = 1;
            pixels = reinterpret_cast<const uint8_t*>(&kWhite);
            outTint.a = static_cast<uint8_t>(dye.white * shape->color.a / 255);
            break;
        case GlazeCut::From::Corners: pixels = m_Piece->pixels.Data() + cut.at; break;
        case GlazeCut::From::Frame: pixels = m_Frame->pixels.Data() + cut.at; break;
        case GlazeCut::From::Shine:
            across = m_Shine->key.shine.width;
            pixels = m_Shine->pixels.Data();
            layout = QuadBlit::PixelLayout::RGB565A8();
            break;
    }
    const int bytes = layout.bytesPerPixel;
    pixels += (static_cast<size_t>(cut.fromY) * static_cast<size_t>(across) + static_cast<size_t>(cut.fromX)) *
              static_cast<size_t>(bytes);
    outSource = QuadBlit::MakeSource(pixels, one ? 1 : cut.area.width, row ? 1 : cut.area.height, layout);
    outSource.stride = across * bytes;
    outSource.stretchWidth = one ? cut.area.width : 0;
    outSource.stretchHeight = row ? cut.area.height : 0;
    outSource.pixelsPerMeter = PixelsPerMeter();
    LayerVersion(index, outSource.revision);
    return true;
}

bool CeramicComponent::LayerVersion(uint32_t index, uint32_t& outVersion) const
{
    if (m_Whole)
    {
        outVersion = m_Whole->revision;
        return true;
    }
    if (!m_Piece || !m_Frame || !m_Shine)
    {
        return false;
    }
    switch (m_Cuts[index].from)
    {
        case GlazeCut::From::Plate:
        case GlazeCut::From::Wash: outVersion = s_Plate.revision; break;
        case GlazeCut::From::Corners: outVersion = m_Piece->revision; break;
        case GlazeCut::From::Frame: outVersion = m_Frame->revision; break;
        case GlazeCut::From::Shine: outVersion = m_Shine->revision; break;
    }
    return true;
}

bool CeramicComponent::LayerKey(uint32_t index, uint64_t& outKey) const
{
    uint64_t own = 0;
    if (!GetDrawKey(own))
    {
        return false;
    }
    DekiRendering::Fingerprint f;
    f.Add(static_cast<uint32_t>(own));
    f.Add(static_cast<uint32_t>(own >> 32));
    f.Add(index);
    f.Add(static_cast<uint32_t>(m_CutsFor));
    f.Add(static_cast<uint32_t>(m_CutsFor >> 32));
    f.Add(m_Frame ? m_Frame->revision : 0u);
    f.Add(m_Shine ? m_Shine->revision : 0u);
    f.Add(m_Whole ? m_Whole->revision : s_Plate.revision);
    outKey = f.Value();
    return true;
}

bool CeramicComponent::GetContentExtents(float& outWidth, float& outHeight) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    if (!shape || !shape->GetContentExtents(outWidth, outHeight))
    {
        return false;
    }
    const float px = OnePixel();
    outWidth += (2.0f * GlazeSize::kSide + 2.0f) * px;
    outHeight += (2.0f * GlazeSize::kBelow + 2.0f) * px;
    return true;
}

bool CeramicComponent::RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX,
                                     float& outPivotY, uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB,
                                     uint8_t& outTintA)
{
    Deki2D::ShapeComponent* shape = Shape();
    if (!shape || shape->color.a == 0)
    {
        return false;
    }
    if (!m_Flat && Suits(*shape, carved) && Piece::Key(*this, *shape).of != Piece::Key::Of::Whole)
    {
        // Its layers are drawn
        return false;
    }
    if (m_Flat || !Suits(*shape, carved) || !Bake(*shape))
    {
        LetGo();
        // Without its paint a shade is nothing, not a flat face over what it is on
        return !(carved && shade) &&
               shape->RenderContent(owner, outSource, outPivotX, outPivotY, outTintR, outTintG, outTintB, outTintA);
    }
    const GlazeSize& size = m_Piece->key.size;
    outSource = QuadBlit::MakeSource(m_Piece->pixels.Data(), size.Wide(), size.Rows(),
                                     size.solid ? QuadBlit::PixelLayout::RGB565() : QuadBlit::PixelLayout::RGB565A8(),
                                     false, size.solid ? nullptr : m_Piece->Spans());
    outSource.pixelsPerMeter = PixelsPerMeter();
    outSource.revision = m_Piece->revision;
    outPivotX = 0.5f;
    outPivotY = (static_cast<float>(GlazeSize::kAbove) + static_cast<float>(size.height) * 0.5f) /
                static_cast<float>(size.Rows());
    outTintR = outTintG = outTintB = 255;
    outTintA = shape->color.a;
    return true;
}

bool CeramicComponent::GetContentVersion(uint32_t& outVersion) const
{
    if (m_Piece)
    {
        outVersion = m_Piece->revision;
        return true;
    }
    const Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->GetContentVersion(outVersion);
}

bool CeramicComponent::GetDrawKey(uint64_t& outKey) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    uint64_t own = 0;
    if (!shape || !shape->GetDrawKey(own))
    {
        return false;
    }
    // The buttons' colour says how it is painted, too
    DekiRendering::Fingerprint f;
    f.Add(static_cast<uint32_t>(own));
    f.Add(static_cast<uint32_t>(own >> 32));
    f.Add(m_Piece ? m_Piece->revision : 0u);
    f.Add(static_cast<uint32_t>(speckles));
    f.Add(static_cast<uint32_t>(carved) | static_cast<uint32_t>(m_Flat) << 1 |
          static_cast<uint32_t>(shade) << 2 | static_cast<uint32_t>(brow) << 3);
    f.Add(OnPage() ? Number(g_Look[Palette::Page]) << 5 | static_cast<uint32_t>(pageBelow) : 0u);
    outKey = f.Value();
    return true;
}
