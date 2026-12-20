#include "ha/PhoneSignIn.h"

#include "net/Http.h"

#include <algorithm>
#include <cstdint>
#include <utility>

#ifdef ESP_PLATFORM
#include "esp_random.h"
#else
#include <random>
#endif

namespace Home
{

namespace
{
using namespace std::chrono_literals;

// A browser's own port, which an address need not name. The others are for a
// computer, where something may have it.
constexpr uint16_t kPlainPort = 80;
constexpr std::array<uint16_t, 4> kPorts{ kPlainPort, 8125, 8126, 8127 };
constexpr int kConnectMs = 4000;
constexpr int kWriteMs = 1000;
constexpr auto kOpenFor = 10min;
constexpr auto kPeerFor = 8s;
constexpr size_t kMostAsked = 8 * 1024;
constexpr std::string_view kBack = "back";

std::string RandomLetters(size_t count)
{
    // None that look alike
    constexpr std::string_view kLetters = "abcdefghijkmnpqrstuvwxyz23456789";
    static_assert(kLetters.size() == 32);
    std::string out;
#ifndef ESP_PLATFORM
    std::random_device device;
#endif
    while (out.size() < count)
    {
#ifdef ESP_PLATFORM
        const uint32_t random = esp_random();
#else
        const uint32_t random = device();
#endif
        out += kLetters[random % kLetters.size()];
    }
    return out;
}

// A page for the phone: a line, and what to do.
std::string PageWith(std::string_view status, std::string_view title, std::string_view text)
{
    std::string body =
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Home panel</title>"
        "<style>body{margin:0;min-height:100vh;display:flex;flex-direction:column;align-items:center;"
        "justify-content:center;background:#0c1018;color:#f2f5fa;font-family:system-ui,sans-serif;"
        "text-align:center}h1{font-size:1.6em;margin:0 1em .4em}p{color:#9aa4b5;margin:0 2em}</style>"
        "</head><body><h1>";
    body += title;
    body += "</h1><p>";
    body += text;
    body += "</p></body></html>";
    std::string out = "HTTP/1.1 ";
    out += status;
    out += "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer"
           "\r\nConnection: close\r\nContent-Length: ";
    out += std::to_string(body.size());
    out += "\r\n\r\n";
    out += body;
    return out;
}

int HexOf(char c)
{
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}
}

std::optional<PageAsked> ReadAsked(std::string_view request)
{
    const std::string_view line = request.substr(0, request.find("\r\n"));
    if (!line.starts_with("GET /"))
    {
        return std::nullopt;
    }
    std::string_view target = line.substr(4);
    target = target.substr(0, target.find(' '));
    const size_t mark = target.find('?');
    return PageAsked{ .path = std::string(target.substr(0, mark)),
                      .query = std::string(mark == target.npos ? std::string_view() : target.substr(mark + 1)) };
}

std::string QueryValue(std::string_view query, std::string_view name)
{
    while (!query.empty())
    {
        const std::string_view pair = query.substr(0, query.find('&'));
        query.remove_prefix(std::min(query.size(), pair.size() + 1));
        if (!pair.starts_with(name) || pair.size() <= name.size() || pair[name.size()] != '=')
        {
            continue;
        }
        const std::string_view value = pair.substr(name.size() + 1);
        std::string out;
        for (size_t i = 0; i < value.size(); ++i)
        {
            if (value[i] == '%' && i + 2 < value.size() && HexOf(value[i + 1]) >= 0 && HexOf(value[i + 2]) >= 0)
            {
                out += static_cast<char>(HexOf(value[i + 1]) << 4 | HexOf(value[i + 2]));
                i += 2;
                continue;
            }
            out += value[i] == '+' ? ' ' : value[i];
        }
        return out;
    }
    return {};
}

bool PhoneSignIn::Open(const std::string& server)
{
    Close();
    m_Why.clear();
    const std::optional<ServerAddress> address = ReadAddress(server, m_Why);
    if (!address)
    {
        return false;
    }
    m_Server = *address;
    // Where this device is, as Home Assistant's network sees it
    const std::string own = Socket::Connect(m_Server.host, m_Server.port, kConnectMs).OwnAddress();
    if (own.empty())
    {
        m_Why = NoAnswer(m_Server);
        return false;
    }
    for (const uint16_t port : kPorts)
    {
        m_Listener = Socket::Listen(port, false);
        if (m_Listener.IsOpen())
        {
            m_Own = "http://" + own + (port == kPlainPort ? "" : ":" + std::to_string(port)) + "/";
            break;
        }
    }
    if (!m_Listener.IsOpen())
    {
        m_Why = "A phone cannot reach the panel just now. Try again.";
        return false;
    }
    m_State = RandomLetters(24);
    m_Until = Clock::now() + kOpenFor;
    return true;
}

void PhoneSignIn::Close()
{
    for (Peer& peer : m_Peers)
    {
        peer = {};
    }
    m_Listener.Close();
    m_State.clear();
}

std::optional<std::string> PhoneSignIn::Tend()
{
    std::optional<std::string> code;
    for (Peer& peer : m_Peers)
    {
        if (!peer.socket.IsOpen())
        {
            peer = { .socket = m_Listener.Accept(), .until = Clock::now() + kPeerFor };
        }
        if (!peer.socket.IsOpen())
        {
            continue;
        }
        std::array<char, 1024> chunk;
        int got = 0;
        while (peer.in.size() < kMostAsked && (got = peer.socket.Read(chunk.data(), chunk.size())) > 0)
        {
            peer.in.append(chunk.data(), static_cast<size_t>(got));
        }
        const bool whole = peer.in.find("\r\n\r\n") != std::string::npos;
        if (whole && !code)
        {
            code = Answer(peer);
        }
        if (whole || got < 0 || peer.in.size() >= kMostAsked || Clock::now() >= peer.until)
        {
            peer = {};
        }
    }
    return code;
}

std::optional<std::string> PhoneSignIn::Answer(Peer& peer)
{
    const std::optional<PageAsked> asked = ReadAsked(peer.in);
    if (asked && asked->path == "/")
    {
        const std::string to = m_Server.Url() + "/auth/authorize?response_type=code&client_id=" + FormValue(m_Own) +
                               "&redirect_uri=" + FormValue(m_Own + std::string(kBack)) + "&state=" + m_State;
        peer.socket.Write("HTTP/1.1 302 Found\r\nLocation: " + to +
                              "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close"
                              "\r\nContent-Length: 0\r\n\r\n",
                          kWriteMs);
        return std::nullopt;
    }
    if (asked && asked->path == "/" + std::string(kBack))
    {
        std::string code = QueryValue(asked->query, "code");
        if (!code.empty() && QueryValue(asked->query, "state") == m_State)
        {
            peer.socket.Write(PageWith("200 OK", "That was it", "Look at your panel. You can close this page."),
                              kWriteMs);
            return code;
        }
        peer.socket.Write(PageWith("400 Bad Request", "That did not work", "Scan the code on your panel again."),
                          kWriteMs);
        return std::nullopt;
    }
    peer.socket.Write(PageWith("404 Not Found", "Nothing here", "Scan the code on your panel."), kWriteMs);
    return std::nullopt;
}

}
