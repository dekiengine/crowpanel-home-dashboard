#include "net/WebSocket.h"

#include "net/Http.h"

#include <array>
#include <chrono>
#include <thread>
#include <utility>

namespace Home
{

namespace
{
// The largest message taken. A big home's list of devices is about 200 KB.
constexpr size_t kMaxMessage = 2 * 1024 * 1024;
constexpr int kSendTimeoutMs = 3000;

// Whether `text` holds `word`, which is in lower case, however it is written.
bool Holds(std::string_view text, std::string_view word)
{
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    for (size_t i = 0; i + word.size() <= text.size(); ++i)
    {
        size_t k = 0;
        while (k < word.size() && lower(text[i + k]) == word[k])
        {
            ++k;
        }
        if (k == word.size())
        {
            return true;
        }
    }
    return false;
}
}

std::optional<FrameReader::Message> FrameReader::Next()
{
    while (!m_Broken)
    {
        const std::string_view in = std::string_view(m_In).substr(m_At);
        if (in.size() < 2)
        {
            break;
        }
        const auto byte = [&in](size_t i) { return static_cast<uint8_t>(in[i]); };
        const bool last = (byte(0) & 0x80) != 0;
        const uint8_t opcode = byte(0) & 0x0F;
        const bool masked = (byte(1) & 0x80) != 0;
        uint64_t size = byte(1) & 0x7F;
        size_t head = 2;
        const size_t extra = size == 126 ? 2 : size == 127 ? 8 : 0;
        if (in.size() < head + extra)
        {
            break;
        }
        if (extra > 0)
        {
            size = 0;
            for (size_t i = 0; i < extra; ++i)
            {
                size = (size << 8) | byte(head + i);
            }
            head += extra;
        }
        // A server never masks what it sends
        if (masked || size > kMaxMessage || m_Parts.size() + size > kMaxMessage)
        {
            m_Broken = true;
            break;
        }
        if (in.size() < head + size)
        {
            break;
        }
        const std::string_view data = in.substr(head, static_cast<size_t>(size));
        std::optional<Message> out;
        if (opcode == 8 || opcode == 9)
        {
            out = Message{ .kind = opcode == 8 ? Kind::Close : Kind::Ping, .data = std::string(data) };
        }
        else if (opcode <= 2)
        {
            m_Parts.append(data);
            if (last)
            {
                out = Message{ .kind = Kind::Text, .data = std::exchange(m_Parts, {}) };
            }
        }
        m_At += head + static_cast<size_t>(size);
        if (out)
        {
            return out;
        }
    }
    // Nothing whole is left: what was read goes, so the buffer does not grow.
    if (m_At > 0)
    {
        m_In.erase(0, m_At);
        m_At = 0;
    }
    return std::nullopt;
}

std::string EncodeFrame(uint8_t opcode, std::string_view data, uint32_t mask)
{
    std::string out;
    out.reserve(data.size() + 14);
    out += static_cast<char>(0x80 | opcode);
    // 0x80: a client always masks what it sends
    if (data.size() < 126)
    {
        out += static_cast<char>(0x80 | data.size());
    }
    else
    {
        const bool small = data.size() < 65536;
        out += static_cast<char>(0x80 | (small ? 126 : 127));
        for (int shift = small ? 8 : 56; shift >= 0; shift -= 8)
        {
            out += static_cast<char>((static_cast<uint64_t>(data.size()) >> shift) & 255);
        }
    }
    std::array<char, 4> key{};
    for (size_t i = 0; i < key.size(); ++i)
    {
        key[i] = static_cast<char>((mask >> (24 - 8 * i)) & 255);
    }
    out.append(key.data(), key.size());
    for (size_t i = 0; i < data.size(); ++i)
    {
        out += static_cast<char>(data[i] ^ key[i % 4]);
    }
    return out;
}

bool WebSocket::Open(const std::string& host, uint16_t port, const std::string& path, int timeoutMs, bool secure)
{
    Close();
    m_Socket = Socket::Connect(host, port, secure ? 2 * timeoutMs : timeoutMs, secure);
    // The key guards against caches that answer with an old page. The same
    // one each time will do: no cache sits inside a home network.
    const std::string request = "GET " + path + " HTTP/1.1\r\nHost: " + HostHeader(host, port, secure) +
                                "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                "Sec-WebSocket-Key: ZGVraS1ob21lLXBhbmVsIQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (!m_Socket.IsOpen() || !m_Socket.Write(request, timeoutMs))
    {
        Close();
        return false;
    }
    std::string answer;
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::array<char, 512> chunk;
    while (std::chrono::steady_clock::now() < until && answer.size() < 8192)
    {
        const int got = m_Socket.Read(chunk.data(), chunk.size());
        if (got < 0)
        {
            break;
        }
        if (got == 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        answer.append(chunk.data(), static_cast<size_t>(got));
        const size_t end = answer.find("\r\n\r\n");
        if (end == std::string::npos)
        {
            continue;
        }
        const std::string_view head = std::string_view(answer).substr(0, end);
        if (!head.starts_with("HTTP/1.1 101") || !Holds(head, "upgrade: websocket"))
        {
            break;
        }
        m_Frames.Add(std::string_view(answer).substr(end + 4));
        return true;
    }
    Close();
    return false;
}

void WebSocket::Close()
{
    m_Socket.Close();
    m_Frames = {};
    m_Heard = false;
}

bool WebSocket::SendFrame(uint8_t opcode, std::string_view data)
{
    m_Mask = m_Mask * 1664525u + 1013904223u;
    if (!m_Socket.Write(EncodeFrame(opcode, data, m_Mask), kSendTimeoutMs))
    {
        Close();
        return false;
    }
    return true;
}

bool WebSocket::Send(std::string_view text)
{
    return SendFrame(1, text);
}

void WebSocket::Ping()
{
    SendFrame(9, "");
}

std::optional<std::string> WebSocket::Receive()
{
    std::array<char, 2048> chunk;
    while (IsOpen())
    {
        while (std::optional<FrameReader::Message> message = m_Frames.Next())
        {
            if (message->kind == FrameReader::Kind::Text)
            {
                return std::move(message->data);
            }
            if (message->kind == FrameReader::Kind::Close)
            {
                Close();
                return std::nullopt;
            }
            if (!SendFrame(10, message->data))
            {
                return std::nullopt;
            }
        }
        const int got = m_Frames.Broken() ? -1 : m_Socket.Read(chunk.data(), chunk.size());
        if (got < 0)
        {
            Close();
        }
        if (got <= 0)
        {
            return std::nullopt;
        }
        m_Heard = true;
        m_Frames.Add(std::string_view(chunk.data(), static_cast<size_t>(got)));
    }
    return std::nullopt;
}

bool WebSocket::TakeHeard()
{
    return std::exchange(m_Heard, false);
}

}
