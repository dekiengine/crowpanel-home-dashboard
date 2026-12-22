#pragma once

// The screen's brightness and what it does at night. It is changed as it is
// set, without a "Done".

#include "screen/ScreenSettings.h"
#include "setup/SetupScreens.h"

#include <functional>
#include <string>

namespace Home
{

class ScreenScreens
{
public:
    explicit ScreenScreens(SetupScreens& screens)
        : m_Screens(screens)
    {
    }

    // `darkNow`: the screen off, until a touch.
    void Wire(ScreenSettings& settings, std::function<void()> darkNow);

    void Show(SetupView& view);
    // "Off from 22:00 to 6:00"
    std::string Summary() const;

private:
    SetupScreens& m_Screens;
    ScreenSettings* m_Settings = nullptr;
    std::function<void()> m_DarkNow;
};

}
