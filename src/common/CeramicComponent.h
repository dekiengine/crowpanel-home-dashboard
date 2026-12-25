#pragma once

// Glazed ceramic in Deki: it draws the shape of the ShapeComponent beside it,
// at that one's size, corners and colour, as a tile of the panel's material
// instead of a flat face. Whatever sizes, colours or fades the shape does so
// with the ceramic; in the editor too.

#include "deki-rendering/RendererComponent.h"

#include <deki/reflection/Property.h>

#include <cstdint>

namespace Deki2D
{
class ShapeComponent;
}

DEKI_CATEGORY("App")
DEKI_DESCRIPTION("Glazed ceramic: speckles, a soft light and a shadow, on the shape of the Shape Component beside it. "
                 "It comes before the Shape Component, which gives it the size, the corners and the colour.")
class CeramicComponent : public DekiRendering::RendererComponent
{
public:
    DEKI_TOOLTIP("Which part of the speckles it shows, so that two tiles side by side are not alike. 0 picks one.")
    DEKI_EXPORT
    int speckles = 0;

    DEKI_TOOLTIP("Pressed into the ceramic instead of laid on it: what a slider or a dial runs in.")
    DEKI_EXPORT
    bool carved = false;

    DEKI_TOOLTIP(
        "How many pixels of the plain page are free under it, for its shadow. The page is then painted behind it, "
        "which is quicker to draw. 0 where it lies on anything else, or moves over other things.")
    DEKI_EXPORT
    int pageBelow = 0;

    CeramicComponent();
    ~CeramicComponent() override;

    bool GetContentExtents(float& outWidth, float& outHeight) const override;
    bool RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX, float& outPivotY,
                       uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB, uint8_t& outTintA) override;
    bool GetContentVersion(uint32_t& outVersion) const override;
    bool GetDrawKey(uint64_t& outKey) const override;

    // Paints the largest of what is not on the screen yet and has no piece, so
    // that the page it is on opens at once; false when there is none left or no
    // room. Takes up to a few frames: for when nobody is at the panel.
    static bool PaintAhead();

    // A painted piece. All that look the same show the same one, and it is kept
    // for a while when nobody does: painting takes longer than a frame has.
    struct Piece;

private:
    Deki2D::ShapeComponent* Shape() const;
    bool OnPage() const { return pageBelow > 0 && !carved; }
    bool Bake(const Deki2D::ShapeComponent& shape);
    // The kept piece that looks as this one has to, if there is one
    Piece* Kept(const Deki2D::ShapeComponent& shape) const;
    void LetGo();
    // Room for `bytes` more: the pieces nobody shows go, the oldest first, and
    // then those of what is not on the screen
    static void MakeRoom(size_t bytes);

    mutable Deki2D::ShapeComponent* m_Shape = nullptr;
    Piece* m_Piece = nullptr;
};
