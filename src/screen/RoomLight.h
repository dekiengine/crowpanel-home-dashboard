#pragma once

// How bright the room is, from the panel's camera. It is on for two seconds
// now and then, on a thread of its own, and only while this is wanted. A
// picture is boiled down to one number right where the camera left it: none is
// kept, shown or sent.

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace DekiCamera
{
class IDekiCamera;
}

namespace Home
{

// Held by who has the camera on: this, or the reader of QR codes.
std::mutex& CameraTurn();

// Once, before the camera is first started and before the app's own threads:
// lets StartCamera choose where the camera's driver gets its memory.
void PrepareCameraMemory();

// The camera's interrupt runs while flash is written, as the display's does,
// so ESP-IDF takes only internal memory for it. Plain new gives PSRAM once
// little internal memory is left, and the camera did not start. Call it with
// CameraTurn held.
bool StartCamera(DekiCamera::IDekiCamera& camera);

// The camera is off for as long as this lives, on the main thread. When a
// picture ends, its driver empties the cache of the one before, and while the
// board's flash is written or read there is no cache: it waits for ever, and
// the panel restarts. So whatever is kept is written and read with one of these.
class CameraRest
{
public:
    CameraRest();
    ~CameraRest();
    CameraRest(const CameraRest&) = delete;
    CameraRest& operator=(const CameraRest&) = delete;

    // The reader of QR codes, which has the camera on over many frames: how to
    // turn it off and on. Nothing once it is done with it.
    static void SetHolder(std::function<void(bool on)> turn);
};

class RoomLight
{
public:
    ~RoomLight();

    // Each frame. Not wanted, the camera goes off at once.
    void Update(bool wanted);
    // In stops (ScreenSettings.h); none until it was measured.
    std::optional<float> Stops() const;

private:
    void StartThread();
    void Run();
    void Measure();

    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_Wake;
    std::atomic<bool> m_Wanted{ false };
    std::atomic<bool> m_Stop{ false };
    std::atomic<float> m_Stops{ -1.0f };
};

}
