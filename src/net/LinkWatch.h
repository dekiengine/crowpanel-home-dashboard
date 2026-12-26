#pragma once

// Whether anything gets through the Wi-Fi the panel is in. A radio can stay
// joined and pass nothing: it says "connected", and nothing answers. When
// neither the home nor the router does, the network counts as gone, and the
// panel is to join it again. A home that is off is no such thing: the router
// still answers. No Deki in it, so tests/ can check it.

namespace Home
{

class LinkWatch
{
public:
    enum class Step
    {
        None,
        // Ask the router whether it is there
        Ask,
        // Join the network again
        Rejoin,
    };

    // How it is this frame
    struct Now
    {
        // In a network, by what the radio says
        bool joined = false;
        // The home answers: then something gets through
        bool home = false;
        // The router answered since the last frame
        bool router = false;
        // Somebody picks a network, or one is searched for: not now
        bool busy = false;
    };

    static constexpr float kAskSeconds = 3.0f;
    // Without an answer for this long (three asked for), nothing gets through
    static constexpr float kDeadSeconds = 10.0f;
    // Some routers never answer. With one of those all that is known is that
    // the home does not: joining again is tried late, and nothing is said.
    static constexpr float kUnknownSeconds = 120.0f;
    // Each time joining again did not help, the next waits twice as long
    static constexpr float kMostSeconds = 120.0f;
    static constexpr float kMostUnknownSeconds = 1920.0f;

    Step Update(float seconds, const Now& now);

    // Nothing gets through, whatever the radio says. Until something does.
    bool Dead() const { return m_Dead; }

private:
    bool m_Dead = false;
    // This router has answered before
    bool m_Answers = false;
    // Seconds since something got through, or since it joined
    float m_Silent = 0.0f;
    float m_AskIn = 0.0f;
    // Times joined again since something got through
    int m_Tries = 0;
};

}  // namespace Home
