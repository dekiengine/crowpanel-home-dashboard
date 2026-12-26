#include "common/HomeGate.h"

#include "FocusSystem.h"

#include <iterator>
#include <utility>

namespace Home
{

void HomeGate::Add(DekiInput::InputCollider* hit, bool slides)
{
    if (!hit)
    {
        return;
    }
    const size_t which = m_All.size();
    m_All.push_back({ .hit = hit, .slides = slides });
    hit->onPointerUp.push_back(
        [this, which](float, float)
        {
            // A page that scrolls away with the finger takes it from the button
            if (std::exchange(m_All[which].touched, false) && m_All[which].hit->IsPointerInside() && m_Told)
            {
                m_Told();
            }
        });
    if (m_Shut)
    {
        TakeAway(which);
    }
}

void HomeGate::Shut(bool shut)
{
    if (std::exchange(m_Shut, shut) == shut)
    {
        return;
    }
    for (size_t i = 0; i < m_All.size(); ++i)
    {
        Kept& one = m_All[i];
        one.touched = false;
        if (shut)
        {
            one.hit->CancelInput();
            TakeAway(i);
            continue;
        }
        one.away = false;
        one.hit->onPointerDown = std::exchange(one.down, {});
    }
}

void HomeGate::Update()
{
    for (size_t i = 0; m_Shut && i < m_All.size(); ++i)
    {
        if (m_All[i].hit->onPointerDown.size() != 1)
        {
            TakeAway(i);
        }
    }
}

// All that is done with a finger on a button, a bar or a dial begins with it
// coming down there.
void HomeGate::TakeAway(size_t which)
{
    Kept& one = m_All[which];
    auto& down = one.hit->onPointerDown;
    // Before those that came since it was taken away is the gate's own
    const auto first = down.begin() + (std::exchange(one.away, true) ? 1 : 0);
    std::move(first, down.end(), std::back_inserter(one.down));
    down.clear();
    down.push_back(
        [this, which](float, float)
        {
            // Under something that lies over it, a touch is not for this one
            if (Deki2D::FocusSystem::IsInputBlocked(m_All[which].hit->GetOwner()))
            {
                return;
            }
            m_All[which].touched = !m_All[which].slides;
            if (m_All[which].slides && m_Told)
            {
                m_Told();
            }
        });
}

}
