#include "art/Gallery.h"

#include "PngSprite.h"
#include "art/Photo.h"
#include "art/Picture.h"
#include "common/Store.h"

#include <deki/Color.h>
#include <deki/assets/AssetManager.h>
#include <deki/providers/Memory.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string_view>
#include <utility>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_pthread.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

namespace Home
{

namespace
{
struct Shipped
{
    std::string_view id;
    const char* guid;
    std::string_view by;
};
// assets/pictures, as make_pictures.py writes them; whose they are is in
// CREDITS.md too
constexpr std::array kPhotos{
    Shipped{ "torii", "c2bdef87-df3d-cb52-dd39-cc8a83c3c7ec", "Wu Hsien Yu" },
    Shipped{ "karst_hills", "de221bcb-7e4f-b78a-17f4-4c1afe1916e7", "Willian Justen de Vasconcellos" },
    Shipped{ "autumn_pavilion", "91f010c6-248f-35ce-2c63-202c33815dc6", "Ken Cheung" },
    Shipped{ "snow_shrine", "d027b380-f255-79b4-e4a7-915c127723ce", "Julien" },
    Shipped{ "stone_pillars", "4d895156-f744-0405-2b8d-a62caebad197", "Robynne O" },
    Shipped{ "hanok_roof", "6e241853-6934-38ee-c999-3d73e290e0ca", "Clark Gu" },
    Shipped{ "koi_pond", "11b1a92e-086d-d3b4-4642-f5591e5c5ebb", "Sora Sagano" },
    Shipped{ "winter_lake", "d4660631-f260-0805-69d0-0a6a331b5f12", "Chaofeng" },
    Shipped{ "blue_ridges", "b9d5c8f3-2028-f930-53e5-461e247bbbc4", "Karl Hedin" },
    Shipped{ "pagoda", "5ff100bb-0c50-e59d-8814-4243c6100023", "Manuel Cosentino" },
    Shipped{ "garden_pond", "a415cbe1-6893-dda6-9210-20eee99ce285", "Sergio Li" },
    Shipped{ "misty_pines", "1fdcce21-5100-0c34-bc39-e11d5961e088", "Minku Kang" },
};
constexpr std::string_view kOwn = "own:";
constexpr std::string_view kHome = "home:";
// A phone's photo has 2 to 8 MB
constexpr size_t kMostBytes = 12 * 1024 * 1024;
constexpr size_t kMostOwn = 100;

// What is written on a photo sits in two of its corners: the photographer's
// name at the top right, the time at the bottom left. In pixels, as "Wall
// credit" and "Wall time" are.
constexpr int kFromSide = 28;
constexpr int kFromEdge = 18;
constexpr int kTextHeight = 24;
constexpr int kNameWidth = 220;
constexpr int kTimeWidth = 110;

// Those of a part of the wall, every `step`th each way: the picture is in the
// middle of `wall`, and beside it the wall is black
std::vector<Tint> PixelsOf(const Gallery::Ready& picture, const Gallery::Size& wall, int left, int top, int width,
                           int height, int step)
{
    using Format = Deki::Texture2D::TextureFormat;
    const Deki2D::Sprite& sprite = *picture.sprite;
    if (!sprite.data || (sprite.format != Format::RGB565 && sprite.format != Format::RGB565A8))
    {
        return {};
    }
    left -= (wall.width - picture.width) / 2;
    top -= (wall.height - picture.height) / 2;
    const size_t bytes = Deki::Texture2D::GetBytesPerPixel(sprite.format);
    std::vector<Tint> pixels;
    pixels.reserve(static_cast<size_t>((width / step + 1) * (height / step + 1)));
    for (int y = top; y < top + height; y += step)
    {
        for (int x = left; x < left + width; x += step)
        {
            uint16_t pixel = 0;
            if (x >= 0 && y >= 0 && x < picture.width && y < picture.height)
            {
                const size_t at = static_cast<size_t>(picture.y + y) * sprite.width + picture.x + x;
                std::memcpy(&pixel, sprite.data + at * bytes, sizeof(pixel));
            }
            const Deki::Color c = Deki::Color::FromRGB565(pixel);
            pixels.push_back({ static_cast<float>(c.r), static_cast<float>(c.g), static_cast<float>(c.b) });
        }
    }
    return pixels;
}

void BlendIn(Gallery::Ready& picture, const Gallery::Size& wall)
{
    const Tint photo =
        MeanOf(PixelsOf(picture, { picture.width, picture.height }, 0, 0, picture.width, picture.height, 16));
    picture.name = BlendInto(
        PixelsOf(picture, wall, wall.width - kFromSide - kNameWidth, kFromEdge, kNameWidth, kTextHeight, 2), photo);
    picture.time = BlendInto(
        PixelsOf(picture, wall, kFromSide, wall.height - kFromEdge - kTextHeight, kTimeWidth, kTextHeight, 2), photo);
}
}

Gallery::~Gallery()
{
    {
        const std::scoped_lock lock(m_Mutex);
        m_Stop = true;
        m_Drop = true;
    }
    m_Wake.notify_all();
    if (m_Thread.joinable())
    {
        m_Thread.join();
    }
}

void Gallery::Look()
{
    m_Ids.clear();
    for (const Shipped& photo : kPhotos)
    {
        m_Ids.emplace_back(photo.id);
    }
    const std::vector<std::string> files = Store::PictureFiles(kMostOwn);
    m_Own = files.size();
    for (const std::string& file : files)
    {
        m_Ids.push_back(std::string(kOwn) + file);
    }
}

std::string_view Gallery::By(std::string_view id)
{
    const auto photo = std::ranges::find(kPhotos, id, &Shipped::id);
    return photo != kPhotos.end() ? photo->by : std::string_view();
}

void Gallery::SetHome(std::vector<std::string> photos)
{
    for (std::string& id : photos)
    {
        id.insert(0, kHome);
    }
    if (photos == m_HomeIds)
    {
        return;
    }
    // With none before, all are new: that is another folder, or the start
    if (!m_HomeIds.empty())
    {
        const auto fresh = std::ranges::find_if(photos, [this](const std::string& id)
                                                { return !std::ranges::contains(m_HomeIds, id); });
        m_New = fresh != photos.end() ? *fresh : std::string();
    }
    m_HomeIds = std::move(photos);
    ++m_Changes;
}

std::string Gallery::TakeNew()
{
    return std::exchange(m_New, {});
}

void Gallery::Where(const std::string& photo, std::optional<HttpPlace> place)
{
    if (m_Asking.empty() || std::string_view(m_Asking).substr(kHome.size()) != photo)
    {
        return;
    }
    const auto job = std::ranges::find(m_Waiting, std::exchange(m_Asking, {}), &Job::id);
    if (job == m_Waiting.end())
    {
        return;
    }
    if (place)
    {
        job->place = std::move(place);
        return;
    }
    m_Ready.push_back({ .ticket = job->ticket });
    m_Waiting.erase(job);
}

int Gallery::Ask(const std::string& id, const Size& size)
{
    m_Waiting.push_back({ .ticket = ++m_LastTicket, .id = id, .size = size });
    return m_LastTicket;
}

void Gallery::Forget(int ticket)
{
    const bool dropped = std::erase_if(m_Waiting, [ticket](const Job& job) { return job.ticket == ticket; }) > 0 ||
                         std::erase_if(m_Ready, [ticket](const Ready& ready) { return ready.ticket == ticket; }) > 0;
    if (!dropped)
    {
        // The thread has it now
        m_Forgotten.push_back(ticket);
        m_Drop = m_Drop || ticket == m_Making;
    }
}

std::optional<Gallery::Ready> Gallery::Take(int ticket)
{
    const auto found = std::ranges::find(m_Ready, ticket, &Ready::ticket);
    if (found == m_Ready.end())
    {
        return std::nullopt;
    }
    Ready ready = std::move(*found);
    m_Ready.erase(found);
    return ready;
}

void Gallery::Update()
{
    {
        const std::scoped_lock lock(m_Mutex);
        if (m_Made)
        {
            if (std::erase(m_Forgotten, m_Made->ticket) == 0)
            {
                m_Ready.push_back(*std::move(m_Made));
            }
            m_Made.reset();
            m_Making = 0;
        }
        if (m_Busy || m_Waiting.empty())
        {
            return;
        }
    }
    if (const Job& first = m_Waiting.front(); first.id.starts_with(kHome) && !first.place)
    {
        if (first.id != m_Asking && m_AskWhere)
        {
            m_Asking = first.id;
            // It may say so at once, and then this one is gone
            m_AskWhere(m_Asking.substr(kHome.size()));
        }
        return;
    }
    Job job = std::move(m_Waiting.front());
    m_Waiting.pop_front();
    if (!job.id.starts_with(kOwn) && !job.place)
    {
        // Here and not on the thread: its stack is where the flash cannot be
        // read from
        const auto file = std::ranges::find(kPhotos, job.id, &Shipped::id);
        if (const std::unique_ptr<Picture> picture = file != kPhotos.end() ? Picture::Open(file->guid) : nullptr)
        {
            job.png = std::move(picture->png);
        }
    }
    if (!m_Thread.joinable())
    {
        Start();
    }
    {
        const std::scoped_lock lock(m_Mutex);
        m_Making = job.ticket;
        m_Drop = false;
        m_Job = std::move(job);
        m_Busy = true;
    }
    m_Wake.notify_all();
}

void Gallery::Start()
{
#ifdef ESP_PLATFORM
    // As HomeLink's: the core that does not draw, with its stack in the large
    // memory. More of it: a photo can come over a secure connection
    esp_pthread_cfg_t config = esp_pthread_get_default_config();
    config.pin_to_core = (xPortGetCoreID() + 1) % portNUM_PROCESSORS;
    config.prio = 1;
    config.thread_name = "gallery";
    config.stack_size = 20 * 1024;
    config.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    esp_pthread_set_cfg(&config);
#endif
    m_Thread = std::thread([this] { Run(); });
#ifdef ESP_PLATFORM
    config = esp_pthread_get_default_config();
    esp_pthread_set_cfg(&config);
#endif
}

void Gallery::Run()
{
    std::unique_lock lock(m_Mutex);
    while (true)
    {
        m_Wake.wait(lock, [this] { return m_Stop || m_Job; });
        if (m_Stop)
        {
            return;
        }
        Job job = *std::move(m_Job);
        m_Job.reset();
        lock.unlock();
        Ready made = job.place ? Fetch(job) : Make(job);
        lock.lock();
        m_Made = std::move(made);
        m_Busy = false;
    }
}

Gallery::Ready Gallery::Fetch(const Job& job)
{
    Ready out{ .ticket = job.ticket };
    std::string file;
    if (HttpFile(*job.place, kMostBytes, file, m_Drop) != 200)
    {
        return out;
    }
    const std::optional<PhotoShape> shape = ShapeOf(file);
    if (!shape)
    {
        return out;
    }
    const WallSize size = OnWall(*shape, job.size.width, job.size.height);
    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->width = size.width;
    sprite->height = size.height;
    sprite->format = Deki::Texture2D::TextureFormat::RGB565;
    sprite->hasTransparency = false;
    sprite->hasAlpha = false;
    sprite->data = static_cast<uint8_t*>(Deki::Memory::Allocate(
        static_cast<size_t>(size.width) * size.height * sizeof(uint16_t), Deki::Memory::External));
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    if (!sprite->data || !DrawPhoto(file, *shape, size, reinterpret_cast<uint16_t*>(sprite->data), m_Drop))
    {
        return out;
    }
    out.sprite = std::move(sprite);
    out.width = size.width;
    out.height = size.height;
    BlendIn(out, job.size);
    return out;
}

Gallery::Ready Gallery::Make(Job& job)
{
    namespace Png = Deki2D::Png;
    Ready out{ .ticket = job.ticket };
    if (job.id.starts_with(kOwn))
    {
        const std::string path = Store::PictureFolder() + job.id.substr(kOwn.size());
        Deki::AssetManager::ReadWholeFile(path, job.png, Deki::Memory::External);
    }
    Png::Info info;
    if (!job.png || Png::ReadInfo(job.png.Data(), job.png.Bytes(), info) != Png::Result::Ok || info.width == 0 ||
        info.height == 0)
    {
        return out;
    }
    int width = job.size.width;
    int height = job.size.height;
    if (job.size.fill)
    {
        // As large as covers all of it, never larger than it is
        const float scale = std::min(1.0f, std::max(static_cast<float>(width) / static_cast<float>(info.width),
                                                    static_cast<float>(height) / static_cast<float>(info.height)));
        width = static_cast<int>(std::ceil(static_cast<float>(info.width) * scale));
        height = static_cast<int>(std::ceil(static_cast<float>(info.height) * scale));
    }
    out.sprite.reset(Deki2D::CreateSpriteFromPng(job.png.Data(), job.png.Bytes(), width, height));
    if (out.sprite)
    {
        out.width = std::min(static_cast<int>(out.sprite->width), job.size.width);
        out.height = std::min(static_cast<int>(out.sprite->height), job.size.height);
        out.x = (out.sprite->width - out.width) / 2;
        out.y = (out.sprite->height - out.height) / 2;
        BlendIn(out, job.size);
    }
    return out;
}

}
