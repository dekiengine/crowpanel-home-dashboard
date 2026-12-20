#pragma once

// A TCP connection that never waits unless told to: what the panel's link to
// Home Assistant is made of. The same on the board (lwIP) and on a computer.
// It can be secure (TLS, for https): on the board with ESP-IDF's, on Windows
// with Windows' own (Tls.cpp).

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace Home
{

class Socket
{
public:
    Socket() = default;
    ~Socket();
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    // Connects, waiting at most `timeoutMs` once the name is looked up. Not
    // open when that failed. `secure`: with TLS, the server's certificate
    // checked against the authorities the board or the computer trusts.
    static Socket Connect(const std::string& host, uint16_t port, int timeoutMs, bool secure = false);
    // Whether this build can make secure connections.
    static bool CanSecure();
    // Takes connections on `port`; `localOnly`: from this computer alone.
    static Socket Listen(uint16_t port, bool localOnly);
    // Sends and takes single packets (UDP), to nobody in particular.
    static Socket OpenDatagrams();

    bool IsOpen() const { return m_Handle != kNone; }
    bool IsSecure() const { return m_Tls != nullptr; }
    void Close();

    // This device's address as the other end of a connection sees it, such as
    // "192.168.1.30". Empty when it is not open.
    std::string OwnAddress() const;

    // The next connection waiting; not open when there is none.
    Socket Accept();

    // Reads what has come: how many bytes, 0 when nothing has, -1 when the
    // other end closed or the connection broke.
    int Read(char* data, size_t size);
    // Sends all of `data`, waiting at most `timeoutMs` while the connection
    // is full. False when it could not.
    bool Write(std::string_view data, int timeoutMs);

    // A packet to `address`, such as "224.0.0.251".
    bool SendTo(const std::string& address, uint16_t port, std::string_view data);
    // The next packet that has come and the address it is `from`: its size, or 0
    // for none.
    int ReadFrom(char* data, size_t size, std::string& from);

private:
    static constexpr intptr_t kNone = -1;
    // What the secure connection keeps, and what ends it (Tls.cpp)
    struct Tls;
    struct TlsFree
    {
        void operator()(Tls* tls) const;
    };

    explicit Socket(intptr_t handle) : m_Handle(handle) {}

    // The connection itself, under the TLS
    int RawRead(char* data, size_t size);
    bool RawWrite(std::string_view data, int timeoutMs);
    bool WaitReadable(int timeoutMs) const;
    bool WaitWritable(int timeoutMs) const;

    static Socket ConnectSecure(const std::string& host, uint16_t port, int timeoutMs);
    int TlsRead(char* data, size_t size);
    bool TlsWrite(std::string_view data, int timeoutMs);
    // Ends the TLS; the connection under it too, where TLS has it
    void EndTls();

    intptr_t m_Handle = kNone;
    std::unique_ptr<Tls, TlsFree> m_Tls;
};

}
