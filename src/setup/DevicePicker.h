#pragma once

// Picking devices of the home, as Home Assistant lists them: any number of
// them, ticked, or one. The list can be searched, and a home's thousands of
// devices are only read when they are on the screen.

#include "ha/HomeList.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class DevicePicker
{
public:
    DevicePicker(SetupScreens& screens, SetupState& state)
        : m_Screens(screens),
          m_State(state)
    {
    }

    struct Many
    {
        std::string title{};
        Use use = Use::Any;
        size_t most = 0;
        std::function<size_t()> count{};
        std::function<bool(std::string_view)> has{};
        std::function<void(const ListedDevice&)> flip{};
        // One to go on with, in place of ticking: those not used yet first
        bool one = false;
        // Over the list, then
        std::string note{};
        // Only those Home Assistant has in this area: its id
        std::optional<std::string> area{};
    };
    void PickMany(Many many);
    // Those in `ids`, ticked, at most `most`
    void PickIds(std::string title, Use use, size_t most, std::function<std::vector<std::string>&()> ids,
                 std::optional<std::string> area = {});
    // One, or `none`
    void PickOne(std::string title, Use use, std::string now, std::string none,
                 std::function<void(std::string id, std::string name)> picked, std::optional<std::string> area = {});

private:
    SetupScreens& m_Screens;
    SetupState& m_State;
};

}
