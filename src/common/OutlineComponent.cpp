#include "common/OutlineComponent.h"

#include "ShapeComponent.h"
#include "ShapeMask.h"
#include "common/Style.h"
#include "deki-rendering/Fingerprint.h"

#include <deki/providers/Buffer.h>

#include <algorithm>
#include <cmath>

using namespace Home;

namespace
{
constexpr uint32_t kCorners = 4;
constexpr uint32_t kPieces = 8;

// The four corners, side by side as a small ring: the same for all that have
// the same round and the same line
struct Ring
{
    Deki::Buffer<uint8_t> mask;
    int round = 0;
    int line = 0;
    uint32_t revision = 0;
};
Ring s_Ring;

int Pixels(float meters)
{
    return static_cast<int>(std::lround(meters * PixelsPerMeter()));
}

bool HasRing(int round, int line)
{
    if (s_Ring.mask && s_Ring.round == round && s_Ring.line == line)
    {
        return true;
    }
    const int side = 2 * round;
    if (!s_Ring.mask.Allocate(static_cast<size_t>(side) * static_cast<size_t>(side), Deki::Memory::External))
    {
        s_Ring = {};
        return false;
    }
    Deki2D::ShapeMaskParams params;
    params.width = params.height = static_cast<float>(side);
    params.cornerRadius = static_cast<float>(round);
    params.lineWidth = static_cast<float>(line);
    Deki2D::BakeShapeMask(s_Ring.mask.Data(), side, side, side, params);
    s_Ring.round = round;
    s_Ring.line = line;
    s_Ring.revision = QuadBlit::NextRevision();
    return true;
}
}  // namespace

Deki2D::ShapeComponent* OutlineComponent::Shape() const
{
    if (!m_Shape && GetOwner())
    {
        m_Shape = GetOwner()->GetComponent<Deki2D::ShapeComponent>();
    }
    return m_Shape;
}

bool OutlineComponent::GetContentExtents(float& outWidth, float& outHeight) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->GetContentExtents(outWidth, outHeight);
}

// Too small for its corners, or no memory for them
bool OutlineComponent::RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX,
                                     float& outPivotY, uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB,
                                     uint8_t& outTintA)
{
    Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->color.a > 0 &&
           shape->RenderContent(owner, outSource, outPivotX, outPivotY, outTintR, outTintG, outTintB, outTintA);
}

bool OutlineComponent::GetContentVersion(uint32_t& outVersion) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->GetContentVersion(outVersion);
}

bool OutlineComponent::GetDrawKey(uint64_t& outKey) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    return shape && shape->GetDrawKey(outKey);
}

uint32_t OutlineComponent::GetPieceCount() const
{
    const Deki2D::ShapeComponent* shape = Shape();
    if (!shape || shape->color.a == 0)
    {
        return 0;
    }
    const int round = Pixels(shape->cornerRadius);
    const int line = Pixels(shape->lineWidth);
    if (line < 1 || round < line || std::min(Pixels(shape->width), Pixels(shape->height)) <= 2 * round ||
        !HasRing(round, line))
    {
        return 0;
    }
    const auto colour =
        static_cast<uint16_t>(shape->color.r >> 3 << 11 | shape->color.g >> 2 << 5 | shape->color.b >> 3);
    if (m_Revision == 0 || m_Colour != colour)
    {
        m_Colour = colour;
        m_Revision = QuadBlit::NextRevision();
    }
    return kPieces;
}

// The corners first, from the top left and row by row; then the sides: at the
// top, at the foot, at the left and at the right.
OutlineComponent::Part OutlineComponent::PartAt(uint32_t index) const
{
    const Deki2D::ShapeComponent* shape = Shape();
    const int w = Pixels(shape->width);
    const int h = Pixels(shape->height);
    const int round = s_Ring.round;
    const int line = s_Ring.line;
    if (index < kCorners)
    {
        return { index % 2 == 0 ? 0 : w - round, index < 2 ? 0 : h - round, round, round };
    }
    switch (index - kCorners)
    {
        case 0: return { round, 0, w - 2 * round, line };
        case 1: return { round, h - line, w - 2 * round, line };
        case 2: return { 0, round, line, h - 2 * round };
        default: return { w - line, round, line, h - 2 * round };
    }
}

void OutlineComponent::GetPiecePlace(uint32_t index, float& outX, float& outY, int32_t& outSortingOrder) const
{
    // A little further than its corner, for all of them to fall on the same
    // side of a half pixel
    constexpr float kFurther = 0.125f;
    const Deki2D::ShapeComponent* shape = Shape();
    const Part part = PartAt(index);
    outX = (static_cast<float>(part.x) + kFurther) * OnePixel() - shape->width * 0.5f;
    outY = shape->height * 0.5f - (static_cast<float>(part.y) + kFurther) * OnePixel();
    outSortingOrder = sortingOrder;
}

bool OutlineComponent::GetPieceExtents(uint32_t index, float& outWidth, float& outHeight) const
{
    const Part part = PartAt(index);
    outWidth = static_cast<float>(part.width) * OnePixel();
    outHeight = static_cast<float>(part.height) * OnePixel();
    return true;
}

bool OutlineComponent::RenderPieceContent(uint32_t index, const Deki::Object* /*owner*/, QuadBlit::Source& outSource,
                                          float& outPivotX, float& outPivotY, uint8_t& outTintR, uint8_t& outTintG,
                                          uint8_t& outTintB, uint8_t& outTintA)
{
    const Deki2D::ShapeComponent* shape = Shape();
    const Part part = PartAt(index);
    outPivotX = outPivotY = 0.0f;
    outTintA = shape->color.a;
    if (index < kCorners)
    {
        const int side = 2 * s_Ring.round;
        const int at = (index < 2 ? 0 : s_Ring.round * side) + (index % 2 == 0 ? 0 : s_Ring.round);
        outSource =
            QuadBlit::MakeSource(s_Ring.mask.Data() + at, part.width, part.height, QuadBlit::PixelLayout::Alpha8());
        outSource.stride = side;
        outTintR = shape->color.r;
        outTintG = shape->color.g;
        outTintB = shape->color.b;
    }
    else
    {
        outSource =
            QuadBlit::MakeSource(reinterpret_cast<const uint8_t*>(&m_Colour), 1, 1, QuadBlit::PixelLayout::RGB565());
        outSource.stride = 2;
        outSource.stretchWidth = part.width;
        outSource.stretchHeight = part.height;
        outTintR = outTintG = outTintB = 255;
    }
    outSource.pixelsPerMeter = PixelsPerMeter();
    GetPieceVersion(index, outSource.revision);
    return true;
}

bool OutlineComponent::GetPieceVersion(uint32_t index, uint32_t& outVersion) const
{
    outVersion = index < kCorners ? s_Ring.revision : m_Revision;
    return true;
}

bool OutlineComponent::GetPieceDrawKey(uint32_t index, uint64_t& outKey) const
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
    f.Add(s_Ring.revision);
    f.Add(m_Revision);
    outKey = f.Value();
    return true;
}
