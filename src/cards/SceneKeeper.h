#pragma once

// The scene buttons changed on the panel itself: hold one, pick what it sets
// (SceneEdit), and the home as it is now is kept on it, in the setup.

#include "cards/SceneBar.h"
#include "cards/SceneEdit.h"
#include "common/Parts.h"
#include "ha/HomeSetup.h"
#include "live/LiveHome.h"

#include <functional>
#include <vector>

namespace Home
{

class SceneKeeper
{
public:
    // `opened`: the editor covers the room's cards, or no longer does.
    void Wire(const Parts& parts, SceneBar& bar, LiveHome& live, HomeSetup& setup, std::function<void(bool)> opened);

    void Close() { m_Edit.Close(); }
    bool IsOpen() const { return m_Edit.IsOpen(); }
    void Update(float seconds) { m_Edit.Update(seconds); }

private:
    // Shown, and saved
    void Keep(std::vector<ScenePlan> scenes);

    SceneEdit m_Edit;
    LiveHome* m_Live = nullptr;
    HomeSetup* m_Setup = nullptr;
};

}
