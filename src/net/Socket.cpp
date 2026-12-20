#include "net/Socket.h"

#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace Home
{

namespace
{

#ifdef _WIN32

// Windows' sockets, looked up when first used: a Deki project's own code is
// not linked with ws2_32.
struct WinSock
{
    decltype(&::socket) socket = nullptr;
    decltype(&::closesocket) closesocket = nullptr;
    decltype(&::connect) connect = nullptr;
    decltype(&::bind) bind = nullptr;
    decltype(&::listen) listen = nullptr;
    decltype(&::accept) accept = nullptr;
    decltype(&::recv) recv = nullptr;
    decltype(&::send) send = nullptr;
    decltype(&::select) select = nullptr;
    decltype(&::ioctlsocket) ioctlsocket = nullptr;
    decltype(&::setsockopt) setsockopt = nullptr;
    decltype(&::getsockopt) getsockopt = nullptr;
    decltype(&::getsockname) getsockname = nullptr;
    decltype(&::sendto) sendto = nullptr;
    decltype(&::recvfrom) recvfrom = nullptr;
    decltype(&::getaddrinfo) getaddrinfo = nullptr;
    decltype(&::freeaddrinfo) freeaddrinfo = nullptr;
    decltype(&::WSAGetLastError) WSAGetLastError = nullptr;
    decltype(&::__WSAFDIsSet) isSet = nullptr;
    bool ready = false;

    template <typename Fn>
    static void Look(HMODULE library, Fn& fn, const char* name)
    {
        fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(library, name)));
    }

    WinSock()
    {
        HMODULE library = LoadLibraryW(L"ws2_32.dll");
        if (!library)
        {
            return;
        }
        decltype(&::WSAStartup) startup = nullptr;
        Look(library, startup, "WSAStartup");
        Look(library, socket, "socket");
        Look(library, closesocket, "closesocket");
        Look(library, connect, "connect");
        Look(library, bind, "bind");
        Look(library, listen, "listen");
        Look(library, accept, "accept");
        Look(library, recv, "recv");
        Look(library, send, "send");
        Look(library, select, "select");
        Look(library, ioctlsocket, "ioctlsocket");
        Look(library, setsockopt, "setsockopt");
        Look(library, getsockopt, "getsockopt");
        Look(library, getsockname, "getsockname");
        Look(library, sendto, "sendto");
        Look(library, recvfrom, "recvfrom");
        Look(library, getaddrinfo, "getaddrinfo");
        Look(library, freeaddrinfo, "freeaddrinfo");
        Look(library, WSAGetLastError, "WSAGetLastError");
        Look(library, isSet, "__WSAFDIsSet");
        WSADATA data;
        ready = startup && startup(MAKEWORD(2, 2), &data) == 0;
    }
};

const WinSock& Net()
{
    static const WinSock s_Net;
    return s_Net;
}

using Handle = SOCKET;
const Handle kBad = INVALID_SOCKET;

bool Ready()
{
    return Net().ready;
}
void Shut(Handle s)
{
    Net().closesocket(s);
}
bool Waiting()
{
    const int error = Net().WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
}
bool NoWaiting(Handle s)
{
    u_long on = 1;
    return Net().ioctlsocket(s, FIONBIO, &on) == 0;
}
bool IsSet(Handle s, fd_set& set)
{
    return Net().isSet(s, &set) != 0;
}
constexpr int kSendFlags = 0;
// Byte order, which Windows keeps in ws2_32 too
uint32_t Swap32(uint32_t v)
{
    return __builtin_bswap32(v);
}
uint16_t Swap16(uint16_t v)
{
    return __builtin_bswap16(v);
}
#define NET Net().

#else

using Handle = int;
const Handle kBad = -1;

bool Ready()
{
    return true;
}
void Shut(Handle s)
{
    ::close(s);
}
bool Waiting()
{
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR;
}
bool NoWaiting(Handle s)
{
    return ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL, 0) | O_NONBLOCK) == 0;
}
bool IsSet(Handle s, fd_set& set)
{
    return FD_ISSET(s, &set);
}
#ifdef MSG_NOSIGNAL
// A closed connection is an error, not a signal
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif
uint32_t Swap32(uint32_t v)
{
    return htonl(v);
}
uint16_t Swap16(uint16_t v)
{
    return htons(v);
}
#define NET ::

