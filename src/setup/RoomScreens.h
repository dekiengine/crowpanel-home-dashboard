#pragma once

// The rooms of the setup: their order, and in one its picture, which of its
// lights and devices show, and the thermostat and sensors of its tile. What
// rooms there are, their names and what is in them are Home Assistant's.

#include "setup/DevicePicker.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <optional>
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

private:
    std::optional<std::string> AreaOf(size_t room) const;

    SetupScreens& m_Screens;
    SetupState& m_State;
    DevicePicker& m_Picker;
};

}
