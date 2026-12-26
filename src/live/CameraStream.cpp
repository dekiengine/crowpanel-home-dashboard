#include "live/CameraStream.h"

#include "ha/HomeSetup.h"
#include "net/Http.h"

#include <chrono>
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
// Between two looks for more of the stream, and for room for a picture made
constexpr std::chrono::milliseconds kReadWait{ 2 };
constexpr std::chrono::milliseconds kHandWait{ 2 };
using Clock = std::chrono::steady_clock;
using Trouble = HomePictures::Trouble;
// Home Assistant itself gives a camera ten seconds
constexpr int kOpenMs = 12000;
// With nothing new so long, it starts again
constexpr auto kQuiet = std::chrono::seconds(15);
constexpr auto kAgain = std::chrono::seconds(3);
// So many that cannot be read before any could: then its stills, which Home
// Assistant makes smaller, may be
constexpr int kMostUnread = 3;

// The core that does not draw, asked from the one that does, and this one
int OtherCore()
{
#ifdef ESP_PLATFORM
    return (xPortGetCoreID() + 1) % portNUM_PROCESSORS;
#else
    return 0;
#endif
}

int SameCore()
{
#ifdef ESP_PLATFORM
    return xPortGetCoreID();
#else
    return 0;
#endif
}

// As HomePictures': on `core`, with its stack in the large memory, more of it
// for the secure connection's handshake and for a picture read without the
// chip's decoder
template <typename Work>
std::thread OnOtherThread([[maybe_unused]] const char* name, [[maybe_unused]] int core, Work work)
{
#ifdef ESP_PLATFORM
    esp_pthread_cfg_t config = esp_pthread_get_default_config();
    config.pin_to_core = core;
    config.prio = 1;
    config.thread_name = name;
    config.stack_size = 16 * 1024;
    config.stack_alloc_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    esp_pthread_set_cfg(&config);
#endif
    std::thread thread(std::move(work));
#ifdef ESP_PLATFORM
    config = esp_pthread_get_default_config();
    esp_pthread_set_cfg(&config);
#endif
    return thread;
}
}

CameraStream::~CameraStream()
{
    {
        const std::scoped_lock lock(m_Mutex);
        m_End = true;
        m_Change = true;
    }
    m_Wake.notify_all();
    if (m_Thread.joinable())
    {
        m_Thread.join();
    }
}

void CameraStream::Start(const std::string& server, const std::string& token)
{
    m_Server = server;
    m_Token = token;
}

void CameraStream::Watch(HomePictures::Want want)
{
    {
        const std::scoped_lock lock(m_Mutex);
        m_Want = std::move(want);
        m_Ready.reset();
        m_Old.clear();
        m_Change = true;
        m_Still = false;
    }
    m_Watching = true;
    if (!m_Thread.joinable())
    {
        m_Thread = OnOtherThread("camera", OtherCore(), [this] { Run(); });
    }
    m_Wake.notify_all();
}

void CameraStream::Stop()
{
    {
        const std::scoped_lock lock(m_Mutex);
        m_Want.reset();
        m_Ready.reset();
        m_Old.clear();
        m_Change = true;
    }
    m_Watching = false;
    m_Wake.notify_all();
}

std::optional<HomePictures::Ready> CameraStream::Take()
{
    const std::unique_lock lock(m_Mutex, std::try_to_lock);
    if (!lock)
    {
        return std::nullopt;
    }
    m_Old.clear();
    return std::exchange(m_Ready, std::nullopt);
}

void CameraStream::Hand(HomePictures::Ready ready)
{
    const std::scoped_lock lock(m_Mutex);
    if (!m_Change)
    {
        m_Ready = std::move(ready);
    }
    else
    {
        m_Old.push_back(std::move(ready));
    }
}

void CameraStream::Run()
{
    std::unique_lock lock(m_Mutex);
    while (!m_End)
    {
        if (!m_Want)
        {
            m_Wake.wait(lock);
            continue;
        }
        const HomePictures::Want want = *m_Want;
        m_Change = false;
        const bool notLetIn = m_NotLetIn;
        lock.unlock();
        if (notLetIn)
        {
            // Not asked again: Home Assistant can shut a device out that keeps
            // knocking with a wrong key
            Hand({ .trouble = Trouble::NotLetIn });
        }
        else
        {
            Follow(want);
        }
        lock.lock();
        // Only another watch helps those; a connection that broke is tried again
        if (m_NotLetIn || m_Still)
        {
            m_Wake.wait(lock, [this] { return m_Change || m_End; });
        }
        else
        {
            m_Wake.wait_for(lock, kAgain, [this] { return m_Change || m_End; });
        }
    }
}

