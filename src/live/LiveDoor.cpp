#include "live/LiveDoor.h"

namespace Home
{

void LiveDoor::Wire(const Parts& parts, const HomeSetup& setup, LiveLocks& locks)
{
    m_Locks = &locks;
    m_Id = setup.lock;
    m_Text = parts.Get<Deki2D::TextComponent>("Door text");
    m_LockIcon = parts.Get<Deki2D::SpriteComponent>("Lock icon");
    m_UnlockIcon = parts.Get<Deki2D::SpriteComponent>("Unlock icon");
    parts.HomeButton("Door", [this] { Tap(); });
    m_Chip = parts.Find("Door");
    SetShown(m_Chip, false);
}

void LiveDoor::Tap()
{
    if (m_Known && m_Lock.state != "locked")
    {
        m_Locks->Work(m_Id, m_Lock, "lock");
    }
}

void LiveDoor::Rest(bool rests)
{
    m_Rests = rests;
    SetShown(m_Chip, !rests && m_Known && m_Lock.state != "locked");
}

void LiveDoor::Show(const Entity* lock)
{
    if (!lock)
    {
        return;
    }
    m_Lock = *lock;
    m_Known = lock->Available();
    const std::string& state = m_Lock.state;
    // Only what there is to see to
    SetShown(m_Chip, !m_Rests && m_Known && state != "locked");
    SetText(m_Text, state == "locking"     ? "Locking..."
                    : state == "unlocking" ? "Unlocking..."
                    : state == "jammed"    ? "Jammed"
                    : state == "open"      ? "Open"
                                           : "Unlocked");
    const bool locked = state == "unlocking";
    SetShown(ObjectOf(m_LockIcon), locked);
    SetShown(ObjectOf(m_UnlockIcon), !locked);
    const Deki::Color colour = locked || state == "locking" ? kDim : state == "jammed" ? kRed : kWarm;
    for (Deki2D::SpriteComponent* icon : { m_LockIcon, m_UnlockIcon })
    {
        if (icon)
        {
            icon->tintColor = colour;
        }
    }
}

}
