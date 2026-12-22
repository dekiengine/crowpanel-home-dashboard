#include "screen/RoomLight.h"

#include "Camera.h"
#include "screen/ScreenSettings.h"

#include <deki/LogSystem.h>

#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

#ifdef ESP_PLATFORM
#include "DekiI2C.h"
#include "deki-esp32-integration/ESP32MemoryProvider.h"
#include <esp_heap_caps.h>
#include <esp_pthread.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace Home
{

namespace
{
constexpr auto kEvery = std::chrono::seconds(20);
constexpr auto kLook = std::chrono::milliseconds(30);
// It has settled on the light long before that
constexpr auto kLongest = std::chrono::milliseconds(2500);
// Pictures on their way when the sensor was set otherwise
constexpr int kSettled = 3;

#ifdef ESP_PLATFORM
// The thread that is starting the camera; CameraTurn allows one at a time
std::atomic<TaskHandle_t> s_Starting{ nullptr };

// Deki's own, but what that thread makes with new goes to internal memory.
// Both give every block back the same way, so either may free the other's.
class CameraMemory : public Deki::ESP32MemoryProvider
{
public:
    void* AllocateRaw(size_t size) override
    {
        const TaskHandle_t starting = s_Starting;
        if (starting && starting == xTaskGetCurrentTaskHandle())
        {
            if (void* block = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT))
            {
                return block;
            }
        }
        return ESP32MemoryProvider::AllocateRaw(size);
    }
};
#endif

struct Exposure
{
    int lines = 0;
    int analog = 0;
    int fine = 0;

    bool operator==(const Exposure&) const = default;
};

// What the camera's driver set the SC2336 to: it follows the light, and a
// picture alone does not tell how much of that there was.
std::optional<Exposure> ReadExposure()
{
#ifdef ESP_PLATFORM
    constexpr int kCameraBus = 1;
    constexpr uint8_t kSensor = 0x30;
    DekiI2c::IDekiI2C* bus = DekiI2c::DekiI2C::GetBus(kCameraBus);
    constexpr std::array<uint8_t, 5> kRegisters{ 0x00, 0x01, 0x02, 0x07, 0x09 };
    std::array<int, kRegisters.size()> value{};
    for (size_t i = 0; i < kRegisters.size(); ++i)
    {
        const std::array<uint8_t, 2> where{ 0x3E, kRegisters[i] };
        uint8_t read = 0;
        if (!bus || !bus->WriteRead(kSensor, where.data(), where.size(), &read, 1))
        {
            return std::nullopt;
        }
        value[i] = read;
    }
    return Exposure{ .lines = value[0] << 12 | value[1] << 4 | value[2] >> 4, .analog = value[4], .fine = value[3] };
#else
    return std::nullopt;
#endif
}

float GainOf(const Exposure& e)
{
    // 00, 08, 09, 0B, 0F, 1F: each doubles the one before it
    return static_cast<float>(1 << std::popcount(static_cast<unsigned>(e.analog))) * static_cast<float>(e.fine) /
           128.0f;
}

float AverageOf(std::span<const uint16_t> picture)
{
    // Not in step with the rows, so that every part of it counts
    constexpr size_t kStep = 211;
    uint32_t sum = 0;
    uint32_t count = 0;
    for (size_t i = 0; i < picture.size(); i += kStep)
    {
        // Green, which has most of the light
        sum += picture[i] >> 5 & 0x3F;
        ++count;
    }
    return count > 0 ? static_cast<float>(sum) / static_cast<float>(count) / 63.0f : 0.0f;
}
}

std::mutex& CameraTurn()
{
    static std::mutex s_Turn;
    return s_Turn;
}

void PrepareCameraMemory()
{
#ifdef ESP_PLATFORM
    static bool s_Done = false;
    if (std::exchange(s_Done, true))
    {
        return;
    }
    auto memory = std::make_unique<CameraMemory>();
    if (memory->Initialize())
    {
        Deki::Memory::SetBackend(memory.release());
    }
#endif
}

bool StartCamera(DekiCamera::IDekiCamera& camera)
{
#ifdef ESP_PLATFORM
    s_Starting = xTaskGetCurrentTaskHandle();
    const bool started = camera.Start();
    s_Starting = nullptr;
    return started;
#else
    return camera.Start();
#endif
}

