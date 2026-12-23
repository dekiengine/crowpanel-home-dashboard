#pragma once

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/HomeLink.h"
#include "live/LiveLocks.h"

#include <string>

namespace Home
{

// The lock of somebody's front door at the top of the screen, there only while
// it is not locked. A tap locks it; unlocking is on its tile.
class LiveDoor
{
public:
    void Wire(const Parts& parts, const HomeSetup& setup, LiveLocks& locks);
    // Nothing while Home Assistant has not said.
    void Show(const Entity* lock);
    // The home cannot be reached: it is not there then.
    void Rest(bool rests);

private:
    void Tap();

    LiveLocks* m_Locks = nullptr;
    std::string m_Id;
    Entity m_Lock;
    bool m_Known = false;

    Deki::Object* m_Chip = nullptr;
    Deki2D::TextComponent* m_Text = nullptr;
    Deki2D::SpriteComponent* m_LockIcon = nullptr;
    Deki2D::SpriteComponent* m_UnlockIcon = nullptr;
    bool m_Rests = false;
};

}
