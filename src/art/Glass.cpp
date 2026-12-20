#include "art/Glass.h"

#include "art/Photo.h"

#include <algorithm>
#include <array>

namespace Home
{

namespace
{
constexpr int kRound = 18;
constexpr std::array<int, 3> kFace{ 17, 24, 36 };
// Of 256: how much of it is the face, and how white its edge is
constexpr int kSolid = 215;
constexpr int kEdge = 26;
constexpr float kSheen = 6.0f;

int Channel(uint16_t pixel, int c)
{
    const int v = c == 0 ? pixel >> 11 : c == 1 ? (pixel >> 5) & 63 : pixel & 31;
    return c == 1 ? (v << 2) | (v >> 4) : (v << 3) | (v >> 2);
}
}

void PaintGlass(const Canvas& picture, const Region& box, float sheenTop, float sheenFoot)
{
    const int wide = box.Wide();
    const int tall = box.Tall();
    // Breaks up the steps between the few colours a pixel can have
    uint32_t noise = 0x2545F491;
    for (int y = std::max(box.y0, picture.part.y0); y < std::min(box.y1, picture.part.y1); ++y)
    {
        uint16_t* const row = picture.Row(y);
        const int down = y - box.y0;
        const float t = static_cast<float>(down) / static_cast<float>(tall);
        const int sheen = static_cast<int>(kSheen * (sheenTop + (sheenFoot - sheenTop) * t) * 256.0f);
        const bool ends = down < kRound || down >= tall - kRound;
        for (int x = std::max(box.x0, picture.part.x0); x < std::min(box.x1, picture.part.x1); ++x)
        {
            const int across = x - box.x0;
            int inside = 256;
            int edge = 0;
            if (ends || across == 0 || across == wide - 1)
            {
                inside = static_cast<int>(Rounded(across, down, wide, tall, kRound) * 256.0f);
                edge = inside -
                       static_cast<int>(Rounded(across - 1, down - 1, wide - 2, tall - 2, kRound - 1) * 256.0f);
                edge = std::clamp(edge, 0, 256);
                if (inside == 0)
                {
                    continue;
                }
            }
            noise ^= noise << 13;
            noise ^= noise >> 17;
            noise ^= noise << 5;
            const uint16_t behind = row[x];
            std::array<int, 3> out{};
            for (int c = 0; c < 3; ++c)
            {
                const int from = Channel(behind, c);
                const int solid = kSolid * inside / 256;
                int v = from * (256 - solid) + kFace[static_cast<size_t>(c)] * solid + sheen * inside / 256;
                v += (255 - v / 256) * (kEdge * edge / 256);
                // As much as half a step each way
                const int half = c == 1 ? 2 : 4;
                const int shake = static_cast<int>((noise >> (8 * c)) & 255) * 2 * half;
                out[static_cast<size_t>(c)] = std::clamp((v + shake) / 256, 0, 255);
            }
            row[x] = static_cast<uint16_t>((out[0] >> 3) << 11 | (out[1] >> 2) << 5 | (out[2] >> 3));
        }
    }
}

}
