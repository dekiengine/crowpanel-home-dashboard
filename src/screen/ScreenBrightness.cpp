#include "screen/ScreenBrightness.h"

#include "common/Style.h"

#include <cmath>

namespace Home
{

void ScreenBrightness::Update(float seconds, float target)
{
    Deki::IDisplay* display = Deki::Engine::GetInstance().GetDisplay();
    if (!display || !display->HasBrightness())
    {
        return;
    }
    m_Shown = MoveTowards(m_Shown, target, seconds / (target < m_Shown ? 1.5f : 0.2f));
    // Sent in steps the backlight can show, and once more as it arrives.
    if ((std::fabs(m_Shown - m_Sent) >= 1.0f / 256.0f || m_Shown == target) && m_Shown != m_Sent)
    {
        display->SetBrightness(m_Shown);
        m_Sent = m_Shown;
    }
}

}
