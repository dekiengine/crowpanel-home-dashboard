#pragma once

// The layers of a tile that is cut from the plate (CeramicComponent), on a
// child of the tile with nothing under it: Deki draws what is under an object
// once for each of its pieces.

#include "deki-rendering/RendererComponent.h"

#include <deki/reflection/Property.h>

#include <cstdint>

class CeramicComponent;

DEKI_CATEGORY("App")
DEKI_DESCRIPTION(
    "Draws the Ceramic Component of the object it is under where that is large: the ceramic, its edge, its "
    "shadow and its shine. It has to come before all else under it, and have nothing under itself.")
class CeramicLayersComponent : public DekiRendering::RendererComponent
{
public:
    bool RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX, float& outPivotY,
                       uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB, uint8_t& outTintA) override;

    uint32_t GetPieceCount() const override;
    void GetPiecePlace(uint32_t index, float& outX, float& outY, int32_t& outSortingOrder) const override;
    bool GetPieceExtents(uint32_t index, float& outWidth, float& outHeight) const override;
    bool RenderPieceContent(uint32_t index, const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX,
                            float& outPivotY, uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB,
                            uint8_t& outTintA) override;
    bool GetPieceVersion(uint32_t index, uint32_t& outVersion) const override;
    bool GetPieceDrawKey(uint32_t index, uint64_t& outKey) const override;

private:
    CeramicComponent* Tile() const;

    mutable CeramicComponent* m_Tile = nullptr;
};
