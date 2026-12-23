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

}
