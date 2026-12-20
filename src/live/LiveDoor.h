#pragma once

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/HomeLink.h"
#include "live/LiveLocks.h"

#include <optional>
#include <string>

namespace Home
{

// Somebody's own front door: its lock, on the doorbell card and, while it is
// not locked, on a chip in the header, and when the bell last rang. Locking takes a tap; unlocking
// takes two, so that nobody opens the house by brushing past the panel.
class LiveDoor
{
public:
    void Wire(const Parts& parts, const HomeSetup& setup, LiveLocks& locks);
    void Update(float seconds);

    // Nothing while Home Assistant has not said. `now`: seconds since 1970,
    // when this device knows.
    void Show(const Entity* lock, const Entity* bell, std::optional<double> now);

private:
    void Tap();
    void ShowLock();
    void ShowBell(const Entity& bell, std::optional<double> now);
    void ShowEvent();

    LiveLocks* m_Locks = nullptr;
    std::string m_LockId;
    std::string m_BellId;

    Deki::Object* m_Chip = nullptr;
    Deki2D::TextComponent* m_Text = nullptr;
    Deki2D::SpriteComponent* m_LockIcon = nullptr;
    Deki2D::SpriteComponent* m_UnlockIcon = nullptr;
    Deki2D::TextComponent* m_CardText = nullptr;
    Deki2D::SpriteComponent* m_CardLock = nullptr;
    Deki2D::SpriteComponent* m_CardUnlock = nullptr;
    Deki2D::SpriteComponent* m_Bell = nullptr;
    Deki2D::TextComponent* m_Event = nullptr;

    Entity m_Lock;
    // As Home Assistant has it: "locked", "unlocking"...
    std::string m_State;
    bool m_LockKnown = false;
    // Seconds the second tap to unlock is waited for
    float m_Asking = 0.0f;

    std::string m_BellState;
    bool m_BellKnown = false;
    // Seconds since it rang, or nothing when that is not known
    std::optional<double> m_Since;
    // It rings on the card this much longer
    float m_Ringing = 0.0f;
    int m_ShownMinutes = -1;
};

}
