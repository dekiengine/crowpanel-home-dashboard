#pragma once

// Whose a finger is, where one thing lies over another. A touch reaches all
// that is under it, and the first to claim it (InputDispatch) is the only one
// that still gets it: what is covered must not.

#include "ArcComponent.h"
#include "FocusSystem.h"
#include "InputCollider.h"
#include "InputDispatch.h"

#include <deki/Object.h>

namespace Home
{

// What catches the drags of a page that scrolls, `width` wide. The scroll
// claims a finger that moved a little up or down, also one that is on a slider
// in a popup over the page: so nothing is caught while it lies under one.
inline void CatchDrags(DekiInput::InputCollider& hit, float width)
{
    constexpr float kNowhere = -1.0f;
    hit.width = Deki2D::FocusSystem::IsInputBlocked(hit.GetOwner()) ? kNowhere : width;
}

// The finger that came down on `bar` is `owner`'s alone, unless the bar lies
// under a popup and the finger is on that.
inline void ClaimOn(const DekiInput::InputCollider& bar, void* owner)
{
    if (!Deki2D::FocusSystem::IsInputBlocked(bar.GetOwner()))
    {
        DekiInput::InputDispatch::ClaimGesture(owner);
    }
}

// A dial does not turn by more than half at once, so that a drag cannot jump
// over its gap. A finger that comes down far from its knob would turn it to the
// wrong end by that, and keep it there: from the middle no place is too far.
inline void TurnsToTouch(Deki2D::ArcComponent& dial, DekiInput::InputCollider& hit)
{
    // Before the dial's own, whichever was added first
    hit.onPointerDown.insert(hit.onPointerDown.begin(),
                             [&dial](float, float)
                             {
                                 if (!Deki2D::FocusSystem::IsInputBlocked(dial.GetOwner()))
                                 {
                                     // Between two steps: also the middle one is then a change
                                     const float middle = (dial.minValue + dial.maxValue) * 0.5f;
                                     dial.SetValue(middle + dial.step * 0.25f);
                                 }
                             });
}

}  // namespace Home
