#pragma once

// Under the tiles of somebody's own page while it is being changed: another
// name for the picked tile, another device in its place, and off the page with
// it. Where it goes and how large it is, a finger does on the tile (RoomBoard).

#include "common/Parts.h"
#include "common/Style.h"

#include <functional>

namespace Home
{

class TileTools
{
public:
    struct Events
    {
        std::function<void()> remove;
        // Another device in its place
        std::function<void()> replace;
        // Another name, in Home Assistant
        std::function<void()> rename;
    };

    void Wire(const Parts& parts, Events events);
    // `named`: the picked tile's name is one that can be changed.
    void Show(bool shown, bool picked, bool named);
    // The home cannot be reached, which has the names.
    void Rest(bool rests);

private:
    Events m_Events;
    Deki::Object* m_Root = nullptr;
    Deki::Object* m_Buttons = nullptr;
    Deki::Object* m_Hint = nullptr;
    Deki::Object* m_Name = nullptr;
    Deki2D::TextComponent* m_NameText = nullptr;
};

}
