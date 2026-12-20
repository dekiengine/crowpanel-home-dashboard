#pragma once

// Signing in with a phone: the panel shows a QR code with an address of its
// own, the phone that opens it is sent on to Home Assistant's sign-in page,
// and that one sends it back here with a code, which SignIn trades for the
// panel's key. The name and password never come to the panel.
//
// The address is there only while somebody is to sign in. It is as plain as can
// be, "http://192.168.1.30/", so that it can also be typed: some phones' cameras
// show one without a name as text, not as a link.

#include "ha/HomeSetup.h"
#include "net/Socket.h"

#include <array>
#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

// What a browser asks for: "/path" and what is behind the "?".
struct PageAsked
{
    std::string path{};
    std::string query{};
};
// Out of a request's first line. None when it is no plain GET.
std::optional<PageAsked> ReadAsked(std::string_view request);
// The value of `name` in "a=1&b=2", with its %XX put right; empty when it is
// not there.
std::string QueryValue(std::string_view query, std::string_view name);

class PhoneSignIn
{
public:
    // Waits for a phone to sign in to `server`, as ReadAddress takes it. False
    // when that does not answer, or this device cannot be reached: Why says.
    bool Open(const std::string& server);
    void Close();
    bool IsOpen() const { return m_Listener.IsOpen(); }
    const std::string& Why() const { return m_Why; }

    // For the QR code, and who the panel says it is to Home Assistant
    const std::string& Page() const { return m_Own; }

    // Each turn while it is open, and never waits: the code, once Home
    // Assistant has sent the phone back with one.
    std::optional<std::string> Tend();
    // Nobody came
    bool IsOver() const { return Clock::now() >= m_Until; }

private:
    using Clock = std::chrono::steady_clock;
    struct Peer
    {
        Socket socket{};
        std::string in{};
        Clock::time_point until{};
    };

    std::optional<std::string> Answer(Peer& peer);

    ServerAddress m_Server;
    Socket m_Listener;
    // A browser opens more than one connection, and not all to say something
    std::array<Peer, 3> m_Peers;
    std::string m_Own;
    // Comes back with the code: the phone that was sent on from here
    std::string m_State;
    std::string m_Why;
    Clock::time_point m_Until{};
};

}
