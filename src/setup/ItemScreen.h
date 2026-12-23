#pragma once

// Something more on a to-do list: typed on the screen's keyboard, one after
// the other, until somebody is done. It is on the list once Home Assistant
// says so.

#include "ha/HomeLink.h"
#include "setup/SetupScreens.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace Home
{

class ItemScreen
{
public:
    explicit ItemScreen(SetupScreens& screens)
        : m_Screens(screens)
    {
    }

    void Wire(HomeLink& link, std::function<void()> close)
    {
        m_Link = &link;
        m_Close = std::move(close);
    }

    // `list`: its entity, and what it is called.
    void Start(std::string list, std::string name);
    // What Home Assistant said to the calls that wait for an answer.
    void Take(const std::vector<CallAnswer>& answers);
    void Forget();

private:
    void Show(SetupView& view);
    void Add(const std::string& text);
    void Done();

    SetupScreens& m_Screens;
    HomeLink* m_Link = nullptr;
    std::function<void()> m_Close;
    std::string m_List;
    std::string m_Name;
    // What was typed last, and whether it is on the list
    std::string m_Item;
    bool m_There = false;
    // In the box: what could not be added, to try it again
    std::string m_Again;
    // The call that waits for an answer; 0 for none
    int m_Tag = 0;
    int m_LastTag = 0;
};

}
