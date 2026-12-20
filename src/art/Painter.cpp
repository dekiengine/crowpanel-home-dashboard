#include "art/Painter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace Home
{

namespace
{
// Lines a pixel's row is looked at on: how smooth its edges are up and down
constexpr int kLines = 4;

// Of numbers that are not below 0
int Down(float value)
{
    return static_cast<int>(value);
}

int Up(float value)
{
    const int whole = static_cast<int>(value);
    return whole + (value > static_cast<float>(whole) ? 1 : 0);
}

int Toward(int under, int over, int alpha)
{
    return under + ((over - under) * alpha) / 256;
}

// One row of a colour: its four pixels are a little different, over and over,
// as the rows are, so that a sky with few colours shows no bands.
struct RowInk
{
    RowInk(Rgb colour, int y, int alpha) : solid(alpha)
    {
        static constexpr int kOrder[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
        for (int x = 0; x < 4; ++x)
        {
            const int at = kOrder[y & 3][x];
            const int r = std::min(255, colour.r + at / 2) >> 3;
            const int g = std::min(255, colour.g + at / 4) >> 2;
            const int b = std::min(255, colour.b + at / 2) >> 3;
            pixels[x] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        }
    }

    // `alpha` up to 256
    void Put(uint16_t& pixel, int x, int alpha) const
    {
        if (alpha >= 256)
        {
            pixel = pixels[x & 3];
            return;
        }
        const uint16_t over = pixels[x & 3];
        const int r = Toward(pixel >> 11, over >> 11, alpha);
        const int g = Toward((pixel >> 5) & 63, (over >> 5) & 63, alpha);
        const int b = Toward(pixel & 31, over & 31, alpha);
        pixel = static_cast<uint16_t>((r << 11) | (g << 5) | b);
    }

    void Run(uint16_t* row, int x0, int x1) const
    {
        if (solid < 256)
        {
            for (int x = x0; x < x1; ++x)
            {
                Put(row[x], x, solid);
            }
            return;
        }
        for (int x = x0; x < x1; ++x)
        {
            row[x] = pixels[x & 3];
        }
    }

    int solid;
    std::array<uint16_t, 4> pixels{};
};

int Solid(const Ink& ink)
{
    return static_cast<int>(std::clamp(ink.alpha, 0.0f, 1.0f) * 256.0f);
}

Rgb At(const Ink& ink, float y, float top, float bottom)
{
    return ink.top == ink.bottom ? ink.top : Mix(ink.top, ink.bottom, (y + 0.5f - top) / (bottom - top));
}
}

Rgb Mix(Rgb from, Rgb to, float t)
{
    const int alpha = static_cast<int>(std::clamp(t, 0.0f, 1.0f) * 256.0f);
    return { static_cast<uint8_t>(Toward(from.r, to.r, alpha)), static_cast<uint8_t>(Toward(from.g, to.g, alpha)),
             static_cast<uint8_t>(Toward(from.b, to.b, alpha)) };
}

void Frame::Resize(int w, int h)
{
    width = w;
    height = h;
    pixels.resize(static_cast<size_t>(w) * h);
}

void Painter::Clip(float x0, float y0, float x1, float y1)
{
    ClipNone();
    m_X0 = std::max(m_Left + x0 * m_Scale, m_X0);
    m_Y0 = std::max(m_Top + y0 * m_Scale, m_Y0);
    m_X1 = std::min(m_Left + x1 * m_Scale, m_X1);
    m_Y1 = std::min(m_Top + y1 * m_Scale, m_Y1);
}

void Painter::ClipNone()
{
    m_X0 = static_cast<float>(m_Canvas.part.x0);
    m_Y0 = static_cast<float>(m_Canvas.part.y0);
    m_X1 = static_cast<float>(m_Canvas.part.x1);
    m_Y1 = static_cast<float>(m_Canvas.part.y1);
}

void Painter::Straight(float x0, float y0, float x1, float y1, const Ink& ink, float top,
                       float bottom)
{
    x0 = std::max(x0, m_X0);
    y0 = std::max(y0, m_Y0);
    x1 = std::min(x1, m_X1);
    y1 = std::min(y1, m_Y1);
    if (x0 >= x1 || y0 >= y1)
    {
        return;
    }
    const int first = Down(x0);
    const int last = Up(x1);
    const int whole = Solid(ink);
    const auto part = [](float from, float to, int at)
    { return std::min(to, static_cast<float>(at + 1)) - std::max(from, static_cast<float>(at)); };
    const int solid0 = Up(x0);
    const int solid1 = Down(x1);
    const int before = static_cast<int>(part(x0, x1, first) * static_cast<float>(whole));
    const int after = static_cast<int>(part(x0, x1, last - 1) * static_cast<float>(whole));
    for (int y = Down(y0); y < Up(y1); ++y)
    {
        const RowInk colour(At(ink, static_cast<float>(y), top, bottom), y, whole);
        uint16_t* row = m_Canvas.Row(y);
        const float tall = part(y0, y1, y);
        if (tall < 1.0f)
        {
            for (int x = first; x < last; ++x)
            {
                colour.Put(row[x], x, static_cast<int>(part(x0, x1, x) * tall * static_cast<float>(whole)));
            }
            continue;
        }
        if (first < solid0)
        {
            colour.Put(row[first], first, before);
        }
        colour.Run(row, solid0, solid1);
        if (solid0 <= solid1 && solid1 < last)
        {
            colour.Put(row[solid1], solid1, after);
        }
    }
}

void Painter::Fill(std::span<const Dot> corners, const Ink& ink)
{
    constexpr float kFar = std::numeric_limits<float>::max();
    float top = kFar;
    float bottom = -kFar;
    for (const Dot& dot : corners)
    {
        top = std::min(top, m_Top + dot.y * m_Scale);
        bottom = std::max(bottom, m_Top + dot.y * m_Scale);
    }
    if (corners.size() < 3 || m_X0 >= m_X1 || std::max(top, m_Y0) >= std::min(bottom, m_Y1))
    {
        return;
    }
    const int first = Down(std::max(top, m_Y0));
    const int last = Up(std::min(bottom, m_Y1));
    const int whole = Solid(ink);
    for (int y = first; y < last; ++y)
    {
        // Where each line of this row goes in and comes out
        std::array<float, kLines> in{};
        std::array<float, kLines> out{};
        float low = kFar;
        float high = -kFar;
        float solidFrom = -kFar;
        float solidTo = kFar;
        for (int line = 0; line < kLines; ++line)
        {
            const float at = static_cast<float>(y) + (static_cast<float>(line) + 0.5f) / kLines;
            float left = kFar;
            float right = -kFar;
            if (at >= m_Y0 && at < m_Y1)
            {
                for (size_t i = 0; i < corners.size(); ++i)
                {
                    const Dot& a = corners[i];
                    const Dot& b = corners[(i + 1) % corners.size()];
                    const float ay = m_Top + a.y * m_Scale;
                    const float by = m_Top + b.y * m_Scale;
                    if ((ay <= at) == (by <= at))
                    {
                        continue;
                    }
                    const float x = m_Left + std::lerp(a.x, b.x, (at - ay) / (by - ay)) * m_Scale;
                    left = std::min(left, x);
                    right = std::max(right, x);
                }
            }
            left = std::max(left, m_X0);
            right = std::min(right, m_X1);
            in[line] = left;
            out[line] = std::max(left, right);
            if (left < right)
            {
                low = std::min(low, left);
                high = std::max(high, right);
            }
            solidFrom = std::max(solidFrom, left);
            solidTo = std::min(solidTo, out[line]);
        }
        if (low >= high)
        {
            continue;
        }
        const int x0 = Down(low);
        const int x1 = Up(high);
        const int solid0 = solidFrom < solidTo ? Up(solidFrom) : x1;
        const int solid1 = solidFrom < solidTo ? Down(solidTo) : x1;
        const RowInk colour(At(ink, static_cast<float>(y), top, bottom), y, whole);
        uint16_t* row = m_Canvas.Row(y);
        for (int x = x0; x < x1; ++x)
        {
            if (x == solid0 && solid0 < solid1)
            {
                colour.Run(row, solid0, solid1);
                x = solid1 - 1;
                continue;
            }
            float cover = 0.0f;
            for (int line = 0; line < kLines; ++line)
            {
                cover += std::max(0.0f, std::min(out[line], static_cast<float>(x + 1)) -
                                            std::max(in[line], static_cast<float>(x)));
            }
            colour.Put(row[x], x, static_cast<int>(cover / kLines * static_cast<float>(whole)));
        }
    }
}

void Painter::Box(float x0, float y0, float x1, float y1, const Ink& ink, float round)
{
    if (x0 >= x1 || y0 >= y1)
    {
        return;
    }
    round = std::min({ round, (x1 - x0) * 0.5f, (y1 - y0) * 0.5f });
    const float top = m_Top + y0 * m_Scale;
    const float bottom = m_Top + y1 * m_Scale;
    const float left = m_Left + x0 * m_Scale;
    const float right = m_Left + x1 * m_Scale;
    if (round <= 0.0f)
    {
        Straight(left, top, right, bottom, ink, top, bottom);
        return;
    }
    // More of them for a larger one, which shows its corners
    constexpr int kMostSteps = 24;
    const int steps = std::clamp(static_cast<int>(round * m_Scale * 0.4f), 5, kMostSteps);
    std::array<Dot, 4 * (kMostSteps + 1)> corners{};
    const std::array<Dot, 4> middles{ { { x1 - round, y0 + round },
                                        { x1 - round, y1 - round },
                                        { x0 + round, y1 - round },
                                        { x0 + round, y0 + round } } };
    size_t n = 0;
    for (int c = 0; c < 4; ++c)
    {
        for (int s = 0; s <= steps; ++s)
        {
            const float turn = (static_cast<float>(c - 1) + static_cast<float>(s) / static_cast<float>(steps)) *
                               std::numbers::pi_v<float> * 0.5f;
            corners[n++] = { middles[c].x + round * std::cos(turn), middles[c].y + round * std::sin(turn) };
        }
    }
    const std::span<const Dot> shape = std::span(corners).first(n);
    // Between its corners it is a straight one, which takes a fraction of the time
    const float from = std::ceil(top + round * m_Scale);
    const float to = std::floor(bottom - round * m_Scale);
    if (from >= to)
    {
        Fill(shape, ink);
        return;
    }
    const float above = m_Y0;
    const float below = m_Y1;
    m_Y1 = std::min(below, from);
    Fill(shape, ink);
    m_Y0 = std::max(above, to);
    m_Y1 = below;
    Fill(shape, ink);
    m_Y0 = above;
    Straight(left, from, right, to, ink, top, bottom);
}

void Painter::Disc(float x, float y, float radius, const Ink& ink)
{
    Box(x - radius, y - radius, x + radius, y + radius, ink, radius);
}

void Painter::Line(Dot from, Dot to, float thick, const Ink& ink)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0f)
    {
        return;
    }
    const float nx = -dy / length * thick * 0.5f;
    const float ny = dx / length * thick * 0.5f;
    Fill(std::array<Dot, 4>{ { { from.x + nx, from.y + ny },
                               { to.x + nx, to.y + ny },
                               { to.x - nx, to.y - ny },
                               { from.x - nx, from.y - ny } } },
         ink);
}

}
