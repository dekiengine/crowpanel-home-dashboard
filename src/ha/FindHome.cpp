#include "ha/FindHome.h"

#include "net/Socket.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <thread>

namespace Home
{

namespace
{
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr std::string_view kService = "_home-assistant._tcp.local";
// Where everybody in the network that has something to offer listens
constexpr const char* kGroup = "224.0.0.251";
constexpr uint16_t kGroupPort = 5353;
constexpr auto kListen = 2500ms;
// Asked again: a question can get lost
constexpr auto kAskEvery = 800ms;

constexpr uint16_t kPointer = 12;
constexpr uint16_t kText = 16;
constexpr uint16_t kPlace = 33;

// Reads a packet from `at` on; everything in it is somebody else's, so
// nothing is taken without looking whether it is there.
struct Reader
{
    std::string_view in;
    size_t at = 0;
    bool bad = false;

    uint8_t Byte()
    {
        if (at >= in.size())
        {
            bad = true;
            return 0;
        }
        return static_cast<uint8_t>(in[at++]);
    }
    uint16_t Two()
    {
        const uint16_t high = Byte();
        return static_cast<uint16_t>(high << 8 | Byte());
    }
    // A name, its parts between dots. Part of it can be further up.
    std::string Name()
    {
        std::string out;
        std::optional<size_t> back;
        for (int parts = 0; !bad; ++parts)
        {
            const uint8_t size = Byte();
            if (size == 0)
            {
                break;
            }
            if (parts > 32)
            {
                // It leads round in a circle
                bad = true;
            }
            else if ((size & 0xC0) == 0xC0)
            {
                const size_t to = static_cast<size_t>(size & 0x3F) << 8 | Byte();
                back = back.value_or(at);
                at = to;
            }
            else if (size > 63 || at + size > in.size())
            {
                bad = true;
            }
            else
            {
                out += out.empty() ? "" : ".";
                out += in.substr(at, size);
                at += size;
            }
        }
        at = back.value_or(at);
        return out;
    }
};
}

std::string FindQuestion()
{
    // One question, and nothing else
    std::string out("\0\0\0\0\0\1\0\0\0\0\0\0", 12);
    std::string_view left = kService;
    while (!left.empty())
    {
        const std::string_view part = left.substr(0, left.find('.'));
        out += static_cast<char>(part.size());
        out += part;
        left.remove_prefix(std::min(left.size(), part.size() + 1));
    }
    // The end of the name, who offers it, and the answer straight back here
    out += std::string("\0\0\x0C\x80\x01", 5);
    return out;
}

bool ReadFound(std::string_view packet, const std::string& from, FoundHome& home)
{
    Reader r{ .in = packet };
    r.at = 2;
    const bool answer = (r.Byte() & 0x80) != 0;
    r.Byte();
    const int questions = r.Two();
    const int records = r.Two() + r.Two() + r.Two();
    if (!answer)
    {
        return false;
    }
    for (int q = 0; q < questions && !r.bad; ++q)
    {
        r.Name();
        r.at += 4;
    }
    bool found = false;
    uint16_t port = 8123;
    home.name = "Home Assistant";
    for (int i = 0; i < records && !r.bad; ++i)
    {
        const std::string name = r.Name();
        const uint16_t type = r.Two();
        // Its class, and how long it holds
        r.at += 6;
        const uint16_t size = r.Two();
        const size_t end = r.at + size;
        if (r.bad || end > packet.size())
        {
            break;
        }
        if (name.ends_with(kService))
        {
            found = found || type == kPointer || type == kText || type == kPlace;
            if (type == kPlace)
            {
                r.at += 4;
                port = r.Two();
            }
            while (type == kText && r.at < end)
            {
                const size_t length = r.Byte();
                std::string_view pair = packet.substr(r.at, std::min(length, end - r.at));
                r.at += length;
                constexpr std::string_view kName = "location_name=";
                if (pair.starts_with(kName) && pair.size() > kName.size())
                {
                    home.name = pair.substr(kName.size());
                }
            }
        }
        r.at = end;
    }
    home.server = "http://" + from + ":" + std::to_string(port);
    return found && port != 0 && !from.empty();
}

std::vector<FoundHome> FindHomes(const std::atomic<bool>& stop)
{
    std::vector<FoundHome> homes;
    Socket socket = Socket::OpenDatagrams();
    const Clock::time_point until = Clock::now() + kListen;
    Clock::time_point askAt{};
    std::array<char, 1500> packet;
    while (socket.IsOpen() && !stop && Clock::now() < until)
    {
        if (Clock::now() >= askAt)
        {
            askAt = Clock::now() + kAskEvery;
            socket.SendTo(kGroup, kGroupPort, FindQuestion());
        }
        std::string from;
        const int got = socket.ReadFrom(packet.data(), packet.size(), from);
        if (got <= 0)
        {
            std::this_thread::sleep_for(10ms);
            continue;
        }
        FoundHome home;
        if (ReadFound(std::string_view(packet.data(), static_cast<size_t>(got)), from, home) && homes.size() < 8 &&
            !std::ranges::contains(homes, home.server, &FoundHome::server))
        {
            homes.push_back(std::move(home));
        }
    }
    return homes;
}

}
