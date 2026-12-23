#pragma once

// Under the tiles of somebody's own page while it is being changed: how large
// the picked tile is, where it goes, and off the page with it.

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/HomeSetup.h"

#include <array>
#include <functional>
#include <optional>

namespace Home
{

class TileTools
{
public:
    struct Events
    {
        std::function<void(TileSize size)> size;
        // One place back (-1) or on (1)
        std::function<void(int by)> move;
        std::function<void()> remove;
        // Another device in its place
        std::function<void()> replace;
        // Another name, in Home Assistant
        std::function<void()> rename;
    };

    void Wire(const Parts& parts, Events events);
    // `size`: the picked tile's; nothing while none is picked. `named`: its name
    // is one that can be changed.
    void Show(bool shown, std::optional<TileSize> size, bool named);

private:
    Events m_Events;
    Deki::Object* m_Root = nullptr;
    Deki::Object* m_Buttons = nullptr;
    Deki::Object* m_Hint = nullptr;
    Deki::Object* m_Name = nullptr;
    std::array<Deki2D::ShapeComponent*, 3> m_Sizes{};
    std::array<Deki2D::TextComponent*, 3> m_Texts{};
};

}
