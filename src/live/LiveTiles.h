#pragma once

// The devices on the tiles of the page on the screen: how each is, and what a
// tap on its button does.

#include "ha/HomeLink.h"
#include "ha/Places.h"
#include "ha/Thing.h"
#include "live/LiveLocks.h"
#include "live/LiveThings.h"

#include <optional>
#include <string>
#include <vector>

namespace Home
{

class LiveTiles
{
public:
    void Start(HomeLink& link, LiveLocks& locks, LiveThings& things);

    // The page shown has these.
    void Show(std::vector<Spot> spots, std::optional<double> now);
    // Something changed at home. Whether something shown did.
    bool Refresh(std::optional<double> now);
    // Whether something shown changed by itself.
    bool Update(float seconds);
    void Tap(int tile);
    // The home cannot be reached: none waits for its second tap any more.
    void LetGo();

    const std::vector<Spot>& Spots() const { return m_Spots; }
    const std::vector<ThingState>& Things() const { return m_Things; }

private:
    // m_Things as m_Plain, with what a tap just did.
    void Dress();

    HomeLink* m_Link = nullptr;
    LiveLocks* m_Locks = nullptr;
    LiveThings* m_Home = nullptr;
    std::vector<Spot> m_Spots;
    std::vector<ThingState> m_Things;
    // As they are but for the two below
    std::vector<ThingState> m_Plain;
    // One that opens the house waits for a second tap; one that only runs is
    // lit a moment. Seconds left.
    int m_Asking = -1;
    float m_AskLeft = 0.0f;
    int m_Ran = -1;
    float m_RanLeft = 0.0f;
};

}
