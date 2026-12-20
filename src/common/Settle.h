#pragma once

// A page's cards settling into place when the page is shown: each waits out
// of sight for its turn, comes in a few pixels off its place and eases onto
// it. The turns follow one another closely, so the page fills as a wave.
// Short enough that a tap is not kept waiting.

#include "common/Style.h"

#include <algorithm>
#include <cmath>

namespace Home
{

class Settle
{
public:
    // Pixels off its place for a card whose turn has not come: out of sight
    static constexpr int kAway = 4000;
    // The turns there are; later cards come with the last
    static constexpr int kTurns = 10;

    // `turn`: seconds between one card's turn and the next. `take`: seconds a
    // card takes onto its place. Cards that cost much to draw get more of
    // the first and less of the second: fewer of them move in a frame.
    constexpr Settle(float turn, float take)
        : m_Turn(turn),
          m_Take(take),
          m_End(turn * static_cast<float>(kTurns - 1) + take),
          m_At(m_End)
    {
    }

    // `from`: 1 for cards that rise from below, -1 for cards that come down.
    void Start(int from)
    {
        m_From = from < 0 ? -1 : 1;
        m_At = 0.0f;
    }

    void Update(float seconds)
    {
        if (Running())
        {
            m_At += seconds;
        }
    }

    bool Running() const { return m_At < m_End; }

    // How many pixels under its place (over it, when negative) the card of
    // that turn is now.
    int LiftOf(int turn) const
    {
        if (!Running())
        {
            return 0;
        }
        const float since = m_At - static_cast<float>(std::clamp(turn, 0, kTurns - 1)) * m_Turn;
        if (since < 0.0f)
        {
            return kAway;
        }
        const float left = 1.0f - EaseOut(std::min(1.0f, since / m_Take));
        return m_From * static_cast<int>(std::lround(kRise * left));
    }

private:
    // How far off its place a card comes in, in pixels
    static constexpr float kRise = 10.0f;

    float m_Turn;
    float m_Take;
    float m_End;
    float m_At;
    int m_From = 1;
};

}
