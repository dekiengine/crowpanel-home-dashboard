#pragma once

// The list every screen of the setup is made of: rows that scroll under the
// finger, with an icon, two lines of text, and on the right what can be done.
// A home can have thousands of devices, so a row is only asked for when it is
// on the screen.

#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Style.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Deki2D
{
class ClipComponent;
class ScrollComponent;
}
namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class TouchFeedback;

struct SetupRow
{
    // What is at its right end
    enum class End : uint8_t
    {
        None,
        // An arrow: a tap opens more
        Open,
        // A round box, ticked or not
        Tick,
        // A cross to take it out
        Remove,
    };

    // As IconArt has them; empty for none
    std::string icon{};
    std::string name{};
    std::string note{};
    std::string value{};
    End end = End::None;
    bool ticked = false;
    // Arrows to move it, when it is not the first or the last
    bool up = false;
    bool down = false;
    // Its name in the colour of a warning
    bool warns = false;
};

// Where a row was tapped.
enum class RowTap : uint8_t
{
    Row,
    Up,
    Down,
    Remove,
};

class SetupList
{
public:
    using ReadRow = std::function<SetupRow(int)>;
    using Tapped = std::function<void(int, RowTap)>;

    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch);

    // `count` rows from `offset` on, as Offset gave it.
    void Show(int count, ReadRow read, Tapped tapped, float offset);
    // The same rows, changed.
    void Refresh();
    float Offset() const;
    // Each frame while it is shown.
    void Update();

private:
    struct Slot
    {
        Deki::Object* self = nullptr;
        Deki::Object* body = nullptr;
        // The row it has, or -1
        int row = -1;
        Deki2D::ShapeComponent* face = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::TextComponent* note = nullptr;
        Deki2D::TextComponent* value = nullptr;
        Deki::Object* open = nullptr;
        Deki2D::ShapeComponent* tick = nullptr;
        Deki::Object* mark = nullptr;
        // Up, down, remove
        std::array<Deki::Object*, 3> buttons{};
        // Those, and the row itself
        std::array<DekiInput::InputCollider*, 4> hits{};
    };

    Slot& SlotOf(Deki::Object* self);
    void Fill(Slot& slot);

    const IconArt* m_Art = nullptr;
    TouchFeedback* m_Touch = nullptr;
    Deki2D::ScrollComponent* m_Scroll = nullptr;
    Deki2D::ClipComponent* m_Clip = nullptr;
    std::vector<Slot> m_Slots;
    int m_Count = 0;
    ReadRow m_Read;
    Tapped m_Tapped;
};

}
