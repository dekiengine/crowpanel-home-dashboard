#include "common/CeramicLayersComponent.h"

#include "common/CeramicComponent.h"

#include <deki/Color.h>
#include <deki/Object.h>

CeramicComponent* CeramicLayersComponent::Tile() const
{
    if (!m_Tile && GetOwner() && GetOwner()->GetParent())
    {
        m_Tile = GetOwner()->GetParent()->GetComponent<CeramicComponent>();
    }
    return m_Tile;
}

bool CeramicLayersComponent::RenderContent(const Deki::Object* /*owner*/, QuadBlit::Source& /*outSource*/,
                                           float& /*outPivotX*/, float& /*outPivotY*/, uint8_t& /*outTintR*/,
                                           uint8_t& /*outTintG*/, uint8_t& /*outTintB*/, uint8_t& /*outTintA*/)
{
    // The tile draws itself then
    return false;
}

uint32_t CeramicLayersComponent::GetPieceCount() const
{
    const CeramicComponent* tile = Tile();
    return tile ? tile->LayerCount() : 0;
}

void CeramicLayersComponent::GetPiecePlace(uint32_t index, float& outX, float& outY, int32_t& outSortingOrder) const
{
    m_Tile->LayerPlace(index, outX, outY);
    outSortingOrder = sortingOrder;
}

bool CeramicLayersComponent::GetPieceExtents(uint32_t index, float& outWidth, float& outHeight) const
{
    m_Tile->LayerExtents(index, outWidth, outHeight);
    return true;
}

bool CeramicLayersComponent::RenderPieceContent(uint32_t index, const Deki::Object* /*owner*/,
                                                QuadBlit::Source& outSource, float& outPivotX, float& outPivotY,
                                                uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB,
                                                uint8_t& outTintA)
{
    outPivotX = outPivotY = 0.0f;
    Deki::Color tint{ 255, 255, 255, 255 };
    const bool any = m_Tile->RenderLayer(index, outSource, tint);
    outTintR = tint.r;
    outTintG = tint.g;
    outTintB = tint.b;
    outTintA = tint.a;
    return any;
}

bool CeramicLayersComponent::GetPieceVersion(uint32_t index, uint32_t& outVersion) const
{
    return m_Tile->LayerVersion(index, outVersion);
}

bool CeramicLayersComponent::GetPieceDrawKey(uint32_t index, uint64_t& outKey) const
{
    return m_Tile->LayerKey(index, outKey);
}
