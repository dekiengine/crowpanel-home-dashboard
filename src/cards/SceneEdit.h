#pragma once

// Changing a scene button on the panel itself: hold it, pick what it sets,
// and keep the home as it is now. It covers the picked room's two cards.

#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Kept.h"

#include <array>
#include <functional>
#include <string>

namespace Deki2D
{
class KeyboardComponent;
class TextareaComponent;
}

namespace Home
{

class SceneEdit
{
public:
    // How many devices of each part there are to keep, and how many are on.
    struct Count
    {
        int all = 0;
        int on = 0;
    };
    using Counts = std::array<Count, kParts>;
    using Chosen = std::array<bool, kParts>;

    struct Events
    {
        // The home as it is now, on the button
        std::function<void(int button, const std::string& name, const Chosen& parts)> keep;
        std::function<void(int button, const std::string& name)> rename;
        std::function<void(int button)> empty;
        std::function<Counts()> count;
        // It covers the room's cards, or no longer does
        std::function<void(bool open)> opened;
    };

    void Wire(const Parts& parts, Events events);

    // `scene`: what is on the button, with no name when it is a new one.
    void Open(int button, const ScenePlan& scene);
    void Close();
    bool IsOpen() const { return m_Open; }
    // While it is open: what there is to keep changes as the home does.
    void Update(float seconds);

private:
    struct Row
    {
        Deki::Object* self = nullptr;
        Deki2D::TextComponent* state = nullptr;
        Deki2D::ShapeComponent* track = nullptr;
        Deki2D::ShapeComponent* knob = nullptr;
    };

    void Show();
    void ShowNaming(bool naming);
    void TakeName();

    Events m_Events;
    bool m_Open = false;
    bool m_Naming = false;
    // Typing a new name: its first letter alone is a capital
    bool m_FirstLetter = false;
    int m_Button = 0;
    // It is on the button already
    bool m_Known = false;
    // A scene of Home Assistant's own, until it is kept anew
    bool m_Theirs = false;
    std::string m_Name;
    Chosen m_Chosen{};
    float m_CountIn = 0.0f;
    // "Empty" asks for a second tap
    float m_Sure = 0.0f;

    Deki::Object* m_Card = nullptr;
    Deki::Object* m_Main = nullptr;
    Deki::Object* m_Typing = nullptr;
    Deki::Object* m_Empty = nullptr;
    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Note = nullptr;
    Deki2D::TextComponent* m_EmptyText = nullptr;
    Deki2D::TextareaComponent* m_Text = nullptr;
    Deki2D::KeyboardComponent* m_Keys = nullptr;
    std::array<Row, kParts> m_Rows{};
};

}
