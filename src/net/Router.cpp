#include "net/Router.h"

#ifdef ESP_PLATFORM
#include <array>
#include <cstdint>
#include <cstring>
#include <esp_netif.h>
#include <fcntl.h>
#include <lwip/inet_chksum.h>
#include <lwip/sockets.h>
#include <unistd.h>
#endif

namespace Home
{

#ifdef ESP_PLATFORM

namespace
{

constexpr uint8_t kEcho = 8;
constexpr uint8_t kEchoReply = 0;
// Which pings are the panel's own
constexpr uint16_t kOurs = 0x4B48;

struct Echo
{
    uint8_t type = kEcho;
    uint8_t code = 0;
    uint16_t checksum = 0;
    uint16_t id = kOurs;
    uint16_t number = 0;
};

// The router's address, 0 without one
uint32_t RouterAddress()
{
    esp_netif_t* station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info{};
    return station && esp_netif_get_ip_info(station, &info) == ESP_OK ? info.gw.addr : 0;
}

}  // namespace

void Router::Ask()
{
    const uint32_t router = RouterAddress();
    if (router == 0)
    {
        return;
    }
    if (m_Socket < 0)
    {
        m_Socket = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
        if (m_Socket < 0)
        {
            return;
        }
        fcntl(m_Socket, F_SETFL, O_NONBLOCK);
    }
    Echo echo;
    echo.checksum = inet_chksum(&echo, sizeof(echo));
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = router;
    // One that could not be sent is one that gets no answer
    sendto(m_Socket, &echo, sizeof(echo), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
}

bool Router::TakeAnswer()
{
    if (m_Socket < 0)
    {
        return false;
    }
    bool answered = false;
    // Everyone's pings come in here, each with its address header in front
    std::array<uint8_t, 96> packet;
    sockaddr_in from{};
    socklen_t length = sizeof(from);
    for (ssize_t got; (got = recvfrom(m_Socket, packet.data(), packet.size(), MSG_DONTWAIT,
                                      reinterpret_cast<sockaddr*>(&from), &length)) > 0;
         length = sizeof(from))
    {
        const size_t header = (packet[0] & 0x0F) * 4u;
        Echo echo;
        if (static_cast<size_t>(got) < header + sizeof(echo))
        {
            continue;
        }
        std::memcpy(&echo, packet.data() + header, sizeof(echo));
        answered = answered || (echo.type == kEchoReply && echo.id == kOurs && from.sin_addr.s_addr == RouterAddress());
    }
    return answered;
}

void Router::Close()
{
    if (m_Socket >= 0)
    {
        close(m_Socket);
        m_Socket = -1;
    }
}

#else

void Router::Ask()
{
}

bool Router::TakeAnswer()
{
    return false;
}

void Router::Close()
{
}

#endif

}  // namespace Home
