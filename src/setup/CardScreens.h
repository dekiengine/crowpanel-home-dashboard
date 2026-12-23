#pragma once

// What the home has one of, or a few, beside its rooms: the scene buttons, the
// blinds, what the top of the screen shows, and the meters.

#include "setup/DevicePicker.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <string>

namespace Home
{

class CardScreens
{
public:
    CardScreens(SetupScreens& screens, SetupState& state, DevicePicker& picker)
        : m_Screens(screens),
          m_State(state),
          m_Picker(picker)
    {
    }

    void ShowScenes(SetupView& view);
    void PickBlinds();
    void ShowBlind(SetupView& view, size_t blind);
    // Beside the clock: the weather, the lock and the vacuum
    void ShowTop(SetupView& view);
    void ShowEnergy(SetupView& view);
    // The one device of the setup's `field`
    void PickSingle(std::string title, Use use, std::string HomeSetup::* field);
    // A row that opens that, with the device's name
    SetupLine SingleLine(std::string icon, std::string name, Use use, std::string HomeSetup::* field);

private:
    SetupScreens& m_Screens;
    SetupState& m_State;
    DevicePicker& m_Picker;
};

}
