#include "live/LiveDoor.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace Home
{

namespace
{
constexpr float kAskSeconds = 4.0f;
constexpr float kRingSeconds = 6.0f;

void ShowIcons(Deki2D::SpriteComponent* lock, Deki2D::SpriteComponent* unlock, bool locked, Deki::Color colour)
{
    SetShown(ObjectOf(lock), locked);
    SetShown(ObjectOf(unlock), !locked);
    for (Deki2D::SpriteComponent* icon : { lock, unlock })
    {
        if (icon)
        {
            icon->tintColor = colour;
        }
    }
}
}

void LiveDoor::Wire(const Parts& parts, const HomeSetup& setup, LiveLocks& locks)
{
    m_Locks = &locks;
    m_LockId = setup.lock;
    m_BellId = setup.doorbell;
    m_Text = parts.Get<Deki2D::TextComponent>("Door text");
    m_LockIcon = parts.Get<Deki2D::SpriteComponent>("Lock icon");
    m_UnlockIcon = parts.Get<Deki2D::SpriteComponent>("Unlock icon");
    m_CardText = parts.Get<Deki2D::TextComponent>("Cam unlock text");
    m_CardLock = parts.Get<Deki2D::SpriteComponent>("Cam lock icon");
    m_CardUnlock = parts.Get<Deki2D::SpriteComponent>("Cam unlock icon");
    m_Bell = parts.Get<Deki2D::SpriteComponent>("Cam bell");
    m_Event = parts.Get<Deki2D::TextComponent>("Cam event");
    parts.Button("Door", [this] { Tap(); });
    parts.Button("Cam unlock", [this] { Tap(); });
    m_Chip = parts.Find("Door");
    SetShown(parts.Find("Cam unlock"), !m_LockId.empty());
    ShowLock();
    ShowEvent();
}

// ---------------------------------------------------------------------------
// The lock

void LiveDoor::Tap()
{
    if (!m_LockKnown)
    {
        return;
    }
    if (m_State != "locked")
    {
        m_Locks->Work(m_LockId, m_Lock, "lock");
        return;
    }
    if (m_Asking <= 0.0f)
    {
        m_Asking = kAskSeconds;
        ShowLock();
        return;
    }
    m_Asking = 0.0f;
    ShowLock();
    m_Locks->Work(m_LockId, m_Lock, "unlock");
}

void LiveDoor::ShowLock()
{
    const bool locked = !m_LockKnown || m_State == "locked" || m_State == "unlocking";
    const bool moving = m_State == "locking" || m_State == "unlocking";
    // Only what there is to see to
    SetShown(m_Chip, m_LockKnown && m_State != "locked");
    SetText(m_Text, m_State == "locking"   ? "Locking..."
                    : m_State == "unlocking" ? "Unlocking..."
                    : m_State == "jammed"    ? "Jammed"
                    : m_State == "open"      ? "Open"
                                             : "Unlocked");
    SetText(m_CardText, m_Asking > 0.0f ? "Sure?" : locked ? "Unlock" : "Lock");
    const Deki::Color colour = !m_LockKnown || moving            ? kDim
                               : m_State == "jammed"             ? kRed
                               : locked && m_Asking <= 0.0f      ? kDim
                                                                 : kWarm;
    ShowIcons(m_LockIcon, m_UnlockIcon, locked, colour);
    ShowIcons(m_CardLock, m_CardUnlock, locked, colour);
    if (m_BellId.empty())
    {
        ShowEvent();
    }
}

// ---------------------------------------------------------------------------
// The doorbell

void LiveDoor::Show(const Entity* lock, const Entity* bell, std::optional<double> now)
{
    if (lock)
    {
        m_Lock = *lock;
    }
    if (lock && (lock->state != m_State || lock->Available() != m_LockKnown))
    {
        m_State = lock->state;
        m_LockKnown = lock->Available();
        m_Asking = 0.0f;
        ShowLock();
    }
    if (bell && (bell->state != m_BellState || !m_BellKnown))
    {
        ShowBell(*bell, now);
    }
}

// Two kinds of doorbell: an event, whose state is the time it last rang, and
// a sensor that is on while it rings.
void LiveDoor::ShowBell(const Entity& bell, std::optional<double> now)
{
    const bool first = !m_BellKnown;
    m_BellKnown = true;
    m_BellState = bell.state;
    const std::optional<double> at = ReadTime(bell.state);
    if (bell.state == "on" || (at && !first))
    {
        m_Since = 0.0;
        m_Ringing = kRingSeconds;
    }
    else if (at && now)
    {
        m_Since = std::max(0.0, *now - *at);
    }
    ShowEvent();
}

void LiveDoor::ShowEvent()
{
    SetShown(ObjectOf(m_Bell), m_Ringing > 0.0f);
    if (m_Ringing > 0.0f)
    {
        SetText(m_Event, "Someone is at the door");
        return;
    }
    if (!m_Since)
    {
        // An event that never rang is "unknown"
        const bool answers = m_BellKnown && m_BellState != "unavailable";
        SetText(m_Event, !m_BellId.empty()       ? std::string_view(answers ? "All quiet at the front door"
                                                                            : "The doorbell does not answer")
                         : m_LockId.empty()      ? std::string_view()
                         : !m_LockKnown          ? std::string_view("The lock does not answer")
                         : m_State == "locked"   ? std::string_view("Locked")
                                                 : std::string_view(m_Text ? m_Text->GetText() : ""));
        return;
    }
    m_ShownMinutes = static_cast<int>(*m_Since / 60.0);
    const int hours = m_ShownMinutes / 60;
    const int days = hours / 24;
    SetText(m_Event, m_ShownMinutes == 0 ? std::string("Doorbell · just now")
                     : hours == 0        ? std::format("Doorbell · {} min ago", m_ShownMinutes)
                     : days == 0         ? std::format("Doorbell · {} h ago", hours)
                     : days == 1         ? std::string("Doorbell · yesterday")
                                         : std::format("Doorbell · {} days ago", days));
}

void LiveDoor::Update(float seconds)
{
    if (m_Asking > 0.0f)
    {
        m_Asking -= seconds;
        if (m_Asking <= 0.0f)
        {
            ShowLock();
        }
    }
    if (m_Since)
    {
        *m_Since += seconds;
        if (m_Ringing <= 0.0f && static_cast<int>(*m_Since / 60.0) != m_ShownMinutes)
        {
            ShowEvent();
        }
    }
    if (m_Ringing > 0.0f)
    {
        m_Ringing -= seconds;
        if (m_Bell)
        {
            const float a = 0.65f + 0.35f * std::sin(m_Ringing * 9.0f);
            m_Bell->tintColor = WithAlpha(kAccent, a);
        }
        if (m_Ringing <= 0.0f)
        {
            ShowEvent();
        }
    }
}

}
