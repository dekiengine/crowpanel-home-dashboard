#pragma once

// Included first in a file whose code runs once per tap or less: the panel's
// compiler makes it small instead of fast. The app has 3.5 MB on the panel, and
// what is drawn every frame needs that room more.
#ifdef ESP_PLATFORM
#pragma GCC optimize("Os")
#endif
