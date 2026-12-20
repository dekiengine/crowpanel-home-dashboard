#include "art/Photo.h"

#include <algorithm>
#include <cmath>

#ifdef ESP_PLATFORM
#include <driver/jpeg_decode.h>
#include <esp_heap_caps.h>

#include <cstring>
#include <mutex>
#define STBI_MALLOC(size) heap_caps_malloc(size, MALLOC_CAP_SPIRAM)
#define STBI_REALLOC(old, size) heap_caps_realloc(old, size, MALLOC_CAP_SPIRAM)
#define STBI_FREE(old) heap_caps_free(old)
#endif

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "vendor/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace Home
{

namespace
{
// Three bytes each, and half as much again while it is read
constexpr int kMostPixels = 4'200'000;

#ifdef ESP_PLATFORM
// The chip's own JPEG decoder, many times as fast as reading it in software.
// Nothing when it cannot read this one, such as a progressive JPEG: the
// software does then.
std::mutex s_Mutex;
jpeg_decoder_handle_t s_Decoder = nullptr;

// Under s_Mutex. Nothing when it cannot be had.
jpeg_decoder_handle_t Decoder()
{
    if (!s_Decoder)
    {
        jpeg_decode_engine_cfg_t config{};
        config.timeout_ms = 200;
        if (jpeg_new_decoder_engine(&config, &s_Decoder) != ESP_OK)
        {
            s_Decoder = nullptr;
        }
    }
    return s_Decoder;
}

Photo ReadByChip(std::string_view file)
{
    const auto* bytes = reinterpret_cast<const uint8_t*>(file.data());
    if (!PlainJpeg(file))
    {
        return {};
    }
    jpeg_decode_picture_info_t info{};
    if (jpeg_decoder_get_info(bytes, file.size(), &info) != ESP_OK || info.width < 1 || info.height < 1 ||
        info.width > static_cast<uint32_t>(kMostPixels) / info.height)
    {
        return {};
    }
    // It writes whole blocks, 16 pixels wide where the colour is halved
    const bool halfWide =
        info.sample_method == JPEG_DOWN_SAMPLING_YUV420 || info.sample_method == JPEG_DOWN_SAMPLING_YUV422;
    const uint32_t blockWide = halfWide ? 16 : 8;
    const uint32_t blockHigh = info.sample_method == JPEG_DOWN_SAMPLING_YUV420 ? 16 : 8;
    const uint32_t wide = (info.width + blockWide - 1) / blockWide * blockWide;
    const uint32_t high = (info.height + blockHigh - 1) / blockHigh * blockHigh;
    const std::scoped_lock lock(s_Mutex);
    if (!Decoder())
    {
        return {};
    }
    jpeg_decode_memory_alloc_cfg_t inWanted{};
    inWanted.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER;
    jpeg_decode_memory_alloc_cfg_t outWanted{};
    outWanted.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER;
    size_t inSize = 0;
    size_t outSize = 0;
    // Each is freed as it goes out of use; the picture keeps `out`
    using Owned = std::unique_ptr<uint8_t, Photo::Free>;
    const Owned in(static_cast<uint8_t*>(jpeg_alloc_decoder_mem(file.size(), &inWanted, &inSize)));
    Owned out(
        static_cast<uint8_t*>(jpeg_alloc_decoder_mem(static_cast<size_t>(wide) * high * 3, &outWanted, &outSize)));
    uint32_t written = 0;
    bool read = false;
    if (in && out)
    {
        std::memcpy(in.get(), bytes, file.size());
        jpeg_decode_cfg_t wanted{};
        wanted.output_format = JPEG_DECODE_OUT_FORMAT_RGB888;
        wanted.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_RGB;
        wanted.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
        read = jpeg_decoder_process(s_Decoder, &wanted, in.get(), static_cast<uint32_t>(file.size()), out.get(),
                                    static_cast<uint32_t>(outSize), &written) == ESP_OK;
    }
    // The rows as it wrote them, the blocks' padding at their ends
    const size_t row = static_cast<size_t>(info.width) * 3;
    size_t stride = 0;
    if (written == static_cast<size_t>(wide) * high * 3)
    {
        stride = static_cast<size_t>(wide) * 3;
    }
    else if (written == row * info.height)
    {
        stride = row;
    }
    if (!read || stride == 0)
    {
        return {};
    }
    for (uint32_t y = 1; y < info.height; ++y)
    {
        std::memmove(out.get() + y * row, out.get() + y * stride, row);
    }
    Photo photo;
    photo.rgb = std::move(out);
    photo.width = static_cast<int>(info.width);
    photo.height = static_cast<int>(info.height);
    return photo;
}
#endif

uint16_t Pack(int r, int g, int b)
{
    return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
}

void Photo::Free::operator()(uint8_t* pixels) const
{
    stbi_image_free(pixels);
}

bool ReadByChip565(std::string_view file, ChipPicture& into)
{
#ifdef ESP_PLATFORM
    const auto* bytes = reinterpret_cast<const uint8_t*>(file.data());
    jpeg_decode_picture_info_t info{};
    if (!PlainJpeg(file) || jpeg_decoder_get_info(bytes, file.size(), &info) != ESP_OK || info.width < 1 ||
        info.height < 1 || info.width > static_cast<uint32_t>(kMostPixels) / info.height)
    {
        return false;
    }
    const bool halfWide =
        info.sample_method == JPEG_DOWN_SAMPLING_YUV420 || info.sample_method == JPEG_DOWN_SAMPLING_YUV422;
    const uint32_t blockWide = halfWide ? 16 : 8;
    const uint32_t blockHigh = info.sample_method == JPEG_DOWN_SAMPLING_YUV420 ? 16 : 8;
    const uint32_t wide = (info.width + blockWide - 1) / blockWide * blockWide;
    const uint32_t high = (info.height + blockHigh - 1) / blockHigh * blockHigh;
    const std::scoped_lock lock(s_Mutex);
    if (!Decoder())
    {
        return false;
    }
    if (into.inSize < file.size())
    {
        jpeg_decode_memory_alloc_cfg_t wanted{};
        wanted.buffer_direction = JPEG_DEC_ALLOC_INPUT_BUFFER;
        // Room for the next ones, which are about as large
        into.in.reset(static_cast<uint8_t*>(jpeg_alloc_decoder_mem(file.size() * 2, &wanted, &into.inSize)));
        into.inSize = into.in ? into.inSize : 0;
    }
    const size_t needed = static_cast<size_t>(wide) * high * 2;
    if (into.outSize < needed)
    {
        jpeg_decode_memory_alloc_cfg_t wanted{};
        wanted.buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER;
        into.out.reset(static_cast<uint8_t*>(jpeg_alloc_decoder_mem(needed, &wanted, &into.outSize)));
        into.outSize = into.out ? into.outSize : 0;
    }
    if (!into.in || !into.out)
    {
        return false;
    }
    std::memcpy(into.in.get(), bytes, file.size());
    jpeg_decode_cfg_t wanted{};
    wanted.output_format = JPEG_DECODE_OUT_FORMAT_RGB565;
    wanted.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR;
    wanted.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
    uint32_t written = 0;
    if (jpeg_decoder_process(s_Decoder, &wanted, into.in.get(), static_cast<uint32_t>(file.size()), into.out.get(),
                             static_cast<uint32_t>(into.outSize), &written) != ESP_OK)
    {
        return false;
    }
    into.width = static_cast<int>(info.width);
    into.height = static_cast<int>(info.height);
    if (written == needed)
    {
        into.stride = static_cast<int>(wide);
        into.rows = static_cast<int>(high);
    }
    else if (written == static_cast<size_t>(info.width) * info.height * 2)
    {
        into.stride = into.width;
        into.rows = into.height;
    }
    else
    {
        return false;
    }
    return true;
#else
    (void)file;
    (void)into;
    return false;
#endif
}

bool PlainJpeg(std::string_view file)
{
    const auto* bytes = reinterpret_cast<const uint8_t*>(file.data());
    if (file.size() < 4 || bytes[0] != 0xFF || bytes[1] != 0xD8)
    {
        return false;
    }
    // Its parts, each a marker and its length, until the one that says how
    // it is made
    for (size_t at = 2; at + 4 <= file.size() && bytes[at] == 0xFF;)
    {
        const uint8_t marker = bytes[at + 1];
        if (marker == 0xC0)
        {
            return true;
        }
        // The other frame kinds, or the picture itself before one came
        if ((marker >= 0xC1 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) || marker == 0xDA)
        {
            return false;
        }
        at += 2 + ((static_cast<size_t>(bytes[at + 2]) << 8) | bytes[at + 3]);
    }
    return false;
}

Photo ReadPhoto(std::string_view file)
{
#ifdef ESP_PLATFORM
    if (Photo byChip = ReadByChip(file))
    {
        return byChip;
    }
#endif
    Photo photo;
    const auto* data = reinterpret_cast<const stbi_uc*>(file.data());
    const int size = static_cast<int>(file.size());
    int channels = 0;
    if (!stbi_info_from_memory(data, size, &photo.width, &photo.height, &channels) || photo.width < 1 ||
        photo.height < 1 || photo.width > kMostPixels / photo.height)
    {
        return {};
    }
    photo.rgb.reset(stbi_load_from_memory(data, size, &photo.width, &photo.height, &channels, 3));
    return photo;
}

std::vector<uint16_t> Fill(const Photo& photo, int width, int height)
{
    std::vector<uint16_t> out;
    if (!photo || width < 1 || height < 1)
    {
        return out;
    }
    out.resize(static_cast<size_t>(width) * height);
    FillInto(photo, width, height, out.data());
    return out;
}

bool FillInto(const Photo& photo, int width, int height, uint16_t* out)
{
    if (!photo || width < 1 || height < 1 || !out)
    {
        return false;
    }
    // Pixels of the photo for one of these
    const float step = std::min(static_cast<float>(photo.width) / width, static_cast<float>(photo.height) / height);
    const float left = (photo.width - width * step) * 0.5f;
    const float top = (photo.height - height * step) * 0.5f;
    const auto from = [](float at, int most) { return std::clamp(static_cast<int>(at), 0, most - 1); };
    // Where each column begins and how many of the photo's it takes: the
    // same for every row, worked out once. A camera's picture goes through
    // here many times a second.
    struct Column
    {
        int32_t first;
        int32_t count;
    };
    std::vector<Column> columns(static_cast<size_t>(width));
    for (int x = 0; x < width; ++x)
    {
        const int x0 = from(left + x * step, photo.width);
        const int x1 = std::max(x0 + 1, from(left + (x + 1) * step, photo.width));
        columns[static_cast<size_t>(x)] = { x0 * 3, x1 - x0 };
    }
    const uint8_t* rgb = photo.rgb.get();
    const size_t stride = static_cast<size_t>(photo.width) * 3;
    uint16_t* to = out;
    for (int y = 0; y < height; ++y)
    {
        const int y0 = from(top + y * step, photo.height);
        const int y1 = std::max(y0 + 1, from(top + (y + 1) * step, photo.height));
        const uint8_t* row = rgb + static_cast<size_t>(y0) * stride;
        const int rows = y1 - y0;
        for (const Column& column : columns)
        {
            const uint8_t* p = row + column.first;
            if (rows == 1 && column.count == 1)
            {
                *to++ = Pack(p[0], p[1], p[2]);
                continue;
            }
            int sum[3] = {};
            for (int v = 0; v < rows; ++v, p += stride)
            {
                const uint8_t* q = p;
                for (int u = 0; u < column.count; ++u, q += 3)
                {
                    sum[0] += q[0];
                    sum[1] += q[1];
                    sum[2] += q[2];
                }
            }
            // Mostly two or four of them: a shift, where a division is slow
            const int count = rows * column.count;
            if (count == 2)
            {
                *to++ = Pack(sum[0] >> 1, sum[1] >> 1, sum[2] >> 1);
            }
            else if (count == 4)
            {
                *to++ = Pack(sum[0] >> 2, sum[1] >> 2, sum[2] >> 2);
            }
            else
            {
                *to++ = Pack(sum[0] / count, sum[1] / count, sum[2] / count);
            }
        }
    }
    return true;
}

void Shade(std::vector<uint16_t>& pixels, int width, int height, int rows)
{
    Shade(pixels.data(), width, height, rows);
}

void Shade(uint16_t* pixels, int width, int height, int rows)
{
    // What is left of the light at the very bottom, of 256
    constexpr int kLeast = 70;
    rows = std::min(rows, height);
    for (int i = 0; i < rows; ++i)
    {
        const int keep = 256 - (256 - kLeast) * (i + 1) / rows;
        uint16_t* row = pixels + static_cast<size_t>(height - rows + i) * width;
        for (int x = 0; x < width; ++x)
        {
            const int r = row[x] >> 11;
            const int g = (row[x] >> 5) & 63;
            const int b = row[x] & 31;
            row[x] = static_cast<uint16_t>(((r * keep >> 8) << 11) | ((g * keep >> 8) << 5) | (b * keep >> 8));
        }
    }
}

float Rounded(int x, int y, int width, int height, float radius)
{
    const float dx = std::max({ radius - (x + 0.5f), (x + 0.5f) - (width - radius), 0.0f });
    const float dy = std::max({ radius - (y + 0.5f), (y + 0.5f) - (height - radius), 0.0f });
    return std::clamp(radius + 0.5f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
}

}
