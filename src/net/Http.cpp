#include "net/Http.h"

#include "net/Socket.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <thread>
#include <utility>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

namespace Home
{

namespace
{
constexpr size_t kMaxAnswer = 64 * 1024;
// A server in the house is quick to pick up, if it is there
constexpr int kConnectMs = 4000;

bool SameWord(std::string_view a, std::string_view b)
{
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return low(x) == low(y); });
}

// The value of header `name` in `head`, the lines before the empty one;
// nothing when it has none.
std::optional<std::string_view> HeaderOf(std::string_view head, std::string_view name)
{
    for (size_t line = head.find("\r\n"); line != std::string_view::npos; line = head.find("\r\n", line + 2))
    {
        std::string_view text = head.substr(line + 2);
        text = text.substr(0, text.find("\r\n"));
        const size_t colon = text.find(':');
        if (colon == std::string_view::npos || !SameWord(text.substr(0, colon), name))
        {
            continue;
        }
        text.remove_prefix(colon + 1);
        text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
        return text.substr(0, text.find_last_not_of(' ') + 1);
    }
    return std::nullopt;
}

// Sends `request`, and reads what comes back.
HttpAnswer Exchange(const std::string& host, uint16_t port, bool secure, const std::string& request, size_t most,
                    int timeoutMs, const std::atomic<bool>& stop)
{
    using Clock = std::chrono::steady_clock;
    // A secure one takes longer: the handshake
    Socket socket = Socket::Connect(host, port, std::min(timeoutMs, secure ? 2 * kConnectMs : kConnectMs), secure);
    if (!socket.IsOpen() || !socket.Write(request, timeoutMs))
    {
        return {};
    }
    const auto until = Clock::now() + std::chrono::milliseconds(timeoutMs);
    std::string in;
    std::array<char, 2048> chunk;
    while (!stop && Clock::now() < until && in.size() < most)
    {
        const int got = socket.Read(chunk.data(), chunk.size());
        if (got > 0)
        {
            in.append(chunk.data(), static_cast<size_t>(got));
            // More is mostly there already
            continue;
        }
        if (std::optional<HttpAnswer> answer = ReadAnswer(in, got < 0))
        {
            return *std::move(answer);
        }
        if (got < 0)
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return {};
}

// 1.0: the answer comes in one piece
std::string Head(std::string_view method, const std::string& path, const std::string& host, uint16_t port, bool secure)
{
    std::string head(method);
    return head + " " + path + " HTTP/1.0\r\nHost: " + HostHeader(host, port, secure) + "\r\nConnection: close\r\n";
}
}

std::optional<HttpAnswer> ReadAnswer(std::string_view in, bool closed)
{
    const size_t end = in.find("\r\n\r\n");
    if (end == std::string_view::npos || !in.starts_with("HTTP/1."))
    {
        return std::nullopt;
    }
    const std::string_view head = in.substr(0, end);
    const std::string_view body = in.substr(end + 4);
    HttpAnswer answer;
    if (const size_t space = head.find(' '); space != std::string_view::npos)
    {
        const std::string_view number = head.substr(space + 1, 3);
        std::from_chars(number.data(), number.data() + number.size(), answer.status);
    }
    std::optional<size_t> length;
    for (size_t line = head.find("\r\n"); line != std::string_view::npos; line = head.find("\r\n", line + 2))
    {
        std::string_view text = head.substr(line + 2);
        text = text.substr(0, text.find("\r\n"));
        const size_t colon = text.find(':');
        if (colon == std::string_view::npos || !SameWord(text.substr(0, colon), "content-length"))
        {
            continue;
        }
        text.remove_prefix(colon + 1);
        text.remove_prefix(std::min(text.find_first_not_of(' '), text.size()));
        size_t value = 0;
        if (std::from_chars(text.data(), text.data() + text.size(), value).ec == std::errc())
        {
            length = value;
        }
    }
    if (length ? body.size() < *length : !closed)
    {
        return std::nullopt;
    }
    answer.body = body.substr(0, length.value_or(body.size()));
    return answer;
}

