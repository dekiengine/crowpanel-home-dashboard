#pragma once

// The menu down the left side, with a page on each button. It stays put while
// the pages change, and scrolls when there are more buttons than fit. While
// the panel is changed each button has a pencil, for that page's settings,
// they rock a little, and the last button adds a page.

#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/HomeSetup.h"

#include <functional>
#include <vector>

namespace Deki2D
{
class ClipComponent;
class ScrollComponent;
}

namespace Home
{

class TouchFeedback;

class Rail
{
public:
    struct Events
    {
        // The page, as it comes in the menu
        std::function<void(int page)> picked;
        // Its pencil, while the panel is changed
        std::function<void(int page)> edit;
        // The button after the pages, while the panel is changed
        std::function<void()> add;
    };

    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, const std::vector<MenuPage>& menu,
              Events events);
    // Another menu, at the page shown
    void SetMenu(const std::vector<MenuPage>& menu, int page);
    void Show(int page);
    void ShowEdit(bool edit);
    void Update(float seconds);

private:
    // The scroll makes a few buttons and uses them over and over
    struct Slot
    {
        Deki::Object* self = nullptr;
        Deki::Object* body = nullptr;
        Deki::Object* face = nullptr;
        Deki::Object* pencil = nullptr;
        Deki2D::ShapeComponent* shape = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* name = nullptr;
        DekiInput::InputCollider* hit = nullptr;
        DekiInput::InputCollider* pencilHit = nullptr;
        // Of the menu; its size for the button that adds a page; -1 for none
        int item = -1;
    };

    Slot& SlotOf(Deki::Object* self);
    void Fill(Slot& slot);
    void Tapped(size_t slot, bool pencil);
    int Count() const;
    bool CanAdd() const;

    const IconArt* m_Art = nullptr;
    TouchFeedback* m_Touch = nullptr;
    Events m_Events;
    std::vector<MenuPage> m_Menu;
    std::vector<Slot> m_Slots;
    Deki2D::ScrollComponent* m_Scroll = nullptr;
    Deki2D::ClipComponent* m_Clip = nullptr;
    int m_Page = 0;
    // The icon of the page just picked grows a little and back, once:
    // the one that does, and for how long it has
    Deki::Object* m_Popped = nullptr;
    float m_Pop = 0.0f;
    // Its own size, to come back to
    float m_PopSize = 1.0f;
    bool m_Edit = false;
};

}
