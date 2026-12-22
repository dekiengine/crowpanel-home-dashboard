#pragma once

#include "common/Parts.h"

#include <deki/providers/Buffer.h>

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>

namespace Deki2D
{
class Sprite;
class SpriteComponent;
}

namespace Home
{

// Reads a QR code with the panel's camera, showing what the camera sees. The
// camera is on between Start and Stop only, and its pictures stay in memory
// for as long as they are looked at: none is kept or sent.
class CodeScan
{
public:
    ~CodeScan();

    // This device has a camera, plugged in.
    static bool HasCamera();

    void Wire(const Parts& parts);

    // False when the camera does not start.
    bool Start();
    void Stop();
    bool IsOn() const { return m_On; }

    // Each frame while it is on: a code's text, once one is read.
    std::optional<std::string> Update();

private:
    bool TurnOn();
    void TurnOff();
    void Show(std::span<const uint16_t> picture);
    void StartThread();
    void Run();

    Deki2D::SpriteComponent* m_View = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_Shown;
    bool m_On = false;

    // Reading a code takes longer than a frame: a thread does it, one picture
    // at a time, with what is below behind the lock
    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_Wake;
    bool m_Stop = false;
    // The camera's newest, until the thread has its own copy of it: the
    // camera is not asked for another in between
    std::span<const uint16_t> m_Picture;
    bool m_Reading = false;
    std::optional<std::string> m_Text;
    // The thread's own
    Deki::Buffer<uint8_t> m_Grey;
};

}
