#include "live/VideoFrames.h"

#include "common/Style.h"
#include "live/ScaledPart.h"

#include <deki/LogSystem.h>
#include <deki/providers/Memory.h>
#include "deki-rendering/QuadBlit.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef ESP_PLATFORM
#include <driver/ppa.h>
#include <esp_private/esp_cache_private.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <mutex>
#endif

namespace Home
{

#ifdef ESP_PLATFORM
namespace
{
// What it writes to begins and ends on these, where the chip does not say
constexpr size_t kCacheLine = 64;
// The colour that is not drawn, in the corners of a rounded picture
constexpr uint16_t kKey = 0xF81F;

// The chip's scaler: one for all, as the chip has one. A picture takes it some
// ten milliseconds. One it does not finish would be waited for forever, and
// everything that waits for the camera with it: after a while it is given up,
// until the panel starts again.
class Scaler
{
public:
    enum class Did
    {
        Yes,
        No,
        // It may still write to the picture: its memory is not to be used again
        Stuck
    };

    static bool Works()
    {
        const std::scoped_lock lock(s_Mutex);
        return Ready();
    }

    static Did Scale(ppa_srm_oper_config_t& wanted)
    {
        const std::scoped_lock lock(s_Mutex);
        if (!Ready())
        {
            return Did::No;
        }
        wanted.mode = PPA_TRANS_MODE_NON_BLOCKING;
        xSemaphoreTake(s_Done, 0);
        if (ppa_do_scale_rotate_mirror(s_Client, &wanted) != ESP_OK)
        {
            s_Off = true;
            return Did::No;
        }
        if (xSemaphoreTake(s_Done, pdMS_TO_TICKS(kLongest)) != pdTRUE)
        {
            s_Off = true;
            DEKI_LOG_WARNING("SmartHome: the chip's scaler did not finish a camera picture; they are read without it");
            return Did::Stuck;
        }
        return Did::Yes;
    }

private:
    // Milliseconds
    static constexpr uint32_t kLongest = 500;

    // Under s_Mutex
    static bool Ready()
    {
        if (s_Off || s_Client)
        {
            return !s_Off;
        }
        ppa_client_config_t config{};
        config.oper_type = PPA_OPERATION_SRM;
        config.max_pending_trans_num = 1;
        ppa_event_callbacks_t calls{};
        calls.on_trans_done = &OnDone;
        s_Done = xSemaphoreCreateBinary();
        s_Off = !s_Done || ppa_register_client(&config, &s_Client) != ESP_OK ||
                ppa_client_register_event_callbacks(s_Client, &calls) != ESP_OK;
        return !s_Off;
    }

    static bool OnDone(ppa_client_handle_t, ppa_event_data_t*, void*)
    {
        BaseType_t woken = pdFALSE;
        xSemaphoreGiveFromISR(s_Done, &woken);
        return woken == pdTRUE;
    }

    static inline std::mutex s_Mutex;
    static inline ppa_client_handle_t s_Client = nullptr;
    static inline SemaphoreHandle_t s_Done = nullptr;
    static inline bool s_Off = false;
};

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

// So many 32nds of it, and the rest of the tile it lies on
uint16_t Mixed(uint16_t colour, int covers)
{
    const Deki::Color tile = kChip;
    const auto mix = [covers](int over, int under) { return (over * covers + under * (32 - covers) + 16) >> 5; };
    return static_cast<uint16_t>(mix(colour >> 11, tile.r >> 3) << 11 | mix(colour >> 5 & 63, tile.g >> 2) << 5 |
                                 mix(colour & 31, tile.b >> 3));
}

// Its corners are not drawn: a key colour there, and for the renderer which
// of each row is picture (Sprite::chromaRowSpans). A soft edge is a third byte
// for every pixel, which the processor would have to write for each picture:
// instead the few pixels of the edge are mixed with the tile they lie on.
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
            uint16_t* row = pixels + static_cast<size_t>(y) * width;
            while (first < corner && Rounded(first, y, width, height, round) < 0.06f)
            {
                ++first;
            }
            for (int x = first; x < corner; ++x)
            {
                const int covers = static_cast<int>(Rounded(x, y, width, height, round) * 32.0f + 0.5f);
                if (covers >= 32)
                {
                    break;
                }
                row[x] = Mixed(row[x], covers);
                row[width - 1 - x] = Mixed(row[width - 1 - x], covers);
            }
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
    if (want.width < 1 || want.height < 1 || !Scaler::Works() || !ReadByChip565(file, m_Read))
    {
        return nullptr;
    }
    // All of the place filled with the middle of the picture
    const std::optional<ScaledPart> part = FitForScaler(want.width, want.height, m_Read.width, m_Read.height);
    if (!part)
    {
        return nullptr;
    }
    m_Closer = part->Closer(want.width, want.height, m_Read.width, m_Read.height);
    const auto [steps, blockWide, blockHigh] = *part;
    const int wide = ScaledPart::Scaled(blockWide, steps);
    const int high = ScaledPart::Scaled(blockHigh, steps);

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
    scale.scale_x = static_cast<float>(steps) / 16.0f;
    scale.scale_y = scale.scale_x;
    if (const Scaler::Did did = Scaler::Scale(scale); did != Scaler::Did::Yes)
    {
        if (did == Scaler::Did::Stuck)
        {
            sprite->data = nullptr;
            static_cast<void>(m_Read.out.release());
            m_Read.outSize = 0;
        }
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
