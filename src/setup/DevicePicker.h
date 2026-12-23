#pragma once

// Picking devices of the home, as Home Assistant lists them: any number of
// them, ticked, or one. A long list opens with the kinds there are, "Lights",
// "Blinds", each a list of its own. It can be searched, and a home's thousands
// of devices are only read when they are on the screen.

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
        // Only those Home Assistant has in this area: its id
        std::optional<std::string> area{};
        // Only these; all for none
        std::vector<std::string> only{};
        // For a page of the panel: what has more to show than a name comes
        // first, and what is new in the home over it
        bool page = false;
    };
    void PickMany(Many many);
    // What shows on that page of the menu, ticked: all the home has, the same
    // on every page. Not for "Home", which follows the home.
    void PickForPage(size_t page);
    // Those in `ids`, ticked, at most `most`
    void PickIds(std::string title, Use use, size_t most, std::function<std::vector<std::string>&()> ids,
                 std::optional<std::string> area = {});
    // One, or `none`
    void PickOne(std::string title, Use use, std::string now, std::string none,
                 std::function<void(std::string id, std::string name)> picked, std::optional<std::string> area = {});

private:
    struct One
    {
        std::string title{};
        Use use = Use::Any;
        std::string now{};
        std::string none{};
        std::function<void(std::string id, std::string name)> picked{};
        std::optional<std::string> area{};
        // How many screens there were before
        size_t under = 0;
    };
    // `group`: only those of it, a screen on from the kinds
    void ShowMany(Many many, std::optional<Group> group);
    void ShowWait(SetupView& view);
    void ShowOne(One one, std::optional<Group> group);

    // Those that fit, by kind, as places in the home's list
    std::vector<uint16_t> Those(Use use, const std::optional<std::string>& area, std::optional<Group> group,
                                std::string_view search) const;
    std::vector<uint16_t> Those(const Many& many, std::optional<Group> group, std::string_view search) const;
    // One line for each kind in `order`; none when the list is short enough,
    // or all of one kind. `has`: those ticked, for how many there are.
    std::vector<SetupLine> KindLines(const std::vector<uint16_t>& order,
                                     const std::function<bool(std::string_view)>& has,
                                     const std::function<void(Group)>& open, bool page = false) const;
    // Opens those that are new in the home, when there are some
    void AddFreshLine(std::vector<SetupLine>& lines, const Many& many);

    SetupScreens& m_Screens;
    SetupState& m_State;
};

}