#endif

// Waits until `s` can be written to, at most `timeoutMs`.
bool WaitWritable(Handle s, int timeoutMs)
{
    fd_set out;
    FD_ZERO(&out);
    FD_SET(s, &out);
    // Windows reports a refused connection here, not as writable
    fd_set failed = out;
    timeval wait{};
    wait.tv_sec = timeoutMs / 1000;
    wait.tv_usec = (timeoutMs % 1000) * 1000;
    return NET select(static_cast<int>(s) + 1, nullptr, &out, &failed, &wait) > 0 && IsSet(s, out);
}

void SendAtOnce(Handle s)
{
    const int on = 1;
    NET setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof(on));
}

}

Socket::~Socket()
{
    Close();
}

Socket::Socket(Socket&& other) noexcept
    : m_Handle(std::exchange(other.m_Handle, kNone)),
      m_Tls(std::move(other.m_Tls))
{
}

Socket& Socket::operator=(Socket&& other) noexcept
{
    if (this != &other)
    {
        Close();
        m_Handle = std::exchange(other.m_Handle, kNone);
        m_Tls = std::move(other.m_Tls);
    }
    return *this;
}

void Socket::Close()
{
    if (m_Tls)
    {
        EndTls();
    }
    if (m_Handle != kNone)
    {
        Shut(static_cast<Handle>(m_Handle));
        m_Handle = kNone;
    }
}

Socket Socket::Connect(const std::string& host, uint16_t port, int timeoutMs, bool secure)
{
    if (secure)
    {
        return ConnectSecure(host, port, timeoutMs);
    }
    if (!Ready())
    {
        return {};
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (NET getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found)
    {
        return {};
    }
    const Handle s = NET socket(found->ai_family, found->ai_socktype, found->ai_protocol);
    bool ok = s != kBad && NoWaiting(s);
    if (ok && NET connect(s, found->ai_addr, static_cast<socklen_t>(found->ai_addrlen)) != 0)
    {
        ok = Waiting() && Home::WaitWritable(s, timeoutMs);
        int error = 0;
        socklen_t size = sizeof(error);
        ok = ok && NET getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) == 0 && error == 0;
    }
    NET freeaddrinfo(found);
    if (!ok)
    {
        if (s != kBad)
        {
            Shut(s);
        }
        return {};
    }
    SendAtOnce(s);
    return Socket(static_cast<intptr_t>(s));
}

Socket Socket::Listen(uint16_t port, bool localOnly)
{
    if (!Ready())
    {
        return {};
    }
    const Handle s = NET socket(AF_INET, SOCK_STREAM, 0);
    if (s == kBad)
    {
        return {};
    }
#ifndef _WIN32
    // Taken again at once after a restart
    const int on = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#endif
    sockaddr_in at{};
    at.sin_family = AF_INET;
    // 127.0.0.1, or any of this device's addresses
    at.sin_addr.s_addr = localOnly ? Swap32(0x7F000001u) : 0;
    at.sin_port = Swap16(port);
    if (!NoWaiting(s) || NET bind(s, reinterpret_cast<const sockaddr*>(&at), sizeof(at)) != 0 || NET listen(s, 2) != 0)
    {
        Shut(s);
        return {};
    }
    return Socket(static_cast<intptr_t>(s));
}

Socket Socket::OpenDatagrams()
{
    if (!Ready())
    {
        return {};
    }
    const Handle s = NET socket(AF_INET, SOCK_DGRAM, 0);
    if (s == kBad)
    {
        return {};
    }
    if (!NoWaiting(s))
    {
        Shut(s);
        return {};
    }
    return Socket(static_cast<intptr_t>(s));
}