bool HttpStream::Open(const std::string& host, uint16_t port, bool secure, const std::string& path,
                      const std::string& bearer, int timeoutMs, const std::atomic<bool>& stop)
{
    using Clock = std::chrono::steady_clock;
    m_Status = 0;
    m_Type.clear();
    m_Length.reset();
    m_Early.clear();
    m_Socket = Socket::Connect(host, port, std::min(timeoutMs, secure ? 2 * kConnectMs : kConnectMs), secure);
    const std::string request = Head("GET", path, host, port, secure) +
                                (bearer.empty() ? "" : "Authorization: Bearer " + bearer + "\r\n") + "\r\n";
    if (!m_Socket.IsOpen() || !m_Socket.Write(request, timeoutMs))
    {
        m_Socket.Close();
        return false;
    }
    const auto until = Clock::now() + std::chrono::milliseconds(timeoutMs);
    std::string in;
    std::array<char, 2048> chunk;
    while (!stop && Clock::now() < until && in.size() < kMaxAnswer)
    {
        const int got = m_Socket.Read(chunk.data(), chunk.size());
        if (got > 0)
        {
            in.append(chunk.data(), static_cast<size_t>(got));
            const size_t end = in.find("\r\n\r\n");
            if (end == std::string::npos)
            {
                continue;
            }
            if (!in.starts_with("HTTP/1."))
            {
                break;
            }
            const std::string_view head = std::string_view(in).substr(0, end);
            if (const size_t space = head.find(' '); space != std::string_view::npos)
            {
                const std::string_view number = head.substr(space + 1, 3);
                std::from_chars(number.data(), number.data() + number.size(), m_Status);
            }
            m_Type = std::string(HeaderOf(head, "content-type").value_or(""));
            if (const std::optional<std::string_view> said = HeaderOf(head, "content-length"))
            {
                size_t length = 0;
                if (std::from_chars(said->data(), said->data() + said->size(), length).ec == std::errc())
                {
                    m_Length = length;
                }
            }
            m_Early = in.substr(end + 4);
            return m_Status != 0;
        }
        if (got < 0)
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    m_Socket.Close();
    return false;
}

bool HttpStream::Read(std::string& into)
{
    into += std::exchange(m_Early, std::string());
    std::array<char, 4096> chunk;
    // Not more than so much at once, so that it is read while it comes
    for (int i = 0; i < 64; ++i)
    {
        const int got = m_Socket.Read(chunk.data(), chunk.size());
        if (got < 0)
        {
            m_Socket.Close();
            return false;
        }
        if (got == 0)
        {
            break;
        }
        into.append(chunk.data(), static_cast<size_t>(got));
    }
    return true;
}

int HttpFile(const HttpPlace& place, size_t most, std::string& into, const std::atomic<bool>& stop)
{
    using Clock = std::chrono::steady_clock;
    constexpr int kTimeoutMs = 12000;
    // One that does not say how long it is gets this much
    constexpr size_t kUnknown = 4 * 1024 * 1024;
    into.clear();
    HttpStream stream;
    if (!stream.Open(place.host, place.port, place.secure, place.path, place.bearer, kTimeoutMs, stop))
    {
        return 0;
    }
    if (stream.Status() != 200)
    {
        return stream.Status();
    }
    const size_t room = stream.Length().value_or(std::min(kUnknown, most));
    // One read more than that may come before it is looked at
    constexpr size_t kOver = 260 * 1024;
#ifdef ESP_PLATFORM
    const bool fits = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > room + 2 * kOver;
#else
    const bool fits = true;
#endif
    if (room > most || !fits)
    {
        return 413;
    }
    into.reserve(room + kOver);
    auto heard = Clock::now();
    while (!stop && Clock::now() - heard < std::chrono::milliseconds(kTimeoutMs))
    {
        const size_t before = into.size();
        const bool open = stream.Read(into);
        if (stream.Length() ? into.size() >= room : !open)
        {
            into.resize(std::min(into.size(), stream.Length().value_or(into.size())));
            return 200;
        }
        if (!open)
        {
            return 0;
        }
        if (into.size() > room)
        {
            return 413;
        }
        if (into.size() > before)
        {
            heard = Clock::now();
        }
        else
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    return 0;
}

MjpegReader::MjpegReader(std::string_view type)
{
    const size_t at = type.find("boundary=");
    if (!type.starts_with("multipart/") || at == std::string_view::npos)
    {
        m_Broken = true;
        return;
    }
    std::string_view boundary = type.substr(at + 9);
    boundary = boundary.substr(0, boundary.find(';'));
    if (boundary.size() >= 2 && boundary.front() == '"' && boundary.back() == '"')
    {
        boundary = boundary.substr(1, boundary.size() - 2);
    }
    // Some cameras give it with the dashes it has in the body
    while (boundary.starts_with("-"))
    {
        boundary.remove_prefix(1);
    }
    m_Broken = boundary.empty();
    m_Line = "--" + std::string(boundary);
}

std::optional<std::string> MjpegReader::Next()
{
    const size_t start = m_In.find(m_Line);
    if (start == std::string::npos)
    {
        // Keep what may be the start of one
        if (m_In.size() > m_Line.size())
        {
            m_In.erase(0, m_In.size() - m_Line.size());
        }
        return std::nullopt;
    }
    const size_t heads = m_In.find("\r\n", start);
    const size_t body = heads == std::string::npos ? heads : m_In.find("\r\n\r\n", heads);
    if (body == std::string::npos)
    {
        return std::nullopt;
    }
    const std::string_view head = std::string_view(m_In).substr(heads, body - heads);
    size_t length = std::string::npos;
    if (const std::optional<std::string_view> said = HeaderOf(head, "content-length"))
    {
        std::from_chars(said->data(), said->data() + said->size(), length);
    }
    const size_t from = body + 4;
    size_t to = std::string::npos;
    if (length != std::string::npos)
    {
        to = m_In.size() - from >= length ? from + length : std::string::npos;
    }
    else if (const size_t next = m_In.find(m_Line, from); next != std::string::npos)
    {
        // Up to the line break before the next
        to = next >= from + 2 && m_In.compare(next - 2, 2, "\r\n") == 0 ? next - 2 : next;
    }
    if (to == std::string::npos)
    {
        return std::nullopt;
    }
    std::string picture = m_In.substr(from, to - from);
    m_In.erase(0, to);
    return picture;
}

std::optional<std::string> MjpegReader::Newest()
{
    // One picture of a camera is not this large: what comes is not what it seems
    constexpr size_t kMost = 6 * 1024 * 1024;
    std::optional<std::string> newest;
    while (!m_Broken)
    {
        std::optional<std::string> next = Next();
        if (!next)
        {
            break;
        }
        newest = std::move(next);
    }
    if (m_In.size() > kMost)
    {
        m_Broken = true;
    }
    return newest;
}

std::string HostHeader(const std::string& host, uint16_t port, bool secure)
{
    return port == (secure ? 443 : 80) ? host : host + ":" + std::to_string(port);
}

HttpAnswer HttpPost(const std::string& host, uint16_t port, bool secure, const std::string& path, std::string_view type,
                    const std::string& body, int timeoutMs, const std::atomic<bool>& stop)
{
    std::string request = Head("POST", path, host, port, secure) + "Content-Type: ";
    request += type;
    request += "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    return Exchange(host, port, secure, request, kMaxAnswer, timeoutMs, stop);
}

HttpAnswer HttpGet(const std::string& host, uint16_t port, bool secure, const std::string& path,
                   const std::string& bearer, size_t most, int timeoutMs, const std::atomic<bool>& stop)
{
    const std::string request = Head("GET", path, host, port, secure) + "Authorization: Bearer " + bearer + "\r\n\r\n";
    return Exchange(host, port, secure, request, most, timeoutMs, stop);
}

std::string FormValue(std::string_view text)
{
    constexpr std::string_view kHex = "0123456789ABCDEF";
    std::string out;
    for (const char c : text)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
        {
            out += c;
            continue;
        }
        const auto byte = static_cast<uint8_t>(c);
        out += '%';
        out += kHex[byte >> 4];
        out += kHex[byte & 15];
    }
    return out;
}

}
