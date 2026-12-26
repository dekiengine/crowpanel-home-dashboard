#pragma once

// A list in the inspector: a calendar's days, a shopping list, music to play,
// or a choice of more than fit in a row. As many rows as fit in the room it
// is given, and pages for the rest.

#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Details.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace Home
{

class InspectorList
{
public:
    // The least room it takes: one row, in pixels of the scene
    static constexpr float kLeastTall = 44.0f;

    // `tapped`: the row, counted from the first of all of them. `removed`: its
    // cross was.
    void Wire(const Parts& parts, const IconArt& art, std::function<void(int at)> tapped,
              std::function<void(int at)> removed);
    Deki::Object* Part() const { return m_Part; }
    // How tall it is, in pixels of the scene.
    void SetTall(float tall) { m_Tall = tall; }
    // From its first page, for another device.
    void Restart() { m_First = 0; }
    // `items`: a list of things to do, where a ticked one is done. `note`
    // stands in for rows there are not, or not yet. `away`: none of them can be
    // tapped now.
    void Show(std::vector<Row> rows, std::string note, bool items, bool away);

private:
    static constexpr int kRows = 7;

    struct Slot
    {
        Deki2D::ShapeComponent* shape = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* text = nullptr;
        Deki2D::TextComponent* side = nullptr;
        // The cross that takes it off the list
        Deki::Object* remove = nullptr;
    };
    void Draw();
    // The text, what is at its right and the icon beside each other, left of
    // the cross where there is one.
    static void Share(const Slot& slot, const Row& row);

    const IconArt* m_Art = nullptr;
    std::function<void(int at)> m_Tapped;
    std::function<void(int at)> m_Removed;
    std::vector<Row> m_Shown;
    std::string m_Note;
    bool m_Items = false;
    bool m_Away = false;
    float m_Tall = kLeastTall;
    // The first row shown, and how many fit
    int m_First = 0;
    int m_Fit = 1;

    Deki::Object* m_Part = nullptr;
    std::array<Slot, kRows> m_Slots{};
    Deki::Object* m_Pager = nullptr;
    Deki2D::TextComponent* m_Page = nullptr;
    Deki2D::TextComponent* m_NoteText = nullptr;
};

}
