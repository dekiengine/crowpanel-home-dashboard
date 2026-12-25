#include "common/PlainComponent.h"

#include "ShapeComponent.h"
#include "common/Style.h"

#include <algorithm>
#include <cmath>

using namespace Home;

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
    const auto pixels = [](float meters) { return static_cast<int>(std::lround(meters * PixelsPerMeter())); };
    const int wide = pixels(shape->width);
    const int tall = pixels(shape->height);
    if (wide < 1 || tall < 1)
    {
        return false;
    }
    const auto colour =
        static_cast<uint16_t>(shape->color.r >> 3 << 11 | shape->color.g >> 2 << 5 | shape->color.b >> 3);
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
