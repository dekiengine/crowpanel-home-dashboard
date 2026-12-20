#pragma once

// Draws smooth flat shapes into a picture in memory: polygons, boxes with round
// corners, discs, each in one colour or one that changes from top to bottom. It
// draws while things move on a board, so it takes care to be quick.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Home
{

struct Rgb
{
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    bool operator==(const Rgb&) const = default;
};

// Between two colours: 0 the first, 1 the second.
Rgb Mix(Rgb from, Rgb to, float t);

struct Dot
{
    float x = 0.0f;
    float y = 0.0f;
};

struct Ink
{
    Ink(Rgb all, float solidity = 1.0f) : top(all), bottom(all), alpha(solidity) {}
    Ink(Rgb above, Rgb below, float solidity = 1.0f) : top(above), bottom(below), alpha(solidity) {}

    // Over the height of the shape
    Rgb top;
    Rgb bottom;
    float alpha = 1.0f;
};

// A part of a picture, in its pixels: from x0, y0 up to x1, y1.
struct Region
{
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;

    int Wide() const { return x1 - x0; }
    int Tall() const { return y1 - y0; }
};

// Pixels of five, six and five bits to draw into, as the panel's screen has
// them: `part` of a picture of `width` by `height`, with no others in between.
struct Canvas
{
    uint16_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    Region part{};

    uint16_t* Row(int y) const { return pixels + static_cast<ptrdiff_t>(y - part.y0) * part.Wide() - part.x0; }
};

// A whole picture
struct Frame
{
    int width = 0;
    int height = 0;
    std::vector<uint16_t> pixels{};

    void Resize(int w, int h);
    Canvas All() { return { pixels.data(), width, height, { 0, 0, width, height } }; }
};

// Places are in the drawing's own measure, with y down; `scale` and `left`, `top`
// put it in the picture.
class Painter
{
public:
    explicit Painter(const Canvas& canvas, float scale = 1.0f, float left = 0.0f, float top = 0.0f)
        : m_Canvas(canvas), m_Scale(scale), m_Left(left), m_Top(top)
    {
        ClipNone();
    }

    // Nothing is drawn outside of it, until the next.
    void Clip(float x0, float y0, float x1, float y1);
    void ClipNone();

    // Its corners in order, bulging outwards everywhere.
    void Fill(std::span<const Dot> corners, const Ink& ink);
    void Box(float x0, float y0, float x1, float y1, const Ink& ink, float round = 0.0f);
    void Disc(float x, float y, float radius, const Ink& ink);
    void Line(Dot from, Dot to, float thick, const Ink& ink);

private:
    // A box with no round corners, in pixels. Its ink runs from `top` to
    // `bottom`, of what it is a part of.
    void Straight(float x0, float y0, float x1, float y1, const Ink& ink, float top, float bottom);

    Canvas m_Canvas;
    float m_Scale;
    float m_Left;
    float m_Top;
    float m_X0 = 0.0f;
    float m_Y0 = 0.0f;
    float m_X1 = 0.0f;
    float m_Y1 = 0.0f;
};

}
