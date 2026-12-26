#pragma once

// A picture that came over the network, a JPEG or a PNG, made into one the
// panel can draw. Plain data with nothing of Deki in it, so tests/ can check
// it.

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace Home
{

// Red, green and blue, a byte each.
struct Photo
{
    struct Free
    {
        void operator()(uint8_t* pixels) const;
    };
    std::unique_ptr<uint8_t, Free> rgb{};
    int width = 0;
    int height = 0;

    explicit operator bool() const { return rgb != nullptr; }
};

// Nothing when it is neither, broken, or larger than the board has room for.
// On the board a plain JPEG is read by the chip's own decoder.
Photo ReadPhoto(std::string_view file);

// A plain JPEG read by the chip's own decoder straight into RGB565, into
// memory that is kept from one picture to the next: a camera's moving
// picture, many times a second.
struct ChipPicture
{
    std::unique_ptr<uint8_t, Photo::Free> in{};
    std::unique_ptr<uint8_t, Photo::Free> out{};
    size_t inSize = 0;
    size_t outSize = 0;
    // The picture, in `out`
    int width = 0;
    int height = 0;
    // The pixels a row takes there, and the rows there are: whole blocks
    int stride = 0;
    int rows = 0;
};
// False where there is no such decoder, or it cannot read this one.
bool ReadByChip565(std::string_view file, ChipPicture& into);

// A JPEG of the plain kind (baseline), not one that comes in passes
// (progressive): the kind the chip's decoder reads.
bool PlainJpeg(std::string_view file);

// All of `width` by `height` filled with the middle of the picture, in RGB565.
std::vector<uint16_t> Fill(const Photo& photo, int width, int height);
// The same into `out`, which has room for them; false, and nothing written,
// when there is no picture. `closer`: so many times larger than it has to be
// to fill it.
bool FillInto(const Photo& photo, int width, int height, uint16_t* out, float closer = 1.0f);

// A photo for the wall, which may be as large as phones make them: more than
// there is room for at once. It is read a few rows at a time, already smaller,
// and turned the way the phone was held.
struct PhotoShape
{
    // As one looks at it
    int width = 0;
    int height = 0;
    // How it lies in the file: 1 for as it is, to 8, as cameras write it
    int turn = 1;
};
// Nothing when it is no JPEG or PNG.
std::optional<PhotoShape> ShapeOf(std::string_view file);

// How large it is on a wall of `width` by `height`: all of the wall, with its
// edges cut, when it is wide enough for that; an upright or square one whole.
// A small one is not blown up.
struct WallSize
{
    int width = 0;
    int height = 0;
};
WallSize OnWall(const PhotoShape& shape, int width, int height);

// All of `size` filled with the middle of it, in RGB565, into `out`. False
// when it cannot be read, or `stop` came.
bool DrawPhoto(std::string_view file, const PhotoShape& shape, const WallSize& size, uint16_t* out,
               const std::atomic<bool>& stop);

// The last `rows` of it get dark towards the bottom, for what is written there.
void Shade(std::vector<uint16_t>& pixels, int width, int height, int rows);
void Shade(uint16_t* pixels, int width, int height, int rows);

// How much of the pixel at `x`, `y` is inside corners rounded by `radius`,
// 0 to 1.
float Rounded(int x, int y, int width, int height, float radius);

}
