#pragma once

// Home Assistant is the one place that says what the home has: its areas are
// the panel's rooms, and a device is in the room of its area. The panel keeps
// only how it shows them: the order, the pictures, the pages, what somebody
// took off. Following makes a setup say what the home says now.

#include "ha/HomeList.h"
#include "ha/HomeSetup.h"

#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// `setup`, with its rooms, blinds and names as `list` has them. What somebody
// arranged stays: the order of rooms and of what is in them, a room's picture,
// the pages, the cards, what is hidden. What the home has no more is gone from
// all of it.
HomeSetup Follow(const HomeSetup& setup, const HomeList& list);

// `after` as somebody left it in Edit, where `before` followed the home: what
// they took off is hidden from now on, and what they put back is not.
void KeepHidden(const HomeSetup& before, HomeSetup& after);

// Takes a device off the panel: out of its room, the blinds and those in no
// room. The pages and cards keep it.
void HideDevice(HomeSetup& setup, std::string_view id);
// Puts one the home has where Follow has it: in the room of its area, among
// the blinds, or with those in no room. It is hidden no more.
void ShowDevice(HomeSetup& setup, const HomeList& list, std::string_view id);
// Whether a room, the blinds or those in no room have it
bool Shows(const HomeSetup& setup, std::string_view id);

// What changed for somebody looking at the panel, a line each: "Room gone:
// Attic", "Now in Bedroom: Desk lamp"...
std::vector<std::string> Differences(const HomeSetup& before, const HomeSetup& after, const HomeList& list);

}
