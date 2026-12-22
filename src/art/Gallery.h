#pragma once

// The pictures there are to show while nobody uses the panel: the photos in
// Home Assistant, or without any those that come with the panel and somebody's
// own from the SD card. Fetching a file and turning it into a picture takes a
// second or more on the board, so a thread of its own does it, one after the
// other.

#include "Sprite.h"
#include "art/Blend.h"
#include "net/Http.h"

#include <deki/providers/Buffer.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Home
{

class Gallery
{
public:
    // How large it is wanted, in pixels.
    struct Size
    {
        int width = 0;
        int height = 0;
        // All of that, its edges cut where it has another shape; else the
        // whole picture within it
        bool fill = true;
    };
    struct Ready
    {
        int ticket = 0;
        // Nothing when the file cannot be read
        std::unique_ptr<Deki2D::Sprite> sprite{};
        // The part of it to show
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        // For the photographer's name on it, and the time
        Blend name{};
        Blend time{};
    };

    ~Gallery();

    // Those to show: Home Assistant's when it has any, else the panel's.
    const std::vector<std::string>& Ids() const { return m_HomeIds.empty() ? m_Ids : m_HomeIds; }
    bool FromHome() const { return !m_HomeIds.empty(); }
    // Their ids: a name for the panel's own, "own:beach.png" for somebody's.
    const std::vector<std::string>& Panel() const { return m_Ids; }
    size_t Own() const { return m_Own; }
    // Who took a photo; empty for somebody's own.
    static std::string_view By(std::string_view id);
    // Looks what there is now.
    void Look();

    // The photos in Home Assistant now, by the id it has for each.
    void SetHome(std::vector<std::string> photos);
    // Goes up when those are others than before.
    int Changes() const { return m_Changes; }
    // One that came since it last looked, once; empty for none.
    std::string TakeNew();
    // Whom to ask where a photo in Home Assistant is; the answer to Where,
    // nothing for nowhere.
    void OnWhere(std::function<void(const std::string&)> ask) { m_AskWhere = std::move(ask); }
    void Where(const std::string& photo, std::optional<HttpPlace> place);

    // The ticket its answer will have.
    int Ask(const std::string& id, const Size& size);
    // Nobody wants that answer any more; it has not come yet.
    void Forget(int ticket);
    // Each frame: hands the thread its next one.
    void Update();
    // An answer with that ticket.
    std::optional<Ready> Take(int ticket);

private:
    struct Job
    {
        int ticket = 0;
        std::string id{};
        Size size{};
        Deki::Buffer<uint8_t> png{};
        // One in Home Assistant
        std::optional<HttpPlace> place{};
    };

    void Start();
    void Run();
    static Ready Make(Job& job);
    // One from Home Assistant; it ends early when nobody wants it any more
    Ready Fetch(const Job& job);

    std::vector<std::string> m_Ids;
    size_t m_Own = 0;
    std::vector<std::string> m_HomeIds;
    std::string m_New;
    int m_Changes = 0;
    std::function<void(const std::string&)> m_AskWhere;
    // The one whose place is asked for
    std::string m_Asking;
    int m_LastTicket = 0;
    std::deque<Job> m_Waiting;
    std::vector<Ready> m_Ready;
    std::vector<int> m_Forgotten;

    // The ticket the thread has, 0 for none
    int m_Making = 0;
    // It is to let go of that
    std::atomic<bool> m_Drop{ false };
    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_Wake;
    // Under the mutex
    std::optional<Job> m_Job;
    std::optional<Ready> m_Made;
    bool m_Busy = false;
    bool m_Stop = false;
};

}
