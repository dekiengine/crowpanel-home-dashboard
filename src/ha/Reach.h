#pragma once

// How the panel shows that the home cannot be reached. A short gap shows
// nothing; after that the panel rests: what it shows is how the home was, and
// a quiet line says so. No Deki in it, so tests/ can check it.

#include "ha/HomeLink.h"

#include <optional>
#include <string>

namespace Home
{

class Reach
{
public:
    // Longer than most gaps; until then all stays as it is
    static constexpr float kGapSeconds = 6.0f;
    // From then on it says how old what it shows is
    static constexpr float kAgeSeconds = 60.0f;
    // A touch that could do nothing is answered this long
    static constexpr float kToldSeconds = 3.0f;

    // Each frame. `network`: the panel is in its Wi-Fi. `time`: what the clock
    // says now, "18:42", or empty.
    void Update(float seconds, LinkState link, bool network, const std::string& time);

    // The home answers now: what is asked of it gets there.
    bool Here() const { return m_Here; }
    // The panel shows how the home was.
    bool Rests() const { return m_Rests; }
    // Somebody touched what cannot be done now.
    void Tell() { m_Told = kToldSeconds; }
    bool Telling() const { return m_Told > 0.0f; }

    // The line about it; empty when there is nothing to say.
    std::string Says() const;

private:
    bool m_Here = false;
    bool m_Rests = false;
    bool m_Network = false;
    // It answered since the panel started
    bool m_Was = false;
    // Seconds since it last did
    float m_Gone = 0.0f;
    float m_Told = 0.0f;
    // The clock's when it last did
    std::string m_Last;
};

}
