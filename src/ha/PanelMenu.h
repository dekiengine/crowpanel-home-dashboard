#pragma once

// The menu on the left as the panel shows it, and the changes made to it on
// the panel itself: a page of a kind that somebody arranges becomes their own,
// and what they change is kept a moment later, as a tile is often moved by
// more than one place.

#include "ha/HomeSetup.h"

#include <functional>
#include <string_view>
#include <vector>

namespace Home
{

class PanelMenu
{
public:
    explicit PanelMenu(HomeSetup& setup)
        : m_Setup(setup)
    {
    }

    // From the setup as it is now. The panel's own menu gives a kind a button
    // when there are a few of it.
    void Build();

    const std::vector<MenuPage>& Pages() const { return m_Pages; }
    const MenuPage& operator[](size_t page) const { return m_Pages[page]; }
    size_t Size() const { return m_Pages.size(); }

    // That page, of a kind, becomes somebody's own: the first change they make
    // to it. The others stay as they are.
    void MakeOwn(size_t page);
    // The same, and the place on it of that device; -1 when it is not there.
    int OwnPlace(size_t page, std::string_view device);
    // Changes that page, one of somebody's own. False when it is not one.
    bool Change(size_t page, const std::function<void(MenuPage& page)>& change);

    // Each frame. True once, when what was changed is to be kept; not while it
    // `waits`.
    bool Due(float seconds, bool waits = false);

private:
    void KeepSoon();

    HomeSetup& m_Setup;
    std::vector<MenuPage> m_Pages;
    // Seconds until it is kept; 0 for nothing to keep
    float m_KeepIn = 0.0f;
};

}
