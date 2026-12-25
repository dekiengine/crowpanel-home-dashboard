#include "common/CeramicComponent.h"

#include "ShapeComponent.h"
#include "common/CeramicLayersComponent.h"
#include "common/Glaze.h"
#include "common/Look.h"
#include "common/Style.h"

#include "deki-rendering/Fingerprint.h"

#include <deki/providers/Buffer.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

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
        bool operator==(const Key&) const = default;
    };
    Key key;
    Deki::Buffer<uint8_t> pixels;
    Deki::Buffer<int16_t> spans;
    uint32_t revision = 0;
    // How many show it, and when the last of them stopped
    int users = 0;
    uint32_t left = 0;

    // The one there is that looks so; and that or a new one, for one more to
    // show. nullptr for none, and where there is no memory
    static Piece* Kept(const Key& key);
    static Piece* Take(const Key& key);
};

struct CeramicComponent::Whole
{
    Piece::Key key;
    Deki::Buffer<uint8_t> memory;
    // On a line of the cache, which the board's blender asks for
    uint8_t* pixels = nullptr;
    size_t bytes = 0;
    uint32_t revision = 0;
};

namespace
{
// Smaller ones have no room for the light, and are flat
constexpr float kLeast = 24.0f;
// All pieces together. Every page's, so that going back to one paints nothing
constexpr size_t kMostBytes = 3 * 1024 * 1024;
// So many of them ahead of time, which leaves room for what a page brings along
constexpr size_t kAheadBytes = 3 * 1024 * 1024 / 2;
// Smaller ones are painted in time when they are needed
constexpr int kAheadPixels = 30000;
// The tiles on the screen as one picture each: enough for all of a page
constexpr size_t kMostWhole = 2 * 1024 * 1024;
// So many different parts of the speckles there are to see
constexpr uint32_t kParts = 4;
// Smaller tiles have a light of their own, on all of them
constexpr int kCutWidth = 100;
constexpr int kCutHeight = 50;

std::vector<CeramicComponent*> s_All;
std::vector<std::unique_ptr<CeramicComponent::Piece>> s_Pieces;
size_t s_Bytes = 0;
size_t s_WholeBytes = 0;
uint32_t s_Turn = 0;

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
    if (m_Whole)
    {
        QuadBlit::ForgetScaled(m_Whole->pixels, m_Whole->bytes);
        s_WholeBytes -= m_Whole->memory.Count();
        m_Whole.reset();
    }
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
    if (s_WholeBytes + room > kMostWhole || !whole->memory.Allocate(room, Deki::Memory::External))
    {
        return false;
    }
    void* at = whole->memory.Data();
    size_t left = room;
    whole->pixels = static_cast<uint8_t*>(std::align(kLine, whole->bytes, at, left));
    // The page, where nothing of it is
    const Deki::Color page = g_Look[Palette::Page];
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
    m_Whole = std::move(whole);
    return true;
}

void CeramicComponent::MakeRoom(size_t bytes)
{
    for (bool asked = false; s_Bytes + bytes > kMostBytes;)
    {
        auto oldest = s_Pieces.end();
        for (auto it = s_Pieces.begin(); it != s_Pieces.end(); ++it)
        {
            if ((*it)->users == 0 && (oldest == s_Pieces.end() || (*it)->left < (*oldest)->left))
            {
                oldest = it;
            }
        }
        if (oldest != s_Pieces.end())
        {
            // The board's blender keeps a copy by the address alone
            QuadBlit::ForgetScaled((*oldest)->pixels.Data(), (*oldest)->pixels.Count());
            s_Bytes -= (*oldest)->pixels.Count();
            s_Pieces.erase(oldest);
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
    button = Far(shape.color, kAccent) < Far(shape.color, kChip);
    carved = tile.carved;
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

bool CeramicComponent::PaintAhead()
{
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
        const int pixels = key.size.width * key.size.height;
        if (key.of == Piece::Key::Of::Whole && pixels > most && s_Bytes + key.Bytes() <= kAheadBytes &&
            !Piece::Kept(key))
        {
            largest = each;
            most = pixels;
        }
    }
    if (!largest || !largest->Bake(*largest->Shape()))
    {
        return false;
    }
    largest->LetGo();
    return true;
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
        // The light is that of the plate, whatever the tile is dyed
        frame.colour = Number(kChip);
        frame.ground = key.ground;
        frame.size.below = key.size.below;
        frame.size.solid = key.size.solid;
        m_Frame = Piece::Take(frame);
        Piece::Key shine;
        shine.of = Piece::Key::Of::Shine;
        shine.colour = frame.colour;
        shine.round = key.round;
        shine.shine = ShineOf(key.size);
        m_Shine = Piece::Take(shine);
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
        return same;
    }
    const size_t bytes = key.Bytes();
    MakeRoom(bytes);
    auto piece = std::make_unique<Piece>();
    piece->key = key;
    const bool whole = key.of == Key::Of::Whole;
    if (!piece->pixels.Allocate(bytes, Deki::Memory::External) ||
        (whole && !key.size.solid &&
         !piece->spans.Allocate(static_cast<size_t>(key.size.Rows()) * 2, Deki::Memory::External)))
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
                          .ring = key.ring,
                          .from = key.from,
                          .to = key.to,
                          .ground = rgb(key.ground) };
    uint8_t* const out = piece->pixels.Data();
    switch (key.of)
    {
        case Key::Of::Whole:
            PaintGlaze(look, key.size, key.carved ? nullptr : Speckles(), out, piece->spans.Data());
            break;
        case Key::Of::Corners: PaintCorners(look, key.size, Speckles(), out); break;
        case Key::Of::Frame: PaintFrame(look, key.size, Speckles(), out); break;
        case Key::Of::Shine: PaintShine(look, key.shine, out); break;
    }
    piece->revision = QuadBlit::NextRevision();
    piece->users = 1;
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
        key.spot =
            m_Spot = { at(place.x, key.size.width, 1024, kPlateWide), at(-place.y, key.size.height, 600, kPlateTall) };
    }
    if (m_Whole && m_Whole->key == key)
    {
        return 1;
    }
    DropWhole();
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
        return shape->RenderContent(owner, outSource, outPivotX, outPivotY, outTintR, outTintG, outTintB, outTintA);
    }
    const GlazeSize& size = m_Piece->key.size;
    outSource = QuadBlit::MakeSource(m_Piece->pixels.Data(), size.Wide(), size.Rows(),
                                     size.solid ? QuadBlit::PixelLayout::RGB565() : QuadBlit::PixelLayout::RGB565A8(),
                                     false, size.solid ? nullptr : m_Piece->spans.Data());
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
    f.Add(static_cast<uint32_t>(carved) | static_cast<uint32_t>(m_Flat) << 1);
    f.Add(OnPage() ? Number(g_Look[Palette::Page]) << 5 | static_cast<uint32_t>(pageBelow) : 0u);
    outKey = f.Value();
    return true;
}
