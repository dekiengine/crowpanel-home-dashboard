#pragma once

// Glazed ceramic in Deki: it draws the shape of the ShapeComponent beside it,
// at that one's size, corners and colour, as a tile of the panel's material
// instead of a flat face. Whatever sizes, colours or fades the shape does so
// with the ceramic; in the editor too.
//
// A large tile is cut from one plate as large as the screen, where it lies when
// its page opens, and only its corners are painted for it (Glaze.h). It is drawn
// in layers then, by the CeramicLayersComponent on a child of its own.

#include "common/Glaze.h"

#include "deki-rendering/RendererComponent.h"

#include <deki/Color.h>
#include <deki/reflection/Property.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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

    DEKI_TOOLTIP("Of what is carved only the shade at its walls and the light on its edge: it lies over what fills it, "
                 "such as the coloured part of a slider.")
    DEKI_EXPORT
    bool shade = false;

    DEKI_TOOLTIP("Of a shade only what the upper edge throws, gone at its foot: it goes with the end of what fills a "
                 "slider.")
    DEKI_EXPORT
    bool brow = false;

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

    // How far under its place it is for a moment, as it slides onto it: it is
    // cut from the plate as it lies there.
    void SetLift(float lift) { m_Lift = lift; }

    // For the layers: how many there are now, none where it is painted whole,
    // and each as RendererComponent has it for a piece
    uint32_t LayerCount() const;
    void LayerPlace(uint32_t index, float& outX, float& outY) const;
    void LayerExtents(uint32_t index, float& outWidth, float& outHeight) const;
    bool RenderLayer(uint32_t index, QuadBlit::Source& outSource, Deki::Color& outTint);
    bool LayerVersion(uint32_t index, uint32_t& outVersion) const;
    bool LayerKey(uint32_t index, uint64_t& outKey) const;

    // Paints the largest of what is not on the screen yet and has no piece, so
    // that the page it is on opens at once; false when there is none left or no
    // room. Takes up to a few frames: for when nobody is at the panel.
    static bool PaintAhead();

    // Which pieces were painted before the last start, as Learned() gave them:
    // PaintAhead has them ready before somebody opens the page they are on.
    // Those of other colours than the panel has now are left out.
    static void Remember(std::string_view pieces);
    // All that were needed so far, to be kept for the next start; none while
    // there is nothing new. Forgotten with the colours they were for.
    static std::optional<std::string> Learned();
    static void ForgetLearned();

    // The tiles kept for the pages that are away. They are put together again
    // when they are back.
    static void DropKept();

    // Every frame: what is away now is cut anew when it is back, as it may lie
    // somewhere else then. What stays keeps its place of the plate when it is
    // moved. One that is on the screen, and stays as it is, has its layers put
    // together to one picture: many small ones take long to draw where all moves.
    static void LookAround();

    // A painted piece. All that look the same show the same one, and it is kept
    // for a while when nobody does: painting takes longer than a frame has.
    struct Piece;
    // All layers of one tile as one picture, or of more that look the same
    struct Whole;

private:
    Deki2D::ShapeComponent* Shape() const;
    // Whether there is a child to draw its layers
    bool Layered() const;
    bool OnPage() const { return pageBelow > 0 && !carved; }
    // Where on the tile
    Home::GlazePart LayerArea(uint32_t index) const;
    bool Bake(const Deki2D::ShapeComponent& shape);
    void LetGo();
    // Whether that could be done, or needs no doing
    bool PutTogether();
    // It is kept for a while, for when the page is back
    void DropWhole() const;
    // Room for `bytes` more: the pieces nobody shows go, the oldest first, and
    // then those of what is not on the screen
    static void MakeRoom(size_t bytes);
    // The piece that nobody shows for longest; false for none
    static bool DropOldest();
    static void Drop(size_t index);
    // Every frame: what was painted for the colours before goes, and the copies
    // made for drawing when the board's memory runs low
    static void DropOld();
    static void LeaveRoom();

    mutable Deki2D::ShapeComponent* m_Shape = nullptr;
    Piece* m_Piece = nullptr;
    // The sides of one that is cut, and the shine on it, which others share
    Piece* m_Frame = nullptr;
    Piece* m_Shine = nullptr;
    // Where on the plate it lies, once it is on the screen
    mutable Home::GlazeSpot m_Spot{};
    mutable bool m_Away = true;
    mutable int8_t m_Layered = -1;
    // What it is drawn as this frame; none for what is painted whole
    mutable std::vector<Home::GlazeCut> m_Cuts;
    mutable uint64_t m_CutsFor = 0;
    mutable Whole* m_Whole = nullptr;
    float m_Lift = 0.0f;
    // Of which look its layers were when it was last seen to
    uint64_t m_SeenAs = 0;
    // There was no memory for its pieces: it is flat
    mutable bool m_Flat = false;
};
