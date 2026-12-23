#pragma once

// The menu on the left in the setup: the order of its buttons, the name and
// icon of each, the devices on a page of somebody's own, and new pages.

#include "setup/DevicePicker.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <functional>
#include <utility>

namespace Home
{

class MenuScreens
{
public:
    // `rooms`: opens the list of them, which are the page "Home"
    MenuScreens(SetupScreens& screens, SetupState& state, DevicePicker& picker, std::function<void()> rooms)
        : m_Screens(screens),
          m_State(state),
          m_Picker(picker),
          m_Rooms(std::move(rooms))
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

private:
    // Last; its place there
    size_t AddToMenu(MenuPage page);

    SetupScreens& m_Screens;
    SetupState& m_State;
    DevicePicker& m_Picker;
    std::function<void()> m_Rooms;
};

}
