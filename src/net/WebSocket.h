#pragma once

// The WebSocket protocol over a Socket, as a client (RFC 6455): the opening
// request, text messages both ways, pings answered. Home Assistant sends its
// changes over one.

#include "net/Socket.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

// Cuts the bytes that come into messages. On its own, so it can be tested.
class FrameReader
{
public:
    enum class Kind
    {
        Text,
        Ping,
        Close,
    };
    struct Message
    {
        Kind kind = Kind::Text;
        std::string data;
    };

    void Add(std::string_view bytes) { m_In.append(bytes); }
    // The next whole message; nothing while there is none.
    std::optional<Message> Next();
    // The bytes make no sense, or a message is too large to hold.
    bool Broken() const { return m_Broken; }

private:
    // What has come, from m_At on still to be read
    std::string m_In;
    size_t m_At = 0;
    // A message in several frames, so far
    std::string m_Parts;
    bool m_Broken = false;
};

// One frame from a client: `opcode` 1 text, 8 close, 9 ping, 10 pong.
std::string EncodeFrame(uint8_t opcode, std::string_view data, uint32_t mask);

class WebSocket
{
public:
    // Connects and asks for a WebSocket at `path`, waiting at most
    // `timeoutMs` for each step. False when it could not be had. `secure`:
    // over TLS (wss).
    bool Open(const std::string& host, uint16_t port, const std::string& path, int timeoutMs, bool secure = false);
    void Close();
    bool IsOpen() const { return m_Socket.IsOpen(); }

    // Closes the connection when it cannot be sent.
    bool Send(std::string_view text);
    void Ping();
    // The next message that has come, without waiting. Closes the connection
    // when the other end did.
    std::optional<std::string> Receive();
    // Whether anything came, a pong too, since this was last asked.
    bool TakeHeard();

private:
    bool SendFrame(uint8_t opcode, std::string_view data);

    Socket m_Socket;
    FrameReader m_Frames;
    uint32_t m_Mask = 0x9E3779B9u;
    bool m_Heard = false;
};

}
