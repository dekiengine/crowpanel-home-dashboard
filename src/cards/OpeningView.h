#pragma once

// The drawing of a blind, a window or a door in the inspector: it opens and
// closes with the real one. The wall and what is outside are one picture; what
// moves is a smaller one over it, drawn again only while it moves. Where it was
// sent shines faintly through it until it is there.

#include "art/Painter.h"
#include "common/Parts.h"
#include "ha/Details.h"

#include <array>
#include <memory>
#include <optional>
#include <vector>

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
    void PaintGoal();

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
    // Where it goes, 0 to 1, and how much of that shows
    float m_Goal = 0.0f;
    float m_Shine = 0.0f;
    float m_ShineDrawn = 0.0f;
    bool m_GoalStale = true;
    // The pixels of what moves, as they will be there
    std::vector<uint16_t> m_There;
    bool m_WallStale = true;
    Frame m_Around;
    std::unique_ptr<Deki2D::Sprite> m_WallSprite;
    // One shows while the other is drawn into
    std::array<std::unique_ptr<Deki2D::Sprite>, 2> m_Pages;
    int m_Shown = 0;
};

}
