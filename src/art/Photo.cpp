#include "art/Photo.h"

#include <algorithm>
#include <array>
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

bool FillInto(const Photo& photo, int width, int height, uint16_t* out, float closer)
{
    if (!photo || width < 1 || height < 1 || !out)
    {
        return false;
    }
    // Pixels of the photo for one of these
    const float step = std::min(static_cast<float>(photo.width) / width, static_cast<float>(photo.height) / height) /
                       std::max(closer, 1.0f);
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

namespace
{
// Makes a photo smaller as its rows come, one after the other from the top,
// and puts it the right way round.
class Shrinker
{
public:
    // `width` by `height` as it is in the file
    Shrinker(int width, int height, int turn, const WallSize& size, uint16_t* out)
        : m_Turn(turn),
          m_Size(size),
          m_Width(turn > 4 ? size.height : size.width),
          m_Height(turn > 4 ? size.width : size.height),
          m_PhotoHeight(height),
          m_Out(out)
    {
        m_Step = std::min(static_cast<float>(width) / m_Width, static_cast<float>(height) / m_Height);
        m_Top = (height - m_Height * m_Step) * 0.5f;
        const float left = (width - m_Width * m_Step) * 0.5f;
        m_Columns.resize(static_cast<size_t>(m_Width));
        m_Sums.resize(static_cast<size_t>(m_Width) * 3);
        for (int x = 0; x < m_Width; ++x)
        {
            const int from = std::clamp(static_cast<int>(left + x * m_Step), 0, width - 1);
            const int to = std::clamp(static_cast<int>(left + (x + 1) * m_Step), from + 1, width);
            m_Columns[static_cast<size_t>(x)] = { from * 3, to - from };
        }
        Begin();
    }

    bool Done() const { return m_Y >= m_Height; }
    // Whether anybody looks at row `y`
    bool Wants(int y) const { return !Done() && y >= m_From; }

    void Row(int y, const uint8_t* rgb)
    {
        // One row can be in two when the photo gets larger
        while (Wants(y))
        {
            uint32_t* sum = m_Sums.data();
            for (const Column& column : m_Columns)
            {
                const uint8_t* p = rgb + column.first;
                for (int i = 0; i < column.count; ++i, p += 3)
                {
                    sum[0] += p[0];
                    sum[1] += p[1];
                    sum[2] += p[2];
                }
                sum += 3;
            }
            if (y + 1 < m_To)
            {
                return;
            }
            Put();
            ++m_Y;
            Begin();
        }
    }

private:
    struct Column
    {
        int32_t first;
        int32_t count;
    };

    void Begin()
    {
        std::ranges::fill(m_Sums, 0u);
        m_From = std::clamp(static_cast<int>(m_Top + m_Y * m_Step), 0, m_PhotoHeight - 1);
        m_To = std::clamp(static_cast<int>(m_Top + (m_Y + 1) * m_Step), m_From + 1, m_PhotoHeight);
    }

    void Put()
    {
        // A sky has more shades than the screen: a pattern too fine to see
        // makes up for it
        constexpr std::array<int, 16> kPattern{ 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
        const uint32_t* sum = m_Sums.data();
        const int rows = m_To - m_From;
        for (int x = 0; x < m_Width; ++x, sum += 3)
        {
            const auto count = static_cast<uint32_t>(rows * m_Columns[static_cast<size_t>(x)].count);
            const int more = kPattern[static_cast<size_t>((m_Y & 3) * 4 + (x & 3))];
            // In 16ths of a shade: 31 and 63 of them for all the light, of 1024
            const int r = (static_cast<int>(sum[0] / count) * 1992 >> 10) + more;
            const int g = (static_cast<int>(sum[1] / count) * 4048 >> 10) + more;
            const int b = (static_cast<int>(sum[2] / count) * 1992 >> 10) + more;
            *At(x, m_Y) = static_cast<uint16_t>((r >> 4 << 11) | (g >> 4 << 5) | (b >> 4));
        }
    }

    uint16_t* At(int x, int y) const
    {
        const int right = m_Size.width - 1;
        const int bottom = m_Size.height - 1;
        int toX = x;
        int toY = y;
        switch (m_Turn)
        {
            case 2: toX = right - x; break;
            case 3:
                toX = right - x;
                toY = bottom - y;
                break;
            case 4: toY = bottom - y; break;
            case 5:
                toX = y;
                toY = x;
                break;
            case 6:
                toX = right - y;
                toY = x;
                break;
            case 7:
                toX = right - y;
                toY = bottom - x;
                break;
            case 8:
                toX = y;
                toY = bottom - x;
                break;
            default: break;
        }
        return m_Out + static_cast<size_t>(toY) * m_Size.width + toX;
    }

    int m_Turn;
    WallSize m_Size;
    // As it lies in the file
    int m_Width;
    int m_Height;
    int m_PhotoHeight;
    uint16_t* m_Out;
    float m_Step = 1.0f;
    float m_Top = 0.0f;
    std::vector<Column> m_Columns;
    std::vector<uint32_t> m_Sums;
    // The row being made, and those of the photo in it
    int m_Y = 0;
    int m_From = 0;
    int m_To = 0;
};

// One block of a JPEG, `n` pixels wide and high in place of its 8: from only
// the coefficients such a small one has room for.
void SmallBlock(const short* data, int n, uint8_t* out, int stride)
{
    const auto level = [](int v) { return static_cast<uint8_t>(std::clamp(v + 128, 0, 255)); };
    if (n == 1)
    {
        *out = level((data[0] + 4) >> 3);
        return;
    }
    if (n == 2)
    {
        const int a = data[0] + data[8];
        const int b = data[1] + data[9];
        const int c = data[0] - data[8];
        const int d = data[1] - data[9];
        out[0] = level((a + b + 4) >> 3);
        out[1] = level((a - b + 4) >> 3);
        out[stride] = level((c + d + 4) >> 3);
        out[stride + 1] = level((c - d + 4) >> 3);
        return;
    }
    // cos(pi/8) and cos(3pi/8) over the root of 2, and a half, of 8192
    constexpr int kLong = 5352;
    constexpr int kShort = 2217;
    constexpr int kHalf = 4096;
    const auto four = [](int f0, int f1, int f2, int f3, std::array<int, 4>& to)
    {
        const int a = (f0 + f2) * kHalf;
        const int b = (f0 - f2) * kHalf;
        const int c = f1 * kLong + f3 * kShort;
        const int d = f1 * kShort - f3 * kLong;
        to = { a + c, b + d, b - d, a - c };
    };
    std::array<std::array<int, 4>, 4> columns;
    for (size_t u = 0; u < 4; ++u)
    {
        four(data[u], data[8 + u], data[16 + u], data[24 + u], columns[u]);
        for (int& v : columns[u])
        {
            // A broken file has values no picture has
            v = std::clamp(v >> 10, -60000, 60000);
        }
    }
    for (size_t y = 0; y < 4; ++y, out += stride)
    {
        std::array<int, 4> row;
        four(columns[0][y], columns[1][y], columns[2][y], columns[3][y], row);
        for (size_t x = 0; x < 4; ++x)
        {
            // 13 bits, the 3 left of the first time, and half the size
            out[x] = level((row[x] + (1 << 16)) >> 17);
        }
    }
}

using Bytes = std::unique_ptr<uint8_t, Photo::Free>;

Bytes Room(size_t size)
{
    return Bytes(static_cast<uint8_t*>(STBI_MALLOC(size)));
}

enum class Drawn
{
    Yes,
    No,
    // It is of another kind, and the usual way may read it
    NotThisWay,
};

// A plain JPEG, a row of its blocks at a time.
Drawn DrawPlain(std::string_view file, const PhotoShape& shape, const WallSize& size, uint16_t* out,
                const std::atomic<bool>& stop)
{
    if (!PlainJpeg(file))
    {
        return Drawn::NotThisWay;
    }
    // Some 18 KB: not on the stack
    struct Reader
    {
        stbi__context context;
        stbi__jpeg jpeg;
    };
    const Bytes memory = Room(sizeof(Reader));
    if (!memory)
    {
        return Drawn::No;
    }
    auto* reader = reinterpret_cast<Reader*>(memory.get());
    std::fill_n(memory.get(), sizeof(Reader), uint8_t{ 0 });
    stbi__jpeg* z = &reader->jpeg;
    stbi__context* s = &reader->context;
    stbi__start_mem(s, reinterpret_cast<const stbi_uc*>(file.data()), static_cast<int>(file.size()));
    z->s = s;
    stbi__setup_jpeg(z);
    // Up to the picture itself
    if (!stbi__decode_jpeg_header(z, STBI__SCAN_header) || z->progressive)
    {
        return Drawn::NotThisWay;
    }
    int marker = stbi__get_marker(z);
    while (!stbi__SOS(marker))
    {
        if (stbi__EOI(marker) || stbi__at_eof(s) || !stbi__process_marker(z, marker))
        {
            return Drawn::No;
        }
        marker = stbi__get_marker(z);
    }
    const int parts = s->img_n;
    if (!stbi__process_scan_header(z) || z->scan_n != parts || (parts != 1 && parts != 3))
    {
        return Drawn::NotThisWay;
    }

    const int width = static_cast<int>(s->img_x);
    const int height = static_cast<int>(s->img_y);
    const bool lies = shape.turn > 4;
    const int wantWidth = lies ? size.height : size.width;
    const int wantHeight = lies ? size.width : size.height;
    const float step = std::min(static_cast<float>(width) / wantWidth, static_cast<float>(height) / wantHeight);
    // The pixels kept of each 8: as few as still are enough
    int n = 1;
    while (n < 8 && step * n < 8.0f)
    {
        n *= 2;
    }

    int most = 1;
    int mostHigh = 1;
    for (int i = 0; i < parts; ++i)
    {
        // The only part comes a block at a time, whatever it says
        z->img_comp[i].h = parts == 1 ? 1 : z->img_comp[i].h;
        z->img_comp[i].v = parts == 1 ? 1 : z->img_comp[i].v;
        most = std::max(most, z->img_comp[i].h);
        mostHigh = std::max(mostHigh, z->img_comp[i].v);
    }
    const int across = (width + most * 8 - 1) / (most * 8);
    const int down = (height + mostHigh * 8 - 1) / (mostHigh * 8);
    struct Strip
    {
        Bytes pixels;
        int stride = 0;
        // The photo's pixels for one of these, as a shift
        int wide = 0;
        int high = 0;
    };
    std::array<Strip, 3> strips;
    for (int i = 0; i < parts; ++i)
    {
        const int h = z->img_comp[i].h;
        const int v = z->img_comp[i].v;
        const auto shift = [](int times) { return times == 1 ? 0 : times == 2 ? 1 : times == 4 ? 2 : -1; };
        Strip& strip = strips[static_cast<size_t>(i)];
        strip.stride = across * h * n;
        strip.wide = most % h == 0 ? shift(most / h) : -1;
        strip.high = mostHigh % v == 0 ? shift(mostHigh / v) : -1;
        if (strip.wide < 0 || strip.high < 0)
        {
            return Drawn::NotThisWay;
        }
        strip.pixels = Room(static_cast<size_t>(strip.stride) * v * n);
        if (!strip.pixels)
        {
            return Drawn::No;
        }
    }
    const int smallWidth = (width * n + 7) / 8;
    const int smallHeight = (height * n + 7) / 8;
    const Bytes rgb = Room(static_cast<size_t>(smallWidth) * 3);
    if (!rgb)
    {
        return Drawn::No;
    }
    const bool isRgb = parts == 3 && (z->rgb == 3 || (z->app14_color_transform == 0 && !z->jfif));

    Shrinker shrinker(smallWidth, smallHeight, shape.turn, size, out);
    alignas(16) short data[64];
    stbi__jpeg_reset(z);
    bool more = true;
    for (int row = 0; row < down && !shrinker.Done(); ++row)
    {
        if (stop || !more)
        {
            return Drawn::No;
        }
        for (int column = 0; column < across && more; ++column)
        {
            for (int k = 0; k < parts; ++k)
            {
                const int i = z->order[k];
                auto& part = z->img_comp[i];
                Strip& strip = strips[static_cast<size_t>(i)];
                for (int y = 0; y < part.v; ++y)
                {
                    for (int x = 0; x < part.h; ++x)
                    {
                        if (!stbi__jpeg_decode_block(z, data, z->huff_dc + part.hd, z->huff_ac + part.ha,
                                                     z->fast_ac[part.ha], i, z->dequant[part.tq]))
                        {
                            return Drawn::No;
                        }
                        uint8_t* to =
                            strip.pixels.get() + static_cast<size_t>(y * n) * strip.stride + (column * part.h + x) * n;
                        if (n == 8)
                        {
                            z->idct_block_kernel(to, strip.stride, data);
                        }
                        else
                        {
                            SmallBlock(data, n, to, strip.stride);
                        }
                    }
                }
            }
            if (--z->todo <= 0)
            {
                if (z->code_bits < 24)
                {
                    stbi__grow_buffer_unsafe(z);
                }
                more = STBI__RESTART(z->marker);
                if (more)
                {
                    stbi__jpeg_reset(z);
                }
            }
        }
        const int first = row * mostHigh * n;
        for (int y = 0; y < mostHigh * n && first + y < smallHeight; ++y)
        {
            if (!shrinker.Wants(first + y))
            {
                continue;
            }
            std::array<const uint8_t*, 3> from{};
            for (int i = 0; i < parts; ++i)
            {
                const Strip& strip = strips[static_cast<size_t>(i)];
                from[static_cast<size_t>(i)] = strip.pixels.get() + static_cast<size_t>(y >> strip.high) * strip.stride;
            }
            uint8_t* to = rgb.get();
            if (parts == 1)
            {
                for (int x = 0; x < smallWidth; ++x, to += 3)
                {
                    to[0] = to[1] = to[2] = from[0][x];
                }
            }
            else
            {
                const auto level = [](int v) { return static_cast<uint8_t>(std::clamp(v, 0, 255)); };
                for (int x = 0; x < smallWidth; ++x, to += 3)
                {
                    const int a = from[0][x >> strips[0].wide];
                    const int b = from[1][x >> strips[1].wide];
                    const int c = from[2][x >> strips[2].wide];
                    if (isRgb)
                    {
                        to[0] = static_cast<uint8_t>(a);
                        to[1] = static_cast<uint8_t>(b);
                        to[2] = static_cast<uint8_t>(c);
                        continue;
                    }
                    // Of 65536, as the standard has it
                    const int bright = (a << 16) + (1 << 15);
                    to[0] = level((bright + 91881 * (c - 128)) >> 16);
                    to[1] = level((bright - 22554 * (b - 128) - 46802 * (c - 128)) >> 16);
                    to[2] = level((bright + 116130 * (b - 128)) >> 16);
                }
            }
            shrinker.Row(first + y, rgb.get());
        }
    }
    return shrinker.Done() ? Drawn::Yes : Drawn::No;
}

// How a camera says the photo is to be turned: a number in the notes before
// the picture (EXIF).
int TurnOf(std::string_view file)
{
    const auto byte = [file](size_t at) { return at < file.size() ? static_cast<uint8_t>(file[at]) : 0u; };
    if (byte(0) != 0xFF || byte(1) != 0xD8)
    {
        return 1;
    }
    for (size_t at = 2; at + 4 <= file.size() && byte(at) == 0xFF && byte(at + 1) != 0xDA;)
    {
        const size_t length = (byte(at + 2) << 8) | byte(at + 3);
        if (byte(at + 1) != 0xE1 || file.substr(at + 4, 6) != std::string_view("Exif\0\0", 6))
        {
            at += 2 + length;
            continue;
        }
        const size_t start = at + 10;
        const bool small = byte(start) == 'I';
        const auto two = [&](size_t p) { return small ? byte(p) | (byte(p + 1) << 8) : (byte(p) << 8) | byte(p + 1); };
        const auto four = [&](size_t p) { return small ? two(p) | (two(p + 2) << 16) : (two(p) << 16) | two(p + 2); };
        const size_t list = start + four(start + 4);
        if (list >= at + 2 + length)
        {
            return 1;
        }
        const size_t count = std::min(two(list), 200u);
        for (size_t i = 0; i < count; ++i)
        {
            const size_t entry = list + 2 + i * 12;
            if (two(entry) == 0x0112)
            {
                const unsigned turn = two(entry + 8);
                return turn >= 1 && turn <= 8 ? static_cast<int>(turn) : 1;
            }
        }
        return 1;
    }
    return 1;
}
}

std::optional<PhotoShape> ShapeOf(std::string_view file)
{
    PhotoShape shape;
    int channels = 0;
    if (!stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(file.data()), static_cast<int>(file.size()),
                               &shape.width, &shape.height, &channels) ||
        shape.width < 1 || shape.height < 1)
    {
        return std::nullopt;
    }
    shape.turn = TurnOf(file);
    if (shape.turn > 4)
    {
        std::swap(shape.width, shape.height);
    }
    return shape;
}

WallSize OnWall(const PhotoShape& shape, int width, int height)
{
    // A photo of 4 to 3 loses a bit of its edges; a square one would lose
    // nearly half
    constexpr float kWide = 1.2f;
    constexpr float kLargest = 1.25f;
    const float across = static_cast<float>(width) / shape.width;
    const float down = static_cast<float>(height) / shape.height;
    const bool fills = static_cast<float>(shape.width) >= kWide * static_cast<float>(shape.height);
    const float scale = std::min(kLargest, fills ? std::max(across, down) : std::min(across, down));
    const auto of = [scale](int side, int most)
    { return std::clamp(static_cast<int>(std::lround(static_cast<float>(side) * scale)), 1, most); };
    return { of(shape.width, width), of(shape.height, height) };
}

bool DrawPhoto(std::string_view file, const PhotoShape& shape, const WallSize& size, uint16_t* out,
               const std::atomic<bool>& stop)
{
    if (!out || size.width < 1 || size.height < 1)
    {
        return false;
    }
    if (const Drawn drawn = DrawPlain(file, shape, size, out, stop); drawn != Drawn::NotThisWay)
    {
        return drawn == Drawn::Yes;
    }
    // All of it at once, when there is room
    const Photo photo = ReadPhoto(file);
    if (!photo || stop)
    {
        return false;
    }
    Shrinker shrinker(photo.width, photo.height, shape.turn, size, out);
    for (int y = 0; y < photo.height && !shrinker.Done(); ++y)
    {
        shrinker.Row(y, photo.rgb.get() + static_cast<size_t>(y) * photo.width * 3);
    }
    return shrinker.Done();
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
