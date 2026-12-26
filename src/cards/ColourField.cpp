#include "cards/ColourField.h"

#include "InputCollider.h"
#include "SpriteComponent.h"
#include "art/ColourPaint.h"
#include "common/Glaze.h"
#include "common/Style.h"

#include <deki/providers/Memory.h>

#include <algorithm>
#include <utility>

namespace Home
{

namespace
{
constexpr int kWide = 324;
constexpr float kRound = 18.0f;
// The grip stays inside of the field at its edges
constexpr float kInset = 23.0f;
}

void ColourField::Wire(const Parts& parts, std::function<void(const Swatch&)> picked)
{
    m_Picked = std::move(picked);
    m_Part = parts.Find("Insp colours");
    m_Field = parts.Get<Deki2D::SpriteComponent>("Insp colours field");
    m_Ring = parts.Get<Deki2D::ShapeComponent>("Insp colours ring");
    m_Dot = parts.Get<Deki2D::ShapeComponent>("Insp colours dot");
    m_Hit = m_Part ? m_Part->GetComponent<DekiInput::InputCollider>() : nullptr;
    if (!m_Hit)
    {
        return;
    }
    parts.AtGate(m_Hit);
    m_Hit->onPointerDown.push_back(
        [this](float x, float y)
        {
            m_Held = true;
            Take(x, y);
        });
    m_Hit->onPointerMove.push_back(
        [this](float x, float y)
        {
            if (m_Held)
            {
                Take(x, y);
            }
        });
    m_Hit->onPointerUp.push_back([this](float, float) { m_Held = false; });
}

void ColourField::Show(const std::optional<Swatch>& colour)
{
    if (m_Held)
    {
        return;
    }
    m_Colour = colour;
    PutRing();
}

void ColourField::Dim(bool dim)
{
    if (m_Field)
    {
        m_Field->tintColor = WithAlpha(kWhite, dim ? 0.3f : 1.0f);
    }
    if (m_Dot && m_Colour)
    {
        const Deki::Color own = HueToColour(m_Colour->hue, m_Colour->saturation);
        m_Dot->color = dim ? Asleep(own) : own;
    }
}

void ColourField::SetTall(int tall)
{
    if (tall == m_Tall)
    {
        return;
    }
    m_Tall = tall;
    if (m_Hit)
    {
        m_Hit->height = static_cast<float>(tall) * OnePixel();
    }
    Paint();
    PutRing();
}

void ColourField::Take(float x, float y)
{
    if (m_Tall == 0)
    {
        return;
    }
    const float px = OnePixel();
    const float across = (x - m_Part->GetWorldX()) / (static_cast<float>(kWide) - 2.0f * kInset) / px + 0.5f;
    const float down = 0.5f - (y - m_Part->GetWorldY()) / (static_cast<float>(m_Tall) - 2.0f * kInset) / px;
    const Swatch colour = ColourAt(across, down);
    if (colour == m_Colour)
    {
        return;
    }
    m_Colour = colour;
    PutRing();
    m_Picked(colour);
}

void ColourField::PutRing()
{
    SetShown(ObjectOf(m_Ring), m_Colour.has_value());
    if (!m_Ring || !m_Dot || !m_Colour)
    {
        return;
    }
    const ColourPlace place = PlaceOf(*m_Colour);
    const float px = OnePixel();
    m_Ring->GetOwner()->SetLocalPosition(
        WholePixels((place.across - 0.5f) * (static_cast<float>(kWide) - 2.0f * kInset) * px),
        WholePixels((0.5f - place.down) * (static_cast<float>(m_Tall) - 2.0f * kInset) * px));
    m_Dot->color = HueToColour(m_Colour->hue, m_Colour->saturation);
}

void ColourField::Paint()
{
    if (!m_Field)
    {
        return;
    }
    constexpr size_t kEach = 3;
    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->data = static_cast<uint8_t*>(
        Deki::Memory::Allocate(static_cast<size_t>(kWide) * m_Tall * kEach, Deki::Memory::External));
    if (!sprite->data)
    {
        return;
    }
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    sprite->width = kWide;
    sprite->height = m_Tall;
    sprite->format = Deki::Texture2D::TextureFormat::RGB565A8;
    sprite->hasTransparency = false;
    sprite->hasAlpha = true;
    PaintColours(sprite->data, kWide, m_Tall, kRound, kInset);
    PressIn(sprite->data, kWide, m_Tall, kRound, Rgb{ kGroove.r, kGroove.g, kGroove.b });
    m_Field->sprite = sprite.get();
    m_Sprite = std::move(sprite);
}

}
