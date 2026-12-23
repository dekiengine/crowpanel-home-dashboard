#pragma once

// Placing the parts of what a large tile shows (LiveFaces), in pixels from the
// tile's top left corner.

#include "common/Style.h"

namespace Home
{

// As large as the tile, in pixels.
struct FaceFrame
{
    float width = 0.0f;
    float height = 0.0f;
    // The page is being changed: the tile's pencil is at its top left, and
    // nothing on it is to be pressed
    bool rests = false;

    bool operator==(const FaceFrame&) const = default;

    // Two tiles tall: there is room for all of it
    bool IsBig() const { return height > 200.0f; }

    // An object whose middle is there. A size that is odd wants a middle
    // between two pixels.
    void Put(Deki::Object* o, float x, float y) const
    {
        if (o)
        {
            o->SetLocalPosition((x - width * 0.5f) * OnePixel(), (height * 0.5f - y) * OnePixel());
        }
    }
    // A text from `left` to `right`, with its middle at that height.
    void Put(Deki2D::TextComponent* text, float left, float right, float y) const
    {
        if (text)
        {
            const float wide = std::max(16.0f, std::floor((right - left) * 0.5f) * 2.0f);
            text->width = wide * OnePixel();
            Put(text->GetOwner(), left + wide * 0.5f, y);
        }
    }
};

// An even number of pixels, so its middle is on a whole one.
inline float EvenPixels(float pixels)
{
    return std::floor(pixels * 0.5f) * 2.0f;
}

}
