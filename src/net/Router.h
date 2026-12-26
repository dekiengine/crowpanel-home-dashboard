#pragma once

// Asks the router of the network the panel is in whether it is there, with a
// ping. It never waits: what came is picked up a frame or more later. Only on
// the board; a computer looks after its own network.

namespace Home
{

class Router
{
public:
    Router() = default;
    Router(const Router&) = delete;
    Router& operator=(const Router&) = delete;
    ~Router() { Close(); }

    void Ask();
    // Whether it answered since this was last asked
    bool TakeAnswer();
    void Close();

private:
    int m_Socket = -1;
};

}  // namespace Home
