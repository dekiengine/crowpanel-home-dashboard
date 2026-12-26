#pragma once

// Changing the panel where it is: the menu or a tile held down puts a pencil on
// everything that can be changed, and a tap there opens the settings of that
// one thing. The tiles, the menu and the scene buttons show their own pencils;
// this has the line at the top, a cover over the card beside a room's tiles,
// and the guide to all of it: shown the first time, and again from the settings.

#include "common/Parts.h"
#include "common/Style.h"

#include <functional>
#include <string>

namespace Home
{

class EditMode
{
public:
    struct Events
    {
        // "Done"
        std::function<void()> done;
        // More on the page that shows
        std::function<void()> add;
        // The room they are in
        std::function<void()> room;
        // The guide was read: it does not open by itself again
        std::function<void()> guided;
        // The guide that was asked for (ReadGuide) is closed
        std::function<void()> read;
    };

    ~EditMode();
    // `guided`: the guide was read before.
    void Wire(const Parts& parts, bool guided, Events events);
    // `guide`: how it works shows by itself, the first time
    void Set(bool on, bool guide = true);
    // How it works, to read while nothing is being changed
    void ReadGuide();
    // It lies over the page
    bool Guiding() const { return m_GuideOpen; }
    bool On() const { return m_On; }

    // What there is to do on the page that shows. `fills`: somebody chooses
    // what is on it; the rooms follow the home by themselves.
    void ShowPage(bool fills);
    // In place of that for as long as it says something: this lies over the
    // line at the top, which would.
    void Say(const std::string& says);
    // The picked room's cover, over the place of its card.
    void ShowRoom(bool show, const std::string& name);
    // How to get here, to somebody new.
    void ShowTip() { m_TipFor = kTipSeconds; }
    // `free`: no page is over the home. `header`: the page shown has the line
    // at the top.
    void Update(float seconds, bool free, bool header);

private:
    static constexpr float kTipSeconds = 20.0f;

    void ShowGuide(bool show);

    Events m_Events;
    bool m_On = false;
    bool m_Guided = false;
    bool m_GuideOpen = false;
    bool m_Reading = false;
    // On the screen now
    bool m_GuideShown = false;
    Deki::Object* m_Guide = nullptr;
    float m_TipFor = 0.0f;
    Deki::Object* m_Header = nullptr;
    Deki::Object* m_Bar = nullptr;
    Deki::Object* m_Tip = nullptr;
    Deki::Object* m_RoomCover = nullptr;
    Deki::Object* m_Add = nullptr;
    Deki2D::TextComponent* m_Hint = nullptr;
    bool m_Fills = false;
    std::string m_Says;
    // The round pencil on the room's cover
    Deki2D::TextComponent* m_RoomName = nullptr;
};

}
