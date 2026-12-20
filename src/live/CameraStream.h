#pragma once

// A camera's moving picture, as Home Assistant passes it on
// (/api/camera_proxy_stream): one connection that keeps sending pictures. A
// thread of its own reads them and makes the newest one ready to draw; those
// that come while it is busy are left out.

#include "live/HomePictures.h"
#include "live/VideoFrames.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace Home
{

class CameraStream
{
public:
    ~CameraStream();

    void Start(const std::string& server, const std::string& token);
    // Watches `want.path` until Stop.
    void Watch(HomePictures::Want want);
    void Stop();
    bool Watching() const { return m_Watching; }
    // The newest picture, or why there is none, once each.
    std::optional<HomePictures::Ready> Take();
    // Home Assistant gives no moving picture of it: only stills will do.
    bool Still() const { return m_Still; }

private:
    void Run();
    // Until it ends, or the watch does
    void Follow(const HomePictures::Want& want);
    // What the thread that reads the stream gives the one that makes its
    // pictures ready
    struct Making
    {
        std::mutex mutex;
        std::condition_variable wake;
        // Under `mutex`
        std::optional<std::string> newest{};
        bool end = false;
    };
    // Until `making` ends
    void Make(const HomePictures::Want& want, Making& making);
    void Hand(HomePictures::Ready ready);
    // There is no picture waiting to be taken.
    bool Room();
    // One that will not be shown: let go of by the thread that draws, as
    // every picture is (the renderer keeps note of them).
    void Drop(HomePictures::Ready ready);

    std::string m_Server;
    std::string m_Token;

    std::atomic<bool> m_End{ false };
    // Stop, or another to watch
    std::atomic<bool> m_Change{ false };
    std::atomic<bool> m_Still{ false };
    bool m_Watching = false;
    std::mutex m_Mutex;
    std::condition_variable m_Wake;
    // Under m_Mutex
    std::optional<HomePictures::Want> m_Want{};
    std::optional<HomePictures::Ready> m_Ready{};
    std::vector<HomePictures::Ready> m_Old{};
    bool m_NotLetIn = false;
    // The thread's own
    VideoFrames m_Frames;
    std::thread m_Thread;
};

}
