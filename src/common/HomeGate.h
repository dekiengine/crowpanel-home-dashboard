#pragma once

// What changes the home takes no touch while the home cannot be reached: it
// stays as it is under the finger, and the panel says why. One gate for all of
// them, which Parts::HomeButton and Parts::AtGate put behind it. What only shows
// something, or is of the panel alone, is not at it.

#include "InputCollider.h"

#include <functional>
#include <vector>

namespace Home
{

class HomeGate
{
public:
    // Somebody touched what is shut.
    void OnTouch(std::function<void()> told) { m_Told = std::move(told); }
    // `hit` takes touches only while the gate is open. `slides`: what a finger
    // is drawn over is answered as soon as it is touched; a button only when it
    // is let go of, as the page may be scrolled with that finger.
    void Add(DekiInput::InputCollider* hit, bool slides);
    // A finger on one of them is let go of when it shuts.
    void Shut(bool shut);
    bool IsShut() const { return m_Shut; }
    // Every frame: a page can open for the first time while it is shut, and what
    // is on it asks for touches only then
    void Update();

private:
    struct Kept
    {
        DekiInput::InputCollider* hit = nullptr;
        bool slides = false;
        // What a touch begins on it, while that is taken away
        std::vector<DekiInput::InputCollider::PointerCallback> down{};
        // `down` is taken away, and the gate's own is in its place
        bool away = false;
        bool touched = false;
    };
    void TakeAway(size_t which);

    std::vector<Kept> m_All;
    std::function<void()> m_Told;
    bool m_Shut = false;
};

}
