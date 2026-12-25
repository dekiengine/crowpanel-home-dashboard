#pragma once

// The line round a tile in Deki: the outline of the ShapeComponent beside it,
// as four corners and four sides. The shape alone keeps a mask as large as the
// tile for it and makes a new one for every size, in each frame while a finger
// pulls at a corner; here nothing is made anew, and only the line is drawn.
// Nothing goes under such a one, or Deki draws that once for each piece.

#include "deki-rendering/RendererComponent.h"

#include <deki/reflection/Property.h>

#include <cstdint>

namespace Deki2D
{
class ShapeComponent;
}

DEKI_CATEGORY("App")
DEKI_DESCRIPTION(
    "The line round a rectangle with round corners, quick to draw at any size. It comes before the Shape Component, "
    "which gives it the size, the colour, the corners and the line.")
class OutlineComponent : public DekiRendering::RendererComponent
{
public:
    bool GetContentExtents(float& outWidth, float& outHeight) const override;
    bool RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX, float& outPivotY,
                       uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB, uint8_t& outTintA) override;
    bool GetContentVersion(uint32_t& outVersion) const override;
    bool GetDrawKey(uint64_t& outKey) const override;

    uint32_t GetPieceCount() const override;
    void GetPiecePlace(uint32_t index, float& outX, float& outY, int32_t& outSortingOrder) const override;
    bool GetPieceExtents(uint32_t index, float& outWidth, float& outHeight) const override;
    bool RenderPieceContent(uint32_t index, const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX,
                            float& outPivotY, uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB,
                            uint8_t& outTintA) override;
    bool GetPieceVersion(uint32_t index, uint32_t& outVersion) const override;
    bool GetPieceDrawKey(uint32_t index, uint64_t& outKey) const override;

private:
    // In pixels, from the corner at the top left
    struct Part
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    Deki2D::ShapeComponent* Shape() const;
    Part PartAt(uint32_t index) const;

    mutable Deki2D::ShapeComponent* m_Shape = nullptr;
    // One pixel of the line, which its sides are stretched from
    mutable uint16_t m_Colour = 0;
    mutable uint32_t m_Revision = 0;
};
