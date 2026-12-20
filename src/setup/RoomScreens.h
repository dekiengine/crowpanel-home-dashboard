#pragma once

// The rooms of the setup: their order, and in one its name, picture, lights,
// other devices, thermostat, sensors and level.

#include "setup/DevicePicker.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <string>

namespace Home
{

class RoomScreens
{
public:
    RoomScreens(SetupScreens& screens, SetupState& state, DevicePicker& picker)
        : m_Screens(screens),
          m_State(state),
          m_Picker(picker)
    {
    }

    void ShowRooms(SetupView& view);
    void ShowRoom(SetupView& view, size_t room);
    // A new one, named first
    void AddRoom(const std::string& floor = {});

private:
    void ShowLevels(SetupView& view, size_t room);

    SetupScreens& m_Screens;
    SetupState& m_State;
    DevicePicker& m_Picker;
};

}