void CameraStream::Follow(const HomePictures::Want& want)
{
    std::string why;
    const std::optional<ServerAddress> server = ReadAddress(m_Server, why);
    HttpStream http;
    if (!server || !http.Open(server->host, server->port, server->secure, want.path, m_Token, kOpenMs, m_Change))
    {
        Hand({ .trouble = Trouble::NoAnswer });
        return;
    }
    switch (http.Status())
    {
    case 200: break;
    case 401:
        {
            const std::scoped_lock lock(m_Mutex);
            m_NotLetIn = true;
        }
        Hand({ .trouble = Trouble::NotLetIn });
        return;
    case 404: Hand({ .trouble = Trouble::Gone }); return;
    case 503: Hand({ .trouble = Trouble::Off }); return;
    default:
        // Home Assistant has trouble, maybe for a moment: tried again. What it
        // says no to otherwise it has no moving picture of
        if (http.Status() >= 500)
        {
            Hand({ .trouble = Trouble::NoAnswer });
        }
        else
        {
            m_Still = true;
        }
        return;
    }
    MjpegReader reader(http.Type());
    if (reader.Broken())
    {
        m_Still = true;
        return;
    }
    std::string in;
    // Read here and made ready on a thread of their own, so that the stream
    // is read while a picture is made: what Home Assistant has sent waits in
    // a few kilobytes otherwise, and it sends no more until they are read
    Making making;
    std::thread maker = OnOtherThread("camera make", SameCore(), [this, &want, &making] { Make(want, making); });
    auto heard = Clock::now();
    while (!m_Change && !m_Still && Clock::now() - heard < kQuiet)
    {
        in.clear();
        const bool open = http.Read(in);
        reader.Add(in);
        if (std::optional<std::string> next = reader.Newest())
        {
            {
                const std::scoped_lock lock(making.mutex);
                making.newest = std::move(next);
            }
            making.wake.notify_all();
            heard = Clock::now();
        }
        if (!open || reader.Broken())
        {
            break;
        }
        if (in.empty())
        {
            std::this_thread::sleep_for(kReadWait);
        }
    }
    {
        const std::scoped_lock lock(making.mutex);
        making.end = true;
    }
    making.wake.notify_all();
    maker.join();
}

void CameraStream::Make(const HomePictures::Want& want, Making& making)
{
    bool anyRead = false;
    int unread = 0;
    // One is made ahead while the one before waits for the screen, and no
    // more than one
    std::optional<HomePictures::Ready> ahead;
    for (;;)
    {
        std::optional<std::string> file;
        {
            std::unique_lock lock(making.mutex);
            if (ahead)
            {
                making.wake.wait_for(lock, kHandWait, [&making] { return making.end; });
            }
            else
            {
                making.wake.wait(lock, [&making] { return making.end || making.newest; });
                file = std::exchange(making.newest, std::nullopt);
            }
            if (making.end)
            {
                break;
            }
        }
        if (ahead)
        {
            if (Room())
            {
                Hand(std::move(*ahead));
                ahead.reset();
            }
            continue;
        }
        // By the chip where it can; as any other picture where not
        HomePictures::Ready ready{ .sprite = m_Frames.Picture(*file, want) };
        ready.closer = m_Frames.Closer();
        if (!ready.sprite)
        {
            ready = HomePictures::Picture(*file, want);
        }
        if (ready.sprite)
        {
            anyRead = true;
            if (Room())
            {
                Hand(std::move(ready));
            }
            else
            {
                ahead = std::move(ready);
            }
        }
        else if (!anyRead && ++unread >= kMostUnread)
        {
            m_Still = true;
            break;
        }
    }
    if (ahead)
    {
        Drop(std::move(*ahead));
    }
}

bool CameraStream::Room()
{
    const std::scoped_lock lock(m_Mutex);
    return !m_Ready;
}

void CameraStream::Drop(HomePictures::Ready ready)
{
    const std::scoped_lock lock(m_Mutex);
    m_Old.push_back(std::move(ready));
}

}
