#pragma once

// A page's backdrop in Deki: the plain rectangle of the ShapeComponent beside
// it, filled from one column of its colour. The shape alone keeps a mask as
// large as the screen for it, half a megabyte for each page. One that shows
// through is blended by the chip, which reads all of what it blends: it is laid
// in strips then, all of them the same one. Such a one has nothing under it, or
// Deki draws that once for each strip.

#include "deki-rendering/RendererComponent.h"

#include <deki/providers/Buffer.h>
#include <deki/reflection/Property.h>

#include <cstdint>

namespace Deki2D
{
class ShapeComponent;
}

DEKI_CATEGORY("App")
DEKI_DESCRIPTION(
    "A plain rectangle without round corners, as large as a page and with next to no memory. It comes before "
    "the Shape Component, which gives it the size and the colour.")
class PlainComponent : public DekiRendering::RendererComponent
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
    Deki2D::ShapeComponent* Shape() const;

    mutable Deki2D::ShapeComponent* m_Shape = nullptr;
    Deki::Buffer<uint16_t> m_Column;
    int m_Tall = 0;
    uint16_t m_Colour = 0;
    uint32_t m_Revision = 0;
};
