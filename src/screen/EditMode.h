#pragma once

// Changing the panel where it is: a tap on "Edit" at the top puts a pencil on
// everything that can be changed, and a tap there opens the settings of that
// one thing. The tiles, the menu and the scene buttons show their own pencils;
// this has the line at the top, a cover over each card, which says what there
// is to change on it, and the guide to all of it: shown the first time, and
// again from "Help".

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Cards.h"

#include <array>
#include <functional>
#include <string>

namespace Home
{

class EditMode
{
public:
    struct Events
    {
        std::function<void(bool on)> set;
        // Something new, and the list of all there is
        std::function<void()> add;
        std::function<void()> all;
        // The room they are in
        std::function<void()> room;
        std::function<void(Card card)> card;
        // The guide was read: it does not open by itself again
        std::function<void()> guided;
    };

    // `setup`: which cards there are. `guided`: the guide was read before.
    void Wire(const Parts& parts, const HomeSetup& setup, bool guided, Events events);
    // `guide`: how it works shows by itself, the first time
    void Set(bool on, bool guide = true);
    // How it works lies over the page
    bool Guiding() const { return m_On && m_GuideOpen; }
    bool On() const { return m_On; }
    // For the buttons that do nothing meanwhile (Parts)
    const bool* Flag() const { return &m_On; }

    // The picked room's cover, over the place of its card.
    void ShowRoom(bool show, const std::string& name);
    // Something to say about the button, to somebody new here.
    void ShowTip() { m_TipFor = kTipSeconds; }
    // `free`: no page is over the home.
    void Update(float seconds, bool free);

private:
    static constexpr float kTipSeconds = 20.0f;

    void ShowGuide(bool show);

    Events m_Events;
    bool m_On = false;
    bool m_Guided = false;
    bool m_GuideOpen = false;
    Deki::Object* m_Guide = nullptr;
    float m_TipFor = 0.0f;
    Deki::Object* m_Chip = nullptr;
    Deki::Object* m_Header = nullptr;
    Deki::Object* m_Bar = nullptr;
    Deki::Object* m_Tip = nullptr;
    Deki::Object* m_RoomCover = nullptr;
    // Nothing for a card that is not there
    std::array<Deki::Object*, kAllCards.size()> m_Covers{};
    // The round pencils on the covers, and on the room's
    std::array<Deki::Object*, kAllCards.size()> m_Dots{};
    Deki::Object* m_RoomDot = nullptr;
    Deki2D::TextComponent* m_RoomName = nullptr;
};

}
