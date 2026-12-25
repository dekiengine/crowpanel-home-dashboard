#include "common/PlainComponent.h"

#include "ShapeComponent.h"
#include "common/Style.h"
#include "deki-rendering/Fingerprint.h"

#include <algorithm>
#include <cmath>

using namespace Home;

namespace
{
// Of what shows through, one strip for all of them
constexpr int kStripWide = 1024;
constexpr int kStripTall = 64;
Deki::Buffer<uint16_t> s_Strip;
uint16_t s_StripColour = 0;
uint32_t s_StripRevision = 0;

int Pixels(float meters)
{
    return static_cast<int>(std::lround(meters * PixelsPerMeter()));
}

int Strips(int pixels, int each)
{
    return (pixels + each - 1) / each;
}

uint16_t Colour565(const Deki::Color& colour)
{
    return static_cast<uint16_t>(colour.r >> 3 << 11 | colour.g >> 2 << 5 | colour.b >> 3);
}

bool HasStrip(uint16_t colour)
{
    if (s_Strip && s_StripColour == colour)
    {
        return true;
    }
    if (!s_Strip && !s_Strip.Allocate(static_cast<size_t>(kStripWide) * kStripTall, Deki::Memory::External))
    {
        return false;
    }
    std::fill_n(s_Strip.Data(), s_Strip.Count(), colour);
    s_StripColour = colour;
    s_StripRevision = QuadBlit::NextRevision();
    return true;
}
}  // namespace

Deki2D::ShapeComponent* PlainComponent::Shape() const
{
    if (!m_Shape && GetOwner())
    {
        m_Shape = GetOwner()->GetComponent<Deki2D::ShapeComponent>();
    }
    return m_Shape;
}

bool PlainComponent::GetContentExtents(float& outWidth, float& outHeight) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->GetContentExtents(outWidth, outHeight);
}

bool PlainComponent::RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX,
                                   float& outPivotY, uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB,
                                   uint8_t& outTintA)
{
    Deki2D::ShapeComponent* shape = Shape();
    if (!shape || shape->color.a == 0)
    {
        return false;
    }
    const int wide = Pixels(shape->width);
    const int tall = Pixels(shape->height);
    if (wide < 1 || tall < 1)
    {
        return false;
    }
    const uint16_t colour = Colour565(shape->color);
    if (!m_Column || m_Tall != tall || m_Colour != colour)
    {
        if (m_Tall != tall && !m_Column.Allocate(static_cast<size_t>(tall), Deki::Memory::External))
        {
            m_Tall = 0;
            return shape->RenderContent(owner, outSource, outPivotX, outPivotY, outTintR, outTintG, outTintB, outTintA);
        }
        std::fill_n(m_Column.Data(), tall, colour);
        m_Tall = tall;
        m_Colour = colour;
        m_Revision = QuadBlit::NextRevision();
    }
    outSource = QuadBlit::MakeSource(reinterpret_cast<const uint8_t*>(m_Column.Data()), 1, tall,
                                     QuadBlit::PixelLayout::RGB565());
    outSource.stretchWidth = wide;
    outSource.uniformRows = true;
    outSource.rowColors = m_Column.Data();
    outSource.pixelsPerMeter = PixelsPerMeter();
    outSource.revision = m_Revision;
    outPivotX = outPivotY = 0.5f;
    outTintR = outTintG = outTintB = 255;
    outTintA = shape->color.a;
    return true;
}

bool PlainComponent::GetContentVersion(uint32_t& outVersion) const
{
    outVersion = m_Revision;
    return m_Revision != 0;
}

bool PlainComponent::GetDrawKey(uint64_t& outKey) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->GetDrawKey(outKey);
}

uint32_t PlainComponent::GetPieceCount() const
{
    const Deki2D::ShapeComponent* shape = Shape();
    if (!shape || shape->color.a == 0 || shape->color.a == 255 || !HasStrip(Colour565(shape->color)))
    {
        return 0;
    }
    return static_cast<uint32_t>(Strips(Pixels(shape->width), kStripWide) * Strips(Pixels(shape->height), kStripTall));
}

void PlainComponent::GetPiecePlace(uint32_t index, float& outX, float& outY, int32_t& outSortingOrder) const
{
    // A little further than its corner, for all of them to fall on the same
    // side of a half pixel
    constexpr float kFurther = 0.125f;
    const Deki2D::ShapeComponent* shape = Shape();
    const int across = Strips(Pixels(shape->width), kStripWide);
    const int at = static_cast<int>(index);
    outX = (static_cast<float>(at % across * kStripWide) + kFurther) * OnePixel() - shape->width * 0.5f;
    outY = shape->height * 0.5f - (static_cast<float>(at / across * kStripTall) + kFurther) * OnePixel();
    outSortingOrder = sortingOrder;
}

bool PlainComponent::GetPieceExtents(uint32_t index, float& outWidth, float& outHeight) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    const int wide = Pixels(shape->width);
    const int across = Strips(wide, kStripWide);
    const int at = static_cast<int>(index);
    outWidth = static_cast<float>(std::min(kStripWide, wide - at % across * kStripWide)) * OnePixel();
    outHeight = static_cast<float>(std::min(kStripTall, Pixels(shape->height) - at / across * kStripTall)) * OnePixel();
    return true;
}

bool PlainComponent::RenderPieceContent(uint32_t index, const Deki::Object* /*owner*/, QuadBlit::Source& outSource,
                                        float& outPivotX, float& outPivotY, uint8_t& outTintR, uint8_t& outTintG,
                                        uint8_t& outTintB, uint8_t& outTintA)
{
    float wide = 0.0f;
    float tall = 0.0f;
    GetPieceExtents(index, wide, tall);
    outSource = QuadBlit::MakeSource(reinterpret_cast<const uint8_t*>(s_Strip.Data()), Pixels(wide), Pixels(tall),
                                     QuadBlit::PixelLayout::RGB565());
    outSource.stride = kStripWide * 2;
    outSource.pixelsPerMeter = PixelsPerMeter();
    outSource.revision = s_StripRevision;
    outPivotX = outPivotY = 0.0f;
    outTintR = outTintG = outTintB = 255;
    outTintA = Shape()->color.a;
    return true;
}

bool PlainComponent::GetPieceVersion(uint32_t /*index*/, uint32_t& outVersion) const
{
    outVersion = s_StripRevision;
    return true;
}

bool PlainComponent::GetPieceDrawKey(uint32_t index, uint64_t& outKey) const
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
    outKey = f.Value();
    return true;
}
