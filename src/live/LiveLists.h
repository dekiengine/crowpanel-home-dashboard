#pragma once

// The list the inspector shows for the device picked (Details::list): asked
// for while it is shown, and kept up to date. A tap ticks a to-do item, its cross takes it off,
// opens a folder of music or plays what is in it.

#include "ha/Details.h"
#include "ha/HomeLink.h"

#include <string>
#include <vector>

namespace Home
{

class LiveLists
{
public:
    // `which` of the lists that can be there at once
    void Start(HomeLink& link, size_t which)
    {
        m_Link = &link;
        m_Which = which;
        // Not taken for each other's
        m_Serial = static_cast<int>(which) * 1000000;
    }

    // The device the inspector shows, each frame; ListKind::None for none.
    // `adds`: the first row is to add one. `removes`: they can be taken off.
    void Show(const std::string& entity, ListKind kind, bool adds, bool removes);
    void Take(const HomeLink::News& news);
    void Update(float seconds);
    void Tap(int row);
    // That row off the list
    void Remove(int row);
    // The home cannot be reached: a tick it did not answer did not happen.
    void LetGo();
    // That row is the one to add one
    bool AddsAt(int row) const;

    const std::vector<Row>& Rows() const { return m_Rows; }
    // In place of rows: "One moment...", "Nothing coming"
    const std::string& Note() const { return m_Note; }

private:
    // Where in a player's library
    struct Place
    {
        std::string id;
        std::string type;
        std::string title;
    };

    void Ask();
    void MakeRows();
    // Of m_Items, what that row is of; less than 0 for none
    int ItemOf(int row) const;

    HomeLink* m_Link = nullptr;
    size_t m_Which = 0;
    std::string m_Entity;
    ListKind m_Kind = ListKind::None;
    bool m_Adds = false;
    bool m_Removes = false;
    int m_Serial = 0;
    bool m_Waiting = false;
    float m_Waited = 0.0f;
    bool m_Failed = false;
    std::vector<ListItem> m_Items;
    // As Home Assistant gave them
    std::vector<ListItem> m_Said;
    // Music: the folders opened, the last the one shown
    std::vector<Place> m_Path;
    std::vector<Row> m_Rows;
    std::string m_Note;
};

}
