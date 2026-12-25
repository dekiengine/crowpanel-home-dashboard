#include "common/CeramicComponent.h"

#include "ShapeComponent.h"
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
        Key(const CeramicComponent& of, const Deki2D::ShapeComponent& shape);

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

        bool operator==(const Key&) const = default;
    };
    Key key;
    Deki::Buffer<uint8_t> pixels;
    Deki::Buffer<int16_t> spans;
    uint32_t revision = 0;
    // How many show it, and when the last of them stopped
    int users = 0;
    uint32_t left = 0;
};

namespace
{
// Smaller ones have no room for the light, and are flat
constexpr float kLeast = 24.0f;
// All pieces together. Every page's, so that going back to one paints nothing
constexpr size_t kMostBytes = 6 * 1024 * 1024;
// So many of them ahead of time, which leaves room for what a page brings along
constexpr size_t kAheadBytes = 4 * 1024 * 1024;
// Smaller ones are painted in time when they are needed
constexpr int kAheadPixels = 30000;
// So many different parts of the speckles there are to see
constexpr uint32_t kParts = 4;

std::vector<CeramicComponent*> s_All;
std::vector<std::unique_ptr<CeramicComponent::Piece>> s_Pieces;
size_t s_Bytes = 0;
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

int Far(const Deki::Color& a, const Deki::Color& b)
{
    return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
}

uint32_t Number(const Deki::Color& c)
{
    return static_cast<uint32_t>(c.r) << 16 | static_cast<uint32_t>(c.g) << 8 | c.b;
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

void CeramicComponent::LetGo()
{
    if (Piece* piece = std::exchange(m_Piece, nullptr))
    {
        --piece->users;
        piece->left = ++s_Turn;
    }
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

CeramicComponent::Piece::Key::Key(const CeramicComponent& of, const Deki2D::ShapeComponent& shape)
{
    const float ppm = PixelsPerMeter();
    const auto pixels = [ppm](float meters) { return static_cast<int>(std::lround(meters * ppm)); };
    const uint32_t part =
        of.speckles > 0 ? static_cast<uint32_t>(of.speckles) : static_cast<uint32_t>(of.GetOwner()->GetId());
    size.width = pixels(shape.width);
    size.height = pixels(shape.height);
    colour = Number(shape.color);
    button = Far(shape.color, kAccent) < Far(shape.color, kChip);
    carved = of.carved;
    seed = carved ? 0 : part % kParts + 1;
    if (carved && shape.kind == Deki2D::ShapeKind::Arc)
    {
        ring = shape.lineWidth * ppm;
        from = shape.startAngle;
        to = shape.endAngle;
    }
    if (of.OnPage())
    {
        size.below = std::min(of.pageBelow, GlazeSize::kBelow);
        size.solid = true;
        ground = Number(g_Look[Palette::Page]);
    }
    round = shape.kind == Deki2D::ShapeKind::Ellipse ? static_cast<float>(std::min(size.width, size.height)) * 0.5f
                                                     : shape.cornerRadius * ppm;
}

CeramicComponent::Piece* CeramicComponent::Kept(const Deki2D::ShapeComponent& shape) const
{
    const Piece::Key key(*this, shape);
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
        const GlazeSize size = Piece::Key(*each, *shape).size;
        const int pixels = size.width * size.height;
        if (pixels > most && s_Bytes + size.Bytes() <= kAheadBytes && !each->Kept(*shape))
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
    if (Piece* same = Kept(shape))
    {
        m_Piece = same;
        ++m_Piece->users;
        return true;
    }
    const uint8_t* all = carved ? nullptr : Speckles();
    if (!all && !carved)
    {
        return false;
    }
    MakeRoom(key.size.Bytes());
    auto piece = std::make_unique<Piece>();
    piece->key = key;
    if (!piece->pixels.Allocate(key.size.Bytes(), Deki::Memory::External) ||
        (!key.size.solid && !piece->spans.Allocate(static_cast<size_t>(key.size.Rows()) * 2, Deki::Memory::External)))
    {
        return false;
    }
    const Deki::Color ground = g_Look[Palette::Page];
    PaintGlaze({ .colour = { shape.color.r, shape.color.g, shape.color.b },
                 .button = key.button,
                 .round = key.round,
                 .seed = key.seed,
                 .carved = carved,
                 .ring = key.ring,
                 .from = key.from,
                 .to = key.to,
                 .ground = { ground.r, ground.g, ground.b } },
               key.size, all, piece->pixels.Data(), piece->spans.Data());
    piece->revision = QuadBlit::NextRevision();
    piece->users = 1;
    s_Bytes += piece->pixels.Count();
    m_Piece = s_Pieces.emplace_back(std::move(piece)).get();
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
    if (!Suits(*shape, carved) || !Bake(*shape))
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
    f.Add(static_cast<uint32_t>(carved));
    f.Add(OnPage() ? Number(g_Look[Palette::Page]) << 5 | static_cast<uint32_t>(pageBelow) : 0u);
    outKey = f.Value();
    return true;
}
