#pragma once
// Keeps what was set up, with its token, on this device (common/Store.h).

#include "ha/HomeSetup.h"

namespace Home::HomeStore
{

// An empty setup when there is none.
HomeSetup Load();
bool Save(const HomeSetup& setup);
// Takes the server, the token and all the rest away.
bool Forget();

// The setup as somebody had made it by hand, before the panel began to follow
// the home: kept once, on this device only, so that there is a way back.
bool KeepBefore(const HomeSetup& setup);
// Empty when there is none.
HomeSetup Before();
// Whether the panel follows the home (HomeSync.h); not after somebody went
// back to the setup before.
bool Follows();
void SetFollows(bool follows);

}
