#pragma once

// The menu on the left in the setup: the order of its buttons, the name and
// icon of each, the devices on a page of somebody's own, and new pages.

#include "setup/DevicePicker.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <functional>

namespace Home
{

class MenuScreens
{
public:
    MenuScreens(SetupScreens& screens, SetupState& state, DevicePicker& picker)
        : m_Screens(screens),
          m_State(state),
          m_Picker(picker)
    {
    }

    void ShowMenu(SetupView& view);
    void ShowMenuPage(SetupView& view, size_t page);
    void ShowPageDevices(SetupView& view, size_t page);
    void ReplaceDevice(size_t page, size_t which);
    // What a new page can be: one of somebody's own, or one ready made that
    // keeps up with the home (all the lights, the cameras...)
    void ShowNewPage(SetupView& view);
    // A new page, named first. `then` gets its place in the menu; without one
    // the page opens
    void AddPage(std::function<void(size_t)> then);
    // Its place there
    size_t AddToMenu(MenuPage page);

private:
    SetupScreens& m_Screens;
    SetupState& m_State;
    DevicePicker& m_Picker;
};

}
