#pragma once

// Sizes of what is on a tile, in pixels.

#include "common/Style.h"

namespace Home
{

inline void SetSize(Deki2D::ShapeComponent* shape, float width, float height)
{
    if (shape)
    {
        shape->width = width * OnePixel();
        shape->height = height * OnePixel();
    }
}

inline void SetLetters(Deki2D::TextComponent* text, int pixels)
{
    if (text)
    {
        text->SetFontSize(pixels);
        text->height = static_cast<float>(pixels) * 1.4f * OnePixel();
    }
}

// In letters as large as there is room for, up to `most`
inline void Shrink(Deki2D::TextComponent* text, int most)
{
    constexpr int kLeast = 13;
    const float room = text->width * PixelsPerMeter();
    int size = most;
    text->SetFontSize(size);
    while (size > kLeast && static_cast<float>(text->GetTextWidth()) > room)
    {
        text->SetFontSize(--size);
    }
}

// An icon is as large as its object's scale says: its picture has 48 pixels
inline void SetIcon(Deki2D::SpriteComponent* icon, float pixels)
{
    if (icon)
    {
        const float scale = pixels / 48.0f;
        icon->GetOwner()->SetScale(scale, scale);
    }
}

}
