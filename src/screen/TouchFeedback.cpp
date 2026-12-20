#include "screen/TouchFeedback.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Home
{

void TouchFeedback::Wire(const Parts& parts)
{
    for (int i = 0; i < kRipples; ++i)
    {
        m_Ripples[i].shape = parts.Get<Deki2D::ShapeComponent>(std::format("Ripple {}", i));
        Unhide(m_Ripples[i].shape);
    }
}

void TouchFeedback::AddPress(Deki2D::ButtonComponent* button, Deki2D::ShapeComponent* shape)
{
    if (button && shape)
    {
        m_Presses.push_back({ .button = button,
                              .shape = shape,
                              .width = shape->width,
                              .height = shape->height,
                              .rest = shape->color,
                              .shown = shape->color });
    }
}

void TouchFeedback::SetSize(Deki2D::ShapeComponent* shape, float width, float height)
{
    shape->width = width;
    shape->height = height;
    for (Press& p : m_Presses)
    {
        if (p.shape == shape)
        {
            p.width = width;
            p.height = height;
        }
    }
}

void TouchFeedback::Update(float seconds)
{
    UpdateRipples(seconds);
    UpdateSprings(seconds);
    UpdateLight();
}

// A ring that spreads and fades.
void TouchFeedback::UpdateRipples(float seconds)
{
    if (m_RippleDue)
    {
        Fading& ripple = m_Ripples[m_NextRipple];
        m_NextRipple = (m_NextRipple + 1) % m_Ripples.size();
        if (ripple.shape)
        {
            ripple.t = 0.0f;
            ripple.shape->GetOwner()->SetWorldPosition(m_RippleDue->x, m_RippleDue->y);
        }
        m_RippleDue.reset();
    }
    for (Fading& ripple : m_Ripples)
    {
        if (!ripple.shape || ripple.t >= 1.0f)
        {
            continue;
        }
        ripple.t = std::min(1.0f, ripple.t + seconds / 0.5f);
        const float e = EaseOut(ripple.t);
        const float size = WholePixels(0.6f + 4.6f * e);
        ripple.shape->width = size;
        ripple.shape->height = size;
        ripple.shape->color = WithAlpha(kWhite, ripple.t >= 1.0f ? 0.0f : (1.0f - e) * 0.45f);
    }
}

// Buttons give a little when pressed, and spring back. Only the shape
// shrinks, by whole pixels: scaling the button would scale its label and
// icon too, and text drawn at 0.95 loses columns of pixels.
void TouchFeedback::UpdateSprings(float seconds)
{
    // The spring in fixed small steps: one big step of a slow frame would throw it off.
    constexpr float kStep = 1.0f / 240.0f;
    constexpr float kStiffness = 900.0f;
    constexpr float kDamping = 38.0f;
    const int steps = static_cast<int>(std::ceil(std::min(seconds, 0.1f) / kStep));
    const float px = OnePixel();
    for (Press& p : m_Presses)
    {
        const float goal = p.button->GetState() == Deki2D::ButtonState::Pressed ? 1.0f : 0.0f;
        if (goal == 0.0f && p.in == 0.0f && p.velocity == 0.0f && p.settled)
        {
            // Most of them, most of the time
            continue;
        }
        for (int k = 0; k < steps; ++k)
        {
            p.velocity += ((goal - p.in) * kStiffness - p.velocity * kDamping) * kStep;
            p.in += p.velocity * kStep;
        }
        p.in = std::clamp(p.in, -0.5f, 1.5f);
        if (goal == 0.0f && std::fabs(p.in) < 0.01f && std::fabs(p.velocity) < 0.05f)
        {
            p.in = 0.0f;
            p.velocity = 0.0f;
        }
        // In by up to 3 pixels a side, in whole pixels both ways.
        const float in = std::round(p.in * 3.0f) * 2.0f * px;
        p.shape->width = std::max(px, p.width - in);
        p.shape->height = std::max(px, p.height - in);
        p.settled = goal == 0.0f && p.in == 0.0f && p.velocity == 0.0f;
    }
}

// Held buttons light up a little.
void TouchFeedback::UpdateLight()
{
    for (Press& p : m_Presses)
    {
        // Lit from the colour it had before the press, once: lit from the
        // colour it has, a button held or pressed again and again went white.
        if (p.button->GetState() == Deki2D::ButtonState::Pressed)
        {
            if (!p.lit || p.shape->color != p.shown)
            {
                // First frame of the press, or the colour was set anew
                p.rest = p.shape->color;
            }
            p.shown = Lighter(p.rest, 22);
            p.shape->color = p.shown;
            p.lit = true;
        }
        else if (p.lit)
        {
            // Back to rest, unless the press set a new colour (a light switched).
            if (p.shape->color == p.shown)
            {
                p.shape->color = p.rest;
            }
            p.lit = false;
        }
    }
}

}
