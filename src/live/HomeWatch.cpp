#include "live/HomeWatch.h"

#include "common/Store.h"

#include <deki/Engine.h>
#include "ha/HomeList.h"
#include "ha/HomeSync.h"
#include "ha/NewDevices.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>

namespace Home
{

namespace
{
constexpr const char* kKnownFile = "known-devices";
constexpr const char* kWaitingFile = "new-devices";
// After Home Assistant said so: a new device comes as several entities, one
// after the other
constexpr float kLookSeconds = 1.5f;
constexpr float kAgainSeconds = 5.0f;
constexpr size_t kMostWaiting = 20;
// The list as it last was, also across the panel starting anew: the same
// again is not read through
size_t s_Seen = 0;

std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> out;
    size_t at = 0;
    while (at < text.size())
    {
        const size_t end = std::min(text.find('\n', at), text.size());
        if (end > at)
        {
            out.emplace_back(text.substr(at, end - at));
        }
        at = end + 1;
    }
    return out;
}

std::string Joined(const std::vector<std::string>& lines)
{
    std::string out;
    for (const std::string& line : lines)
    {
        out += line + "\n";
    }
    return out;
}
}

void HomeWatch::Start(HomeLink& link, const HomeSetup& setup, Events events, bool follows)
{
    m_Follows = follows;
    m_Link = &link;
    m_Setup = &setup;
    m_Events = std::move(events);
    m_Waiting = Lines(Store::Read(kWaitingFile));
    // Somebody changed the setup, and the link that lived on says nothing new
    if (s_Seen == 0)
    {
        m_LookIn = kLookSeconds;
    }
}

void HomeWatch::Update(float seconds, const HomeLink::News* news, bool busy)
{
    if (news && news->devices)
    {
        m_LookIn = kLookSeconds;
    }
    if (busy)
    {
        return;
    }
    if (m_Next)
    {
        const HomeSetup next = *std::exchange(m_Next, std::nullopt);
        if (*m_Setup == m_From)
        {
            m_Events.save(next);
        }
        else
        {
            // Somebody changed the panel since: worked out anew
            LookAgain();
        }
        return;
    }
    if (m_LookIn == 0.0f)
    {
        return;
    }
    m_LookIn = std::max(0.0f, m_LookIn - seconds);
    if (m_LookIn > 0.0f)
    {
        return;
    }
    if (m_Link->State() != LinkState::Online)
    {
        m_LookIn = kAgainSeconds;
        return;
    }
    m_Link->Ask({ .kind = SetupJob::Kind::List, .id = kJob, .server = m_Setup->server, .secret = m_Setup->token });
}

void HomeWatch::Take(SetupAnswer answer)
{
    if (answer.list.empty())
    {
        return;
    }
    const size_t seen = std::hash<std::string>{}(answer.list);
    if (seen == s_Seen)
    {
        return;
    }
    s_Seen = seen;
    const HomeList list(std::move(answer.list));
    const std::string kept = Store::Read(kKnownFile);
    KnownDevices known(kept);
    const HomeSetup next = Follow(*m_Setup, list);
    if (!m_Follows)
    {
        const std::vector<std::string> lines = Differences(*m_Setup, next, list);
        DEKI_LOG_WARNING(
            "FOLLOW: home has %d areas, %d listed%s; panel %d rooms now, %d after; %d in no room; %d changes",
            static_cast<int>(list.Rooms().size()), static_cast<int>(list.Devices().size()),
            list.IsWhole() ? "" : " (short list)", static_cast<int>(m_Setup->rooms.size()),
            static_cast<int>(next.rooms.size()), static_cast<int>(next.loose.size()), static_cast<int>(lines.size()));
        for (const std::string& line : lines)
        {
            DEKI_LOG_WARNING("FOLLOW: %s", line.c_str());
        }
        for (const RoomPlan& room : next.rooms)
        {
            DEKI_LOG_WARNING("FOLLOW: room after: %s, %d lights, %d other", room.name.c_str(),
                             static_cast<int>(room.lights.size()), static_cast<int>(room.devices.size()));
        }
        DEKI_LOG_WARNING("FOLLOW: end");
        return;
    }
    const std::vector<std::string> arrived = TakeNew(next.loose, known, kept.empty());
    if (std::string text = known.Text(); text != kept)
    {
        Store::Write(kKnownFile, text);
    }
    // Those that left the home, or were given an area, wait no more
    const size_t before = m_Waiting.size();
    std::erase_if(m_Waiting, [&](const std::string& id) { return !std::ranges::contains(next.loose, id); });
    bool changed = m_Waiting.size() != before;
    for (const std::string& id : arrived)
    {
        if (m_Waiting.size() < kMostWaiting && !std::ranges::contains(m_Waiting, id))
        {
            m_Waiting.push_back(id);
            changed = true;
        }
    }
    if (changed)
    {
        Store::Write(kWaitingFile, Joined(m_Waiting));
    }
    if (next != *m_Setup)
    {
        m_Next = next;
        m_From = *m_Setup;
    }
}

void HomeWatch::LookAgain()
{
    m_Next.reset();
    s_Seen = 0;
    m_LookIn = kLookSeconds;
}

void HomeWatch::Forget()
{
    if (!m_Waiting.empty())
    {
        m_Waiting.clear();
        Store::Write(kWaitingFile, {});
    }
}

}
