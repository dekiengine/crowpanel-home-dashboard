#pragma once

// Adding a device: which one, and where it goes. A room, the blinds, a card or
// a page of somebody's own, as the kind of device allows.

#include "setup/DevicePicker.h"
#include "setup/MenuScreens.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

namespace Home
{

class PlaceScreens
{
public:
    PlaceScreens(SetupScreens& screens, SetupState& state, DevicePicker& picker, MenuScreens& menu)
        : m_Screens(screens),
          m_State(state),
          m_Picker(picker),
          m_Menu(menu)
    {
    }

    // Back to so many screens after it; 0 for away
    void PickToAdd(size_t screens, Use use = Use::Any);
    // Where does this one go? Then back to the screen `screens` deep.
    void Place(const ListedDevice& device, size_t screens);

private:
    void ShowPlaces(SetupView& view, const ListedDevice& device, size_t screens);

    SetupScreens& m_Screens;
    SetupState& m_State;
    DevicePicker& m_Picker;
    MenuScreens& m_Menu;
};

}
