#pragma once

// Where a device that is new in the home goes: its room, a page of somebody's
// own, or the top of the screen, as the kind of device allows.

#include "setup/MenuScreens.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

namespace Home
{

class PlaceScreens
{
public:
    PlaceScreens(SetupScreens& screens, SetupState& state, MenuScreens& menu)
        : m_Screens(screens),
          m_State(state),
          m_Menu(menu)
    {
    }

    // Where does this one go? Then back to the screen `screens` deep.
    void Place(const ListedDevice& device, size_t screens);

private:
    void ShowPlaces(SetupView& view, const ListedDevice& device, size_t screens);

    SetupScreens& m_Screens;
    SetupState& m_State;
    MenuScreens& m_Menu;
};

}
