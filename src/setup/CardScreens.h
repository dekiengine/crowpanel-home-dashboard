#pragma once

// What the home has one of, or a few, beside its rooms: the scene buttons, the
// blinds, and the devices the cards of "More" show.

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
    // The front door, and the energy
    void ShowDoor(SetupView& view);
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
