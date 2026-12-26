#pragma once

// The colours of the panel: one of its tiles and one of its buttons, each from
// six or of somebody's own. The whole panel changes with a tap, and what is
// beside them shows how it looks.

#include "common/Look.h"
#include "common/Parts.h"
#include "setup/SetupScreens.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace Deki2D
{
class ShapeComponent;
class Sprite;
class SpriteComponent;
}  // namespace Deki2D
namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class ColourScreens
{
public:
    explicit ColourScreens(SetupScreens& screens)
        : m_Screens(screens)
    {
    }
    ~ColourScreens();

    // `changed`: `choice` is another one, and is to be seen
    void Wire(const Parts& parts, ThemeChoice& choice, std::function<void()> changed);
    void Show(SetupView& view);
    // The setup shows a screen of this kind now
    void Shows(SetupView::Kind kind);
    void Update();

private:
    // The tiles, and the buttons
    static constexpr size_t kRows = 2;
    // Those there are, and one's own
    static constexpr size_t kEach = kTileColours.size() + 1;

    struct Piece
    {
        Deki2D::ShapeComponent* shape = nullptr;
        Deki::Object* ring = nullptr;
        Deki2D::SpriteComponent* tick = nullptr;
    };

    Rgb& Chosen(size_t row) const { return row == 0 ? m_Choice->tile : m_Choice->button; }
    void Pick(size_t row, size_t piece);
    void Change(size_t row, const Rgb& colour);
    void PutPieces();
    // All colours, to find one's own with a finger
    void ShowOwn(SetupView& view, size_t row);
    void PaintField();
    void Take(float x, float y);
    void PutRing();

    SetupScreens& m_Screens;
    ThemeChoice* m_Choice = nullptr;
    std::function<void()> m_Changed;
    Deki::Object* m_Part = nullptr;
    Deki::Object* m_Cards = nullptr;
    std::array<std::array<Piece, kEach>, kRows> m_Pieces{};

    Deki::Object* m_Own = nullptr;
    Deki2D::SpriteComponent* m_Field = nullptr;
    DekiInput::InputCollider* m_Hit = nullptr;
    Deki2D::ShapeComponent* m_Ring = nullptr;
    Deki2D::ShapeComponent* m_Dot = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_Sprite;
    // The row whose own colour is looked for
    std::optional<size_t> m_OwnRow;
    bool m_Held = false;
    // Where the finger is, with the next frame
    std::optional<Rgb> m_Next;
};

}  // namespace Home
