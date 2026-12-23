#include "ha/Reach.h"

#include <algorithm>
#include <format>

namespace Home
{

void Reach::Update(float seconds, LinkState link, bool network, const std::string& time)
{
    m_Told = std::max(0.0f, m_Told - seconds);
    m_Network = network;
    m_Here = link == LinkState::Online;
    if (m_Here)
    {
        m_Was = true;
        m_Rests = false;
        m_Gone = 0.0f;
        m_Told = 0.0f;
        m_Last = time;
        return;
    }
    // One that wants a new sign-in has its own line (LiveHome::ShowNotice)
    m_Gone = std::min(m_Gone + seconds, kAgeSeconds);
    // Before the first answer there is nothing to keep showing
    m_Rests = !m_Was || m_Gone >= kGapSeconds;
}

std::string Reach::Says() const
{
    if (m_Here)
    {
        return {};
    }
    if (Telling())
    {
        return "Can't reach your home right now";
    }
    if (!m_Rests)
    {
        return {};
    }
    if (m_Was && m_Gone >= kAgeSeconds && !m_Last.empty())
    {
        return std::format("As it was at {}", m_Last);
    }
    return !m_Network ? "Looking for your Wi-Fi" : m_Was ? "Reconnecting" : "Connecting to your home";
}

}
