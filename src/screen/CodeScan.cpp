#include "screen/CodeScan.h"

#include "Camera.h"
#include "DekiQr.h"
#include "Sprite.h"
#include "SpriteComponent.h"
#include "screen/RoomLight.h"

#include <deki/providers/Memory.h>

#include <algorithm>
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
// The middle of the picture, as large as it is high: what is shown is what is
// read
int SideOf(const DekiCamera::IDekiCamera& camera)
{
    return std::min(camera.GetWidth(), camera.GetHeight());
}

// Every second pixel of it is shown ("Wifi scan picture")
constexpr int kView = 300;
}

CodeScan::~CodeScan()
{
    // What shows the pictures may have gone before this
    CameraRest::SetHolder(nullptr);
    TurnOff();
    {
        const std::scoped_lock lock(m_Mutex);
        m_Stop = true;
    }
    m_Wake.notify_all();
    if (m_Thread.joinable())
    {
        m_Thread.join();
    }
}

bool CodeScan::HasCamera()
{
    return DekiCamera::Camera::GetCurrent() != nullptr;
}

void CodeScan::Wire(const Parts& parts)
{
    m_View = parts.Get<Deki2D::SpriteComponent>("Wifi scan picture");
}

bool CodeScan::Start()
{
    DekiCamera::IDekiCamera* camera = DekiCamera::Camera::GetCurrent();
    if (m_On || !camera)
    {
        return m_On;
    }
    if (!TurnOn())
    {
        return false;
    }
    CameraRest::SetHolder(
        [this](bool on)
        {
            if (on)
            {
                TurnOn();
            }
            else
            {
                TurnOff();
            }
        });
    {
        const std::scoped_lock lock(m_Mutex);
        m_Text.reset();
    }
    if (!m_Thread.joinable())
    {
        StartThread();
    }
    return true;
}

bool CodeScan::TurnOn()
{
    // What measures the light with it gives it back within a few frames
    CameraTurn().lock();
    m_On = StartCamera(*DekiCamera::Camera::GetCurrent());
    if (!m_On)
    {
        CameraTurn().unlock();
    }
    return m_On;
}

void CodeScan::Stop()
{
    CameraRest::SetHolder(nullptr);
    if (!m_On)
    {
        return;
    }
    TurnOff();
    if (m_View)
    {
        m_View->sprite = nullptr;
    }
    m_Shown.reset();
}

void CodeScan::TurnOff()
{
    if (!m_On)
    {
        return;
    }
    m_On = false;
    {
        // The thread is done copying from the camera before it goes
        std::unique_lock lock(m_Mutex);
        m_Wake.wait(lock, [this] { return m_Picture.empty(); });
    }
    if (DekiCamera::IDekiCamera* camera = DekiCamera::Camera::GetCurrent())
    {
        camera->Stop();
    }
    CameraTurn().unlock();
}

std::optional<std::string> CodeScan::Update()
{
    if (!m_On)
    {
        return std::nullopt;
    }
    const std::unique_lock lock(m_Mutex, std::try_to_lock);
    if (!lock || !m_Picture.empty())
    {
        return std::nullopt;
    }
    const std::span<const uint16_t> picture = DekiCamera::Camera::GetCurrent()->Take();
    if (!picture.empty())
    {
        Show(picture);
        if (!m_Reading)
        {
            m_Reading = true;
            m_Picture = picture;
            m_Wake.notify_all();
        }
    }
    if (m_View && m_Shown && m_View->sprite.Get() != m_Shown.get())
    {
        m_View->sprite = m_Shown.get();
    }
    return std::exchange(m_Text, std::nullopt);
}

// As a mirror shows it, so that moving the phone to the right moves it to the
// right here too.
void CodeScan::Show(std::span<const uint16_t> picture)
{
    const DekiCamera::IDekiCamera& camera = *DekiCamera::Camera::GetCurrent();
    const int side = SideOf(camera);
    const int width = camera.GetWidth();
    const int left = (width - side) / 2;
    const int top = (camera.GetHeight() - side) / 2;

    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->width = kView;
    sprite->height = kView;
    sprite->format = Deki::Texture2D::TextureFormat::RGB565;
    sprite->hasTransparency = false;
    sprite->hasAlpha = false;
    sprite->data = static_cast<uint8_t*>(
        Deki::Memory::Allocate(static_cast<size_t>(kView) * kView * sizeof(uint16_t), Deki::Memory::External));
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    if (!sprite->data || !m_View)
    {
        return;
    }
    auto* out = reinterpret_cast<uint16_t*>(sprite->data);
    for (int y = 0; y < kView; ++y)
    {
        const uint16_t* row = picture.data() + static_cast<size_t>(top + y * side / kView) * width + left;
        for (int x = 0; x < kView; ++x)
        {
            *out++ = row[side - 1 - x * side / kView];
        }
    }
    m_View->sprite = sprite.get();
    // The old one goes only now that nothing draws it
    m_Shown = std::move(sprite);
}

void CodeScan::StartThread()
{
#ifdef ESP_PLATFORM
    // As HomeLink's: the core that does not draw, with its stack in the large
    // memory
    esp_pthread_cfg_t config = esp_pthread_get_default_config();
    config.pin_to_core = (xPortGetCoreID() + 1) % portNUM_PROCESSORS;
    config.prio = 1;
    config.thread_name = "codes";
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

void CodeScan::Run()
{
    std::unique_lock lock(m_Mutex);
    while (true)
    {
        m_Wake.wait(lock, [this] { return m_Stop || !m_Picture.empty(); });
        if (m_Stop)
        {
            return;
        }
        const std::span<const uint16_t> picture = m_Picture;
        const DekiCamera::IDekiCamera& camera = *DekiCamera::Camera::GetCurrent();
        const int side = SideOf(camera);
        const int width = camera.GetWidth();
        const int left = (width - side) / 2;
        const int top = (camera.GetHeight() - side) / 2;
        lock.unlock();

        const size_t pixels = static_cast<size_t>(side) * side;
        if (m_Grey.Count() != pixels)
        {
            m_Grey = Deki::Buffer<uint8_t>(pixels, Deki::Memory::External);
        }
        const std::span<uint8_t> grey = m_Grey ? std::span(m_Grey.Data(), pixels) : std::span<uint8_t>();
        for (int y = 0; y < side && !grey.empty(); ++y)
        {
            DekiCamera::ToGrey(picture.subspan(static_cast<size_t>(top + y) * width + left, side),
                               grey.subspan(static_cast<size_t>(y) * side, side));
        }

        lock.lock();
        m_Picture = {};
        lock.unlock();
        m_Wake.notify_all();

        std::optional<DekiQr::Found> found = DekiQr::Read(grey, side, side);

        lock.lock();
        if (found)
        {
            m_Text = std::move(found->text);
        }
        m_Reading = false;
    }
}

}
