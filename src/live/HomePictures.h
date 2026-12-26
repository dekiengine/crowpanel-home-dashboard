#pragma once

// Pictures Home Assistant has: what a camera sees now, the cover of what is
// playing. Fetching one can take seconds and reading it a good part of one, so
// a thread of its own does both.

#include "Sprite.h"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <atomic>

namespace Home
{

class HomePictures
{
public:
    // What each is for: it has one picture under way at a time.
    // From 0 on, the covers of what plays (LiveFaces)
    static constexpr size_t kCovers = 4;
    // And from there, the cameras on the tiles (LiveStills)
    static constexpr size_t kStills = kCovers;
    struct Want
    {
        // On the server: "/api/camera_proxy/camera.door"
        std::string path{};
        // In pixels, all of it filled
        int width = 0;
        int height = 0;
        // Its corners see-through, rounded by so many pixels
        float round = 0.0f;
        // So many rows at the bottom dark, to write on
        int shade = 0;
        // So many times larger than it has to be to fill it
        float closer = 1.0f;
    };
    enum class Trouble : uint8_t
    {
        None,
        // The server, or what it asked in its turn
        NoAnswer,
        // Home Assistant does not take the panel's key
        NotLetIn,
        // There is no such thing
        Gone,
        Off,
        // Not a JPEG or PNG, or too large
        Unreadable,
    };
    struct Ready
    {
        Trouble trouble = Trouble::None;
        std::unique_ptr<Deki2D::Sprite> sprite{};
        // As it is there (Want::closer)
        float closer = 1.0f;
    };

    ~HomePictures();

    // `file`, a JPEG or a PNG, as `want` has it.
    static Ready Picture(std::string_view file, const Want& want);

    void Start(const std::string& server, const std::string& token);
    // In the place of what was asked before for the same.
    void Ask(size_t what, Want want);
    std::optional<Ready> Take(size_t what);

private:
    static constexpr size_t kKinds = kStills + 8;
    struct Slot
    {
        std::optional<Want> want{};
        std::optional<Ready> ready{};
        // Goes up with each asked, so that a late answer is known as one
        int asked = 0;
    };

    void Run();
    Ready Fetch(const Want& want);

    std::string m_Server;
    std::string m_Token;
    // The thread's own
    bool m_NotLetIn = false;
    // The one whose turn it is: each gets one, however often another asks
    size_t m_Turn = 0;

    std::atomic<bool> m_Stop{ false };
    std::mutex m_Mutex;
    std::condition_variable m_Wake;
    // Under m_Mutex
    std::array<Slot, kKinds> m_Slots{};
    std::thread m_Thread;
};

}
