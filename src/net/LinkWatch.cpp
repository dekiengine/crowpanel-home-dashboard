#include "net/LinkWatch.h"

#include <algorithm>

namespace Home
{

LinkWatch::Step LinkWatch::Update(float seconds, const Now& now)
{
    if (!now.joined)
    {
        m_Silent = 0.0f;
        m_AskIn = 0.0f;
        return Step::None;
    }
    m_Answers = m_Answers || now.router;
    if (now.home || now.router)
    {
        m_Dead = false;
        m_Silent = 0.0f;
        m_Tries = 0;
    }
    else
    {
        m_Silent += seconds;
    }
    if (now.home)
    {
        m_AskIn = 0.0f;
        return Step::None;
    }
    m_Dead = m_Dead || (m_Answers && m_Silent >= kDeadSeconds);
    // Doubled only until it is past the most
    const float twice = static_cast<float>(1 << std::min(m_Tries, 8));
    const float wait = m_Answers ? std::min(kDeadSeconds * twice, kMostSeconds)
                                 : std::min(kUnknownSeconds * twice, kMostUnknownSeconds);
    if (m_Silent >= wait && !now.busy)
    {
        ++m_Tries;
        m_Silent = 0.0f;
        m_AskIn = 0.0f;
        return Step::Rejoin;
    }
    m_AskIn -= seconds;
    if (m_AskIn <= 0.0f)
    {
        m_AskIn = kAskSeconds;
        return Step::Ask;
    }
    return Step::None;
}

}  // namespace Home
