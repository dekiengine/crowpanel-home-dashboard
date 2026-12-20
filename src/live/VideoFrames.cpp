#include "live/VideoFrames.h"

#include <deki/providers/Memory.h>
#include "deki-rendering/QuadBlit.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef ESP_PLATFORM
#include <driver/ppa.h>
#include <esp_private/esp_cache_private.h>
#include <esp_heap_caps.h>
#endif

namespace Home
{

#ifdef ESP_PLATFORM
namespace
{
// The scaler's steps: sixteenths
constexpr int kSteps = 16;
// What it writes to begins and ends on these, where the chip does not say
constexpr size_t kCacheLine = 64;
// The colour that is not drawn, in the corners of a rounded picture
constexpr uint16_t kKey = 0xF81F;

// A picture whose pixels the scaler wrote. They are asked of the heap itself
// and given back to it here: the engine's own memory begins on a shorter
// line than this chip's outer cache has, where it would share one with its
// neighbour, and the scaler does not write to that.
class ScaledPicture final : public Deki2D::Sprite
{
public:
    ~ScaledPicture() override
    {
        if (data)
        {
            QuadBlit::ForgetScaled(data, static_cast<size_t>(width) * height * sizeof(uint16_t));
            heap_caps_free(data);
            data = nullptr;
        }
    }
};

// Its corners are not drawn: a key colour there, and for the renderer which
// of each row is picture (Sprite::chromaRowSpans). Their edge is a pixel's
// step, not a soft one: a soft edge is a third byte for every pixel, which
// the processor would have to write for each picture.
void RoundCorners(Deki2D::Sprite& sprite, float round)
{
    const int width = sprite.width;
    const int height = sprite.height;
    if (!sprite.chromaRowSpans.Allocate(static_cast<size_t>(height) * 2, Deki::Memory::External))
    {
        return;
    }
    auto* pixels = reinterpret_cast<uint16_t*>(sprite.data);
    int16_t* spans = sprite.chromaRowSpans.Data();
    const int corner = std::min(static_cast<int>(round) + 1, width / 2);
    for (int y = 0; y < height; ++y)
    {
        int first = 0;
        if (y < corner || y >= height - corner)
        {
            while (first < corner && Rounded(first, y, width, height, round) < 0.5f)
            {
                ++first;
            }
            uint16_t* row = pixels + static_cast<size_t>(y) * width;
            std::fill(row, row + first, kKey);
            std::fill(row + width - first, row + width, kKey);
        }
        spans[y * 2] = static_cast<int16_t>(first);
        spans[y * 2 + 1] = static_cast<int16_t>(width - first);
    }
    sprite.transparentR = 0xF8;
    sprite.transparentG = 0x00;
    sprite.transparentB = 0xF8;
    sprite.hasChromaKey = true;
}
}
#endif

std::unique_ptr<Deki2D::Sprite> VideoFrames::Picture(std::string_view file, const HomePictures::Want& want)
{
#ifdef ESP_PLATFORM
    if (m_NoScaler || want.width < 1 || want.height < 1 || !ReadByChip565(file, m_Read))
    {
        return nullptr;
    }
    if (!m_Scaler)
    {
        ppa_client_config_t config{};
        config.oper_type = PPA_OPERATION_SRM;
        config.max_pending_trans_num = 1;
        ppa_client_handle_t client = nullptr;
        if (ppa_register_client(&config, &client) != ESP_OK)
        {
            m_NoScaler = true;
            return nullptr;
        }
        m_Scaler = client;
    }
    // All of the place filled with the middle of the picture: the smallest
    // of the scaler's steps that covers it, and as much of the picture as
    // then fits
    const float cover = std::max(static_cast<float>(want.width) / static_cast<float>(m_Read.width),
                                 static_cast<float>(want.height) / static_cast<float>(m_Read.height));
    const int steps = std::clamp(static_cast<int>(std::ceil(cover * kSteps)), 1, kSteps * 16 - 1);
    // As the scaler counts what it writes
    const auto scaled = [steps](int pixels) { return pixels * (steps / kSteps) + pixels * (steps % kSteps) / kSteps; };
    const auto part = [&](int wanted, int has)
    {
        int block = std::min(has, wanted * kSteps / steps);
        while (block < has && scaled(block + 1) <= wanted)
        {
            ++block;
        }
        return std::max(block, 1);
    };
    const int blockWide = part(want.width, m_Read.width);
    const int blockHigh = part(want.height, m_Read.height);
    const int wide = scaled(blockWide);
    const int high = scaled(blockHigh);
    if (wide < 1 || high < 1 || wide > want.width || high > want.height)
    {
        return nullptr;
    }

    using Format = Deki::Texture2D::TextureFormat;
    std::unique_ptr<Deki2D::Sprite> sprite = std::make_unique<ScaledPicture>();
    sprite->width = want.width;
    sprite->height = want.height;
    sprite->format = Format::RGB565;
    sprite->hasTransparency = false;
    sprite->hasAlpha = false;
    // What the scaler writes to begins and ends on the cache's lines
    size_t line = kCacheLine;
    if (esp_cache_get_alignment(MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA, &line) != ESP_OK || line == 0)
    {
        line = kCacheLine;
    }
    const size_t bytes = (static_cast<size_t>(want.width) * want.height * sizeof(uint16_t) + line - 1) / line * line;
    sprite->data = static_cast<uint8_t*>(heap_caps_aligned_alloc(line, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA));
    if (!sprite->data)
    {
        return nullptr;
    }
    ppa_srm_oper_config_t scale{};
    scale.in.buffer = m_Read.out.get();
    scale.in.pic_w = static_cast<uint32_t>(m_Read.stride);
    scale.in.pic_h = static_cast<uint32_t>(m_Read.rows);
    scale.in.block_w = static_cast<uint32_t>(blockWide);
    scale.in.block_h = static_cast<uint32_t>(blockHigh);
    scale.in.block_offset_x = static_cast<uint32_t>((m_Read.width - blockWide) / 2);
    scale.in.block_offset_y = static_cast<uint32_t>((m_Read.height - blockHigh) / 2);
    scale.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    scale.out.buffer = sprite->data;
    scale.out.buffer_size = static_cast<uint32_t>(bytes);
    scale.out.pic_w = static_cast<uint32_t>(want.width);
    scale.out.pic_h = static_cast<uint32_t>(want.height);
    scale.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    scale.rotation_angle = PPA_SRM_ROTATION_ANGLE_0;
    scale.scale_x = static_cast<float>(steps) / kSteps;
    scale.scale_y = scale.scale_x;
    scale.mode = PPA_TRANS_MODE_BLOCKING;
    if (ppa_do_scale_rotate_mirror(static_cast<ppa_client_handle_t>(m_Scaler), &scale) != ESP_OK)
    {
        m_NoScaler = true;
        return nullptr;
    }
    // The pixel or two it left at the right and at the bottom: as their
    // neighbours
    auto* pixels = reinterpret_cast<uint16_t*>(sprite->data);
    for (int y = 0; y < high && wide < want.width; ++y)
    {
        uint16_t* row = pixels + static_cast<size_t>(y) * want.width;
        std::fill(row + wide, row + want.width, row[wide - 1]);
    }
    for (int y = high; y < want.height; ++y)
    {
        std::memcpy(pixels + static_cast<size_t>(y) * want.width, pixels + static_cast<size_t>(high - 1) * want.width,
                    static_cast<size_t>(want.width) * sizeof(uint16_t));
    }
    Shade(pixels, want.width, want.height, want.shade);
    if (want.round > 0.0f)
    {
        RoundCorners(*sprite, want.round);
    }
    return sprite;
#else
    (void)file;
    (void)want;
    return nullptr;
#endif
}

}
