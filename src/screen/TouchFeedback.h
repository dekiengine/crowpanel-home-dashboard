#pragma once

// What a touch looks like: a ripple where it lands, and buttons that give a
// little and light up while held.

#include "common/Parts.h"
#include "common/Style.h"

#include <array>
#include <optional>
#include <vector>

namespace Home
{

class TouchFeedback
{
public:
    void Wire(const Parts& parts);
    // `button` gives and lights up its `shape` while held.
    void AddPress(Deki2D::ButtonComponent* button, Deki2D::ShapeComponent* shape);
    // The size `shape` has at rest, for one that changes it.
    void SetSize(Deki2D::ShapeComponent* shape, float width, float height);
    // A ripple at `at`, in the scene, drawn from the next frame.
    void Ripple(Point at) { m_RippleDue = at; }
    // Last in the frame: it lights what is held over the colours set this frame.
    void Update(float seconds);

private:
    struct Press
    {
        Deki2D::ButtonComponent* button = nullptr;
        Deki2D::ShapeComponent* shape = nullptr;
        // The shape's size at rest. A press shrinks the shape alone, so the
        // label and icon on it stay crisp.
        float width = 0.0f;
        float height = 0.0f;
        // Its colour before the press lit it
        Deki::Color rest;
        // The lit colour the press gave it
        Deki::Color shown;
        bool lit = false;
        // How far in: 0 at rest, 1 pressed
        float in = 0.0f;
        float velocity = 0.0f;
        // At rest, and its shape at its size
        bool settled = false;
    };

    void UpdateRipples(float seconds);
    void UpdateSprings(float seconds);
    void UpdateLight();

    std::vector<Press> m_Presses;
    static constexpr int kRipples = 5;
    std::array<Fading, kRipples> m_Ripples{};
    size_t m_NextRipple = 0;
    std::optional<Point> m_RippleDue;
};

}
