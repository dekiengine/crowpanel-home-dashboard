#pragma once

// Water, smoke or gas somewhere at home: over everything, whatever the panel
// was doing and also with its screen off, until somebody says they saw it. It
// makes no sound.

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Warnings.h"

#include <array>
#include <functional>
#include <vector>

namespace Home
{

class WarningPage
{
public:
    ~WarningPage();
    // `seen`: a tap on its button.
    void Wire(const Parts& parts, std::function<void()> seen);

    // Those to show; none puts it away.
    void Update(float seconds, const std::vector<Warning>& warnings);
    // It has the whole screen
    bool IsOpen() const { return m_Open; }

private:
    void Show(bool shown);
    void Tell(const std::vector<Warning>& warnings);

    Deki::Object* m_Page = nullptr;
    bool m_Open = false;
    std::vector<Warning> m_Shown;
    // Where the ring around the icon is on its way out, 0 to 1
    float m_Pulse = 0.0f;
    float m_RingSize = 0.0f;

    Deki2D::ShapeComponent* m_Back = nullptr;
    Deki2D::ShapeComponent* m_Dot = nullptr;
    Deki2D::ShapeComponent* m_Ring = nullptr;
    // As kIcons has them
    std::array<Deki::Object*, 3> m_Icons{};
    Deki2D::TextComponent* m_What = nullptr;
    Deki2D::TextComponent* m_Where = nullptr;
    Deki2D::TextComponent* m_Since = nullptr;
    Deki2D::TextComponent* m_Advice = nullptr;
    Deki2D::TextComponent* m_More = nullptr;
};

}  // namespace Home
