#pragma once

// Scenes made on the panel: how the home is now, kept, and what to ask of
// Home Assistant to have it so again. Plain data, so tests/ can check it.

#include "ha/Entity.h"
#include "ha/HomeSetup.h"
#include "ha/Messages.h"

#include <vector>

namespace Home
{

// The parts of the home a scene can set.
enum class Part
{
    Lights,
    Heating,
    Blinds,
    // Plugs, fans and such
    Others,
};
inline constexpr int kParts = 4;

// The devices of `part` that answer, as they are now.
std::vector<KeptState> KeepNow(const HomeSetup& setup, const Entities& entities, Part part);
// The part a kept device belongs to.
Part PartOf(const KeptState& kept);
// The calls that have them so again, as few as will do: devices set alike
// go in one. `now` tells what each can do.
std::vector<ServiceCall> CallsFor(const std::vector<KeptState>& kept, const Entities& now);

}
