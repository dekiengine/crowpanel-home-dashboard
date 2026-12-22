#pragma once

// How bright the room is, from the panel's camera. It is on for two seconds
// now and then, on a thread of its own, and only while this is wanted. A
// picture is boiled down to one number right where the camera left it: none is
// kept, shown or sent.

#include <atomic>
#include <condition_variable>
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
