#pragma once

// The drawing of a blind, a window or a door in the inspector: it opens and
// closes with the real one. The wall and what is outside are one picture; what
// moves is a smaller one over it, drawn again only while it moves.

#include "art/Painter.h"
#include "common/Parts.h"
#include "ha/Details.h"

#include <array>
#include <memory>
#include <optional>

namespace Deki2D
{
class Sprite;
class SpriteComponent;
}

namespace Home
{

class OpeningView
{
public:
    void Wire(const Parts& parts);

    // Another device's shows at once as it is; the same one's moves there.
    void Show(const std::optional<Opening>& opening, bool another);
    // In pixels of the scene
    void SetTall(int tall);
    void SetNight(bool night);
    void Update(float seconds);

private:
    void PaintWall();
    void PaintMoving();

    Deki2D::SpriteComponent* m_Wall = nullptr;
    Deki2D::SpriteComponent* m_Moving = nullptr;
    Deki2D::ShapeComponent* m_Back = nullptr;
    std::optional<Opening> m_Opening;
    int m_Tall = 0;
    bool m_Night = false;
    // 0 to 1
    float m_Open = 0.0f;
    float m_Slats = 0.0f;
    // As they were when it was drawn last
    float m_OpenDrawn = -1.0f;
    float m_SlatsDrawn = -1.0f;
    bool m_WallStale = true;
    Frame m_Around;
    std::unique_ptr<Deki2D::Sprite> m_WallSprite;
    // One shows while the other is drawn into
    std::array<std::unique_ptr<Deki2D::Sprite>, 2> m_Pages;
    int m_Shown = 0;
};

}
