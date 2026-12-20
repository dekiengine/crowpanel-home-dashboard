#pragma once

// What rows in a scroll need each frame.

#include "ClipComponent.h"
#include "InputCollider.h"
#include "common/Style.h"

#include <algorithm>
#include <cmath>

namespace Home
{

// A touch does not know what the window cuts off: a row scrolled half out
// of it would take taps meant for what is there.
inline void CutHit(DekiInput::InputCollider* hit, const Deki2D::ClipComponent& clip)
{
    if (!hit)
    {
        return;
    }
    const float middle = clip.GetOwner()->GetWorldY();
    const float y = hit->GetOwner()->GetWorldY();
    const float above = (y + hit->height * 0.5f) - (middle + clip.height * 0.5f);
    const float below = (middle - clip.height * 0.5f) - (y - hit->height * 0.5f);
    hit->paddingTop = -std::max(0.0f, above);
    hit->paddingBottom = -std::max(0.0f, below);
}

// Keeps what is on a row on whole pixels: the scroll puts the row between
// two, and its texts would blur.
inline void KeepSharp(const Deki::Object* slot, Deki::Object* body)
{
    const float y = slot->GetWorldY();
    const float off = WholePixels(y) - y;
    if (std::fabs(body->GetY() - off) > 0.0001f)
    {
        body->SetLocalPosition(0.0f, off);
    }
}

}
