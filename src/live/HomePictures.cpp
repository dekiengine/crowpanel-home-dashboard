#include "live/HomePictures.h"

#include "art/Photo.h"
#include "ha/HomeSetup.h"
#include "net/Http.h"

#include <deki/providers/Memory.h>

#include <algorithm>
#include <cstring>
#include <utility>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <esp_pthread.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace Home
{

namespace
{
constexpr size_t kMostBytes = 3 * 1024 * 1024;
// Home Assistant itself gives a camera ten seconds
constexpr int kTimeoutMs = 12000;

std::atomic<bool> s_Short{ false };

// The photo as a picture of that size, dark at its foot, with round corners or
// none. Null where there is no memory for it. Straight into the sprite's own
// pixels: a camera's moving picture comes through here many times a second.
std::unique_ptr<Deki2D::Sprite> SpriteOf(const Photo& photo, int width, int height, int shade, float round)
{
    using Format = Deki::Texture2D::TextureFormat;
    const size_t each = round > 0.0f ? 3 : 2;
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->width = width;
    sprite->height = height;
    sprite->format = round > 0.0f ? Format::RGB565A8 : Format::RGB565;
    sprite->hasTransparency = false;
    sprite->hasAlpha = round > 0.0f;
    sprite->data = static_cast<uint8_t*>(Deki::Memory::Allocate(count * each, Deki::Memory::External));
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    if (!sprite->data)
    {
        s_Short = true;
        return nullptr;
    }
    auto* pixels = reinterpret_cast<uint16_t*>(sprite->data);
    FillInto(photo, width, height, pixels);
    Shade(pixels, width, height, shade);
    if (each == 2)
    {
        return sprite;
    }
    // Moved apart from the last on, for how much each covers
    for (size_t i = count; i-- > 0;)
    {
        std::memmove(sprite->data + i * each, sprite->data + i * 2, 2);
        sprite->data[i * each + 2] = 255;
    }
    // Solid but in the corners: only there is it worked out
    const int corner = static_cast<int>(round) + 1;
    for (int y = 0; y < height; ++y)
    {
        if (y >= corner && y < height - corner)
        {
            continue;
        }
        uint8_t* row = sprite->data + static_cast<size_t>(y) * static_cast<size_t>(width) * each;
        for (int x = 0; x < width; ++x)
        {
            if (x < corner || x >= width - corner)
            {
                row[static_cast<size_t>(x) * each + 2] =
                    static_cast<uint8_t>(Rounded(x, y, width, height, round) * 255.0f + 0.5f);
            }
        }
    }
    // Which of each row is solid, for the renderer: drawn as a plain picture
    // there, and not looked through to find out (Texture2D::alphaRowSpans)
    if (sprite->alphaRowSpans.Allocate(static_cast<size_t>(height) * 2, Deki::Memory::External))
    {
        int16_t* spans = sprite->alphaRowSpans.Data();
        for (int y = 0; y < height; ++y)
        {
            const bool cornerRow = y < corner || y >= height - corner;
            spans[y * 2] = static_cast<int16_t>(cornerRow ? std::min(corner, width) : 0);
            spans[y * 2 + 1] = static_cast<int16_t>(cornerRow ? std::max(width - corner, 0) : width);
        }
    }
    return sprite;
}
}

HomePictures::~HomePictures()
{
    m_Stop = true;
    {
        const std::scoped_lock lock(m_Mutex);
    }
    m_Wake.notify_all();
    if (m_Thread.joinable())
    {
        m_Thread.join();
    }
}

void HomePictures::Start(const std::string& server, const std::string& token)
{
    m_Server = server;
    m_Token = token;
}

void HomePictures::Ask(size_t what, Want want)
{
    {
        const std::scoped_lock lock(m_Mutex);
        Slot& slot = m_Slots[what];
        slot.want = std::move(want);
        slot.ready.reset();
        ++slot.asked;
    }
    if (!m_Thread.joinable())
    {
#ifdef ESP_PLATFORM
        // As HomeLink's: the core that does not draw, with its stack in the
        // large memory
        esp_pthread_cfg_t config = esp_pthread_get_default_config();
        config.pin_to_core = (xPortGetCoreID() + 1) % portNUM_PROCESSORS;
        config.prio = 1;
        config.thread_name = "pictures";
        config.stack_size = 12 * 1024;
        config.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
        esp_pthread_set_cfg(&config);
#endif
        m_Thread = std::thread([this] { Run(); });
#ifdef ESP_PLATFORM
        config = esp_pthread_get_default_config();
        esp_pthread_set_cfg(&config);
#endif
    }
    m_Wake.notify_all();
}

std::optional<HomePictures::Ready> HomePictures::Take(size_t what)
{
    const std::unique_lock lock(m_Mutex, std::try_to_lock);
    return lock ? std::exchange(m_Slots[what].ready, std::nullopt) : std::nullopt;
}

void HomePictures::Run()
{
    std::unique_lock lock(m_Mutex);
    while (!m_Stop)
    {
        Slot* next = nullptr;
        for (size_t i = 0; i < m_Slots.size() && !next; ++i)
        {
            const size_t at = (m_Turn + i) % m_Slots.size();
            if (m_Slots[at].want)
            {
                next = &m_Slots[at];
                m_Turn = at + 1;
            }
        }
        if (!next)
        {
            m_Wake.wait(lock);
            continue;
        }
        const Want want = *std::exchange(next->want, std::nullopt);
        const int asked = next->asked;
        lock.unlock();
        Ready ready = Fetch(want);
        lock.lock();
        if (next->asked == asked)
        {
            next->ready = std::move(ready);
        }
    }
}

HomePictures::Ready HomePictures::Fetch(const Want& want)
{
    std::string why;
    const std::optional<ServerAddress> server = ReadAddress(m_Server, why);
    if (!server)
    {
        return { .trouble = Trouble::NoAnswer };
    }
    if (m_NotLetIn)
    {
        // Not asked again: Home Assistant can shut a device out that keeps
        // knocking with a wrong key
        return { .trouble = Trouble::NotLetIn };
    }
    const HttpAnswer answer = HttpGet(server->host, server->port, server->secure, want.path, m_Token, kMostBytes, kTimeoutMs, m_Stop);
    switch (answer.status)
    {
        case 200: break;
        case 401: m_NotLetIn = true; return { .trouble = Trouble::NotLetIn };
        case 404: return { .trouble = Trouble::Gone };
        case 503: return { .trouble = Trouble::Off };
        default: return { .trouble = Trouble::NoAnswer };
    }
    return Picture(answer.body, want);
}

bool HomePictures::WasShort()
{
    return s_Short.exchange(false);
}

HomePictures::Ready HomePictures::Picture(std::string_view file, const Want& want)
{
    const Photo photo = ReadPhoto(file);
    if (!photo || want.width < 1 || want.height < 1)
    {
        return { .trouble = Trouble::Unreadable };
    }
    Ready ready{ .sprite = SpriteOf(photo, want.width, want.height, want.shade, want.round) };
    ready.trouble = ready.sprite ? Trouble::None : Trouble::Unreadable;
    return ready;
}

}