bool Socket::SendTo(const std::string& address, uint16_t port, std::string_view data)
{
    uint32_t ip = 0;
    int parts = 0;
    for (size_t at = 0; at < address.size() && parts < 4; ++parts)
    {
        uint32_t part = 0;
        for (; at < address.size() && address[at] >= '0' && address[at] <= '9'; ++at)
        {
            part = part * 10 + static_cast<uint32_t>(address[at] - '0');
        }
        ip = ip << 8 | (part & 255);
        ++at;
    }
    if (!IsOpen() || parts != 4)
    {
        return false;
    }
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = Swap32(ip);
    to.sin_port = Swap16(port);
    return NET sendto(static_cast<Handle>(m_Handle), data.data(), static_cast<int>(data.size()), 0,
                      reinterpret_cast<const sockaddr*>(&to), sizeof(to)) == static_cast<int>(data.size());
}

int Socket::ReadFrom(char* data, size_t size, std::string& from)
{
    if (!IsOpen())
    {
        return 0;
    }
    sockaddr_in who{};
    socklen_t length = sizeof(who);
    const int got = static_cast<int>(NET recvfrom(static_cast<Handle>(m_Handle), data, static_cast<int>(size), 0,
                                                  reinterpret_cast<sockaddr*>(&who), &length));
    if (got <= 0)
    {
        return 0;
    }
    const uint32_t ip = Swap32(who.sin_addr.s_addr);
    from = std::to_string(ip >> 24) + '.' + std::to_string((ip >> 16) & 255) + '.' + std::to_string((ip >> 8) & 255) +
           '.' + std::to_string(ip & 255);
    return got;
}

std::string Socket::OwnAddress() const
{
    sockaddr_in at{};
    socklen_t size = sizeof(at);
    if (!IsOpen() || NET getsockname(static_cast<Handle>(m_Handle), reinterpret_cast<sockaddr*>(&at), &size) != 0)
    {
        return {};
    }
    const uint32_t ip = Swap32(at.sin_addr.s_addr);
    return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 8 & 255) + "." +
           std::to_string(ip & 255);
}

Socket Socket::Accept()
{
    if (!IsOpen())
    {
        return {};
    }
    const Handle s = NET accept(static_cast<Handle>(m_Handle), nullptr, nullptr);
    if (s == kBad)
    {
        return {};
    }
    if (!NoWaiting(s))
    {
        Shut(s);
        return {};
    }
    SendAtOnce(s);
    return Socket(static_cast<intptr_t>(s));
}

int Socket::Read(char* data, size_t size)
{
    return m_Tls ? TlsRead(data, size) : RawRead(data, size);
}

bool Socket::Write(std::string_view data, int timeoutMs)
{
    return m_Tls ? TlsWrite(data, timeoutMs) : RawWrite(data, timeoutMs);
}

bool Socket::WaitWritable(int timeoutMs) const
{
    return IsOpen() && Home::WaitWritable(static_cast<Handle>(m_Handle), timeoutMs);
}

bool Socket::WaitReadable(int timeoutMs) const
{
    if (!IsOpen())
    {
        return false;
    }
    const Handle s = static_cast<Handle>(m_Handle);
    fd_set in;
    FD_ZERO(&in);
    FD_SET(s, &in);
    timeval wait{};
    wait.tv_sec = timeoutMs / 1000;
    wait.tv_usec = (timeoutMs % 1000) * 1000;
    return NET select(static_cast<int>(s) + 1, &in, nullptr, nullptr, &wait) > 0 && IsSet(s, in);
}

int Socket::RawRead(char* data, size_t size)
{
    if (!IsOpen())
    {
        return -1;
    }
    const int got = static_cast<int>(NET recv(static_cast<Handle>(m_Handle), data, static_cast<int>(size), 0));
    if (got > 0)
    {
        return got;
    }
    return got < 0 && Waiting() ? 0 : -1;
}

bool Socket::RawWrite(std::string_view data, int timeoutMs)
{
    while (IsOpen() && !data.empty())
    {
        const int sent = static_cast<int>(
            NET send(static_cast<Handle>(m_Handle), data.data(), static_cast<int>(data.size()), kSendFlags));
        if (sent > 0)
        {
            data.remove_prefix(static_cast<size_t>(sent));
        }
        else if (sent == 0 || !Waiting() || !Home::WaitWritable(static_cast<Handle>(m_Handle), timeoutMs))
        {
            return false;
        }
    }
    return IsOpen();
}

}
