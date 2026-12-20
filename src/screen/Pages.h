#pragma once

// The panel's pages: the tiles', the second page, which is there at once in
// their place, and the Wi-Fi page, which comes up from below, over the
// side menu too, with the setup page over that. A page fully covered is switched off: it is
// not drawn, and its buttons do not take the touches meant for the page over it.

#include "common/Parts.h"
#include "common/Style.h"

#include <functional>

namespace Home
{

class Pages
{
public:
    // `wifiOpened`: the Wi-Fi page is about to show. `home`: there is one; a
    // panel without has the welcome page in place of the tiles and the menu.
    void Wire(const Parts& parts, bool home, std::function<void()> wifiOpened);
    void Update(float seconds);

    void ShowMore(bool show) { Show(m_More, show); }
    void ShowWifi(bool show) { Show(m_Wifi, show); }
    bool WifiWanted() const { return m_Wifi.want; }
    void ShowSetup(bool show) { Show(m_Setup, show); }
    bool SetupWanted() const { return m_Setup.want; }

private:
    // A page that slides over the tiles'.
    struct Sheet
    {
        Deki::Object* root = nullptr;
        // Where it is shown
        float homeX = 0.0f;
        float homeY = 0.0f;
        // How far off it waits
        float awayX = 0.0f;
        float awayY = 0.0f;
        // 0 off screen, 1 in place
        float shown = 0.0f;
        bool want = false;
        bool Covers() const { return shown >= 1.0f; }
    };

    static void Place(Sheet& sheet, Deki::Object* root, float awayX, float awayY);
    void Show(Sheet& sheet, bool show);

    Deki::Object* m_Home = nullptr;
    Sheet m_More;
    Sheet m_Wifi;
    Sheet m_Setup;
    Deki::Object* m_Rail = nullptr;
    std::function<void()> m_WifiOpened;
};

}