namespace
{
std::function<void(bool on)> s_Holder;
// More than one can be at rest in one another
int s_Resting = 0;
std::atomic<bool> s_Rest{ false };
}

CameraRest::CameraRest()
{
    if (s_Resting++ > 0)
    {
        return;
    }
    if (s_Holder)
    {
        s_Holder(false);
    }
    // What measures the light sees this and gives the camera back
    s_Rest = true;
    CameraTurn().lock();
}

CameraRest::~CameraRest()
{
    if (--s_Resting > 0)
    {
        return;
    }
    CameraTurn().unlock();
    s_Rest = false;
    if (s_Holder)
    {
        s_Holder(true);
    }
}

void CameraRest::SetHolder(std::function<void(bool on)> turn)
{
    s_Holder = std::move(turn);
}

RoomLight::~RoomLight()
{
    {
        const std::scoped_lock lock(m_Mutex);
        m_Wanted = false;
        m_Stop = true;
    }
    m_Wake.notify_all();
    if (m_Thread.joinable())
    {
        m_Thread.join();
    }
}

void RoomLight::Update(bool wanted)
{
    if (wanted == m_Wanted || (wanted && !DekiCamera::Camera::GetCurrent()))
    {
        return;
    }
    {
        const std::scoped_lock lock(m_Mutex);
        m_Wanted = wanted;
    }
    if (wanted && !m_Thread.joinable())
    {
        StartThread();
    }
    m_Wake.notify_all();
}

std::optional<float> RoomLight::Stops() const
{
    const float stops = m_Stops;
    return stops >= 0.0f ? std::optional(stops) : std::nullopt;
}

void RoomLight::StartThread()
{
#ifdef ESP_PLATFORM
    // On this core: the camera shares an interrupt with the display, and
    // ESP-IDF gives both only to the same one.
    esp_pthread_cfg_t config = esp_pthread_get_default_config();
    config.pin_to_core = xPortGetCoreID();
    config.prio = 1;
    config.thread_name = "light";
    config.stack_size = 8 * 1024;
    config.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    esp_pthread_set_cfg(&config);
#endif
    m_Thread = std::thread([this] { Run(); });
#ifdef ESP_PLATFORM
    config = esp_pthread_get_default_config();
    esp_pthread_set_cfg(&config);
#endif
}

void RoomLight::Run()
{
#ifdef ESP_PLATFORM
    // Drawing goes before it. Not in the settings above, which take 0 for none
    vTaskPrioritySet(nullptr, tskIDLE_PRIORITY);
#endif
    while (true)
    {
        {
            std::unique_lock lock(m_Mutex);
            m_Wake.wait(lock, [this] { return m_Stop || m_Wanted; });
            if (m_Stop)
            {
                return;
            }
        }
        Measure();
        std::unique_lock lock(m_Mutex);
        m_Wake.wait_for(lock, kEvery, [this] { return m_Stop || !m_Wanted; });
    }
}

void RoomLight::Measure()
{
    const std::unique_lock turn(CameraTurn(), std::try_to_lock);
    DekiCamera::IDekiCamera* camera = DekiCamera::Camera::GetCurrent();
    if (!turn || !camera || !StartCamera(*camera))
    {
        return;
    }
    const auto end = std::chrono::steady_clock::now() + kLongest;
    std::optional<Exposure> set;
    int same = 0;
    while (m_Wanted && !s_Rest && std::chrono::steady_clock::now() < end)
    {
        std::this_thread::sleep_for(kLook);
        // Before the picture is taken, which may set it anew
        const std::optional<Exposure> now = ReadExposure();
        const std::span<const uint16_t> picture = camera->Take();
        if (!now || picture.empty())
        {
            continue;
        }
        same = now == set ? same + 1 : 1;
        set = now;
        const float average = AverageOf(picture);
        // White all over says only that there is more light than that
        constexpr float kWhite = 0.8f;
        constexpr int kFewLines = 8;
        if (same >= kSettled && (average < kWhite || now->lines <= kFewLines))
        {
            const float stops = RoomStops(average, static_cast<float>(now->lines), GainOf(*now));
            DEKI_LOG_INTERNAL("SmartHome: the room is at %.1f stops (%.3f at %d lines, gain %.1f)", stops, average,
                              now->lines, GainOf(*now));
            m_Stops = stops;
            break;
        }
    }
    camera->Stop();
}

}
