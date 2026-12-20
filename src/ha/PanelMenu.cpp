#include "ha/PanelMenu.h"

#include "ha/Places.h"

#include <algorithm>

namespace Home
{

namespace
{
constexpr float kKeepSeconds = 1.5f;
}

void PanelMenu::Build()
{
    m_Pages = MenuOf(m_Setup.menu.empty() ? PlainMenu() : m_Setup.menu,
                     [this](MenuPage::Kind kind) { return HasKind(m_Setup, kind); });
}

void PanelMenu::KeepSoon()
{
    m_KeepIn = kKeepSeconds;
}

void PanelMenu::MakeOwn(size_t page)
{
    using Kind = MenuPage::Kind;
    if (page >= m_Pages.size())
    {
        return;
    }
    const Kind kind = m_Pages[page].kind;
    if (kind == Kind::Own || kind == Kind::Home || kind == Kind::More)
    {
        return;
    }
    // The panel's own menu, now kept, with the page in it as it is
    if (m_Setup.menu.empty())
    {
        m_Setup.menu = PlainMenu();
    }
    const auto kept = std::ranges::find(m_Setup.menu, kind, &MenuPage::kind);
    if (kept == m_Setup.menu.end())
    {
        return;
    }
    *kept = Arranged(m_Setup, *kept);
    Build();
    KeepSoon();
}

int PanelMenu::OwnPlace(size_t page, std::string_view device)
{
    MakeOwn(page);
    if (page >= m_Pages.size())
    {
        return -1;
    }
    const std::vector<std::string>& devices = m_Pages[page].devices;
    const auto found = std::ranges::find(devices, device);
    return found == devices.end() ? -1 : static_cast<int>(found - devices.begin());
}

bool PanelMenu::Change(size_t page, const std::function<void(MenuPage& page)>& change)
{
    // The menu shows somebody's own pages in the order they are kept; pages the
    // home has nothing for are only kept
    const auto isOwn = [](const MenuPage& p) { return p.kind == MenuPage::Kind::Own; };
    if (page >= m_Pages.size() || !isOwn(m_Pages[page]))
    {
        return false;
    }
    auto nth = std::count_if(m_Pages.begin(), m_Pages.begin() + static_cast<std::ptrdiff_t>(page), isOwn);
    for (MenuPage& kept : m_Setup.menu)
    {
        if (isOwn(kept) && nth-- == 0)
        {
            change(kept);
            m_Pages[page].devices = kept.devices;
            m_Pages[page].sizes = kept.sizes;
            KeepSoon();
            return true;
        }
    }
    return false;
}

bool PanelMenu::Due(float seconds)
{
    if (m_KeepIn <= 0.0f)
    {
        return false;
    }
    m_KeepIn -= seconds;
    return m_KeepIn <= 0.0f;
}

}
