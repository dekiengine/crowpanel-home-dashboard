#include "common/KeyGlaze.h"

#include "ShapeComponent.h"
#include "common/Parts.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace Home
{

namespace
{
// How far a key's shadow falls, and how thick its light and its foot are
constexpr int kFall = 4;
constexpr int kEdge = 2;
// The sheen at the top of a key, in rows
constexpr int kSheen = 34;

const uint8_t* MaskOf(Deki2D::ShapeComponent* shape, int& wide, int& tall)
{
    QuadBlit::Source source{};
    float x = 0.0f;
    float y = 0.0f;
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;
    if (!shape || !shape->RenderContent(shape->GetOwner(), source, x, y, r, g, b, a) || source.ownsPixels ||
        source.bytesPerPixel != 1)
    {
        return nullptr;
    }
    wide = source.width;
    tall = source.height;
    return source.pixels;
}
}  // namespace

void KeyGlaze::Wire(Deki::Object* keys)
{
    m_Caps = In<Deki2D::ShapeComponent>(keys, "Caps");
    m_Specials = In<Deki2D::ShapeComponent>(keys, "Specials");
    m_Light = In<Deki2D::ShapeComponent>(keys, "Light");
    m_Shade = In<Deki2D::ShapeComponent>(keys, "Shade");
}

void KeyGlaze::Update(bool symbols)
{
    uint32_t version = 0;
    if (!m_Caps || !m_Light || !m_Shade || !m_Caps->GetContentVersion(version) || version == m_Seen)
    {
        return;
    }
    m_Seen = version;
    if (!m_Painted || symbols != m_Symbols)
    {
        m_Symbols = symbols;
        Paint();
    }
}

void KeyGlaze::Paint()
{
    int wide = 0;
    int tall = 0;
    int otherWide = 0;
    int otherTall = 0;
    const uint8_t* caps = MaskOf(m_Caps, wide, tall);
    const uint8_t* others = MaskOf(m_Specials, otherWide, otherTall);
    if (!caps || !others || otherWide != wide || otherTall != tall)
    {
        return;
    }
    uint8_t* light = m_Light->BeginCustomMask(wide, tall);
    uint8_t* shade = m_Shade->BeginCustomMask(wide, tall);
    if (light && shade)
    {
        const auto key = [&](int x, int y) -> int
        {
            if (x < 0 || y < 0 || y >= tall)
            {
                return 0;
            }
            const size_t at = static_cast<size_t>(y) * wide + x;
            return std::max(caps[at], others[at]);
        };
        // How far down in its key each column is
        std::vector<int> deep(static_cast<size_t>(wide), 0);
        for (int y = 0; y < tall; ++y)
        {
            for (int x = 0; x < wide; ++x, ++light, ++shade)
            {
                const int here = key(x, y);
                int& down = deep[static_cast<size_t>(x)];
                down = here > 127 ? down + 1 : 0;
                int bright = 0;
                int dark = 0;
                if (here > 0)
                {
                    const int left = std::max(0, kSheen - down);
                    bright = down > 0 ? 80 * left * left / (kSheen * kSheen) : 0;
                    bright = std::max(bright, (255 - key(x, y - kEdge)) * 200 / 255);
                    bright = std::max(bright, (255 - key(x - 1, y)) * 130 / 255);
                    bright = bright * here / 255;
                    dark = (255 - key(x, y + kEdge)) * 44 / 255 * here / 255;
                }
                if (here < 255)
                {
                    int above = 0;
                    for (int i = 1; i <= kFall; ++i)
                    {
                        above += key(x, y - i);
                    }
                    dark = std::max(dark, above / kFall * 74 / 255 * (255 - here) / 255);
                }
                *light = static_cast<uint8_t>(bright);
                *shade = static_cast<uint8_t>(dark);
            }
        }
        m_Painted = true;
    }
    m_Light->EndCustomMask();
    m_Shade->EndCustomMask();
}

}  // namespace Home
