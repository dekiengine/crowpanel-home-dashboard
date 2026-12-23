#pragma once

// The screens of the setup, one on top of the other: each a list, a message,
// the icons, the rooms' pictures or the keyboard. It draws the one on top and
// takes the taps on it; what is on each comes from the classes of the setup
// that push them (SetupPage and the screens it is made of).

#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/TypeBox.h"
#include "ha/RoomPicture.h"
#include "setup/SetupList.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Home
{

class TouchFeedback;

// One of the two buttons at the top right.
struct SetupAction
{
    std::string text{};
    std::function<void()> run{};
};

struct SetupTyping
{
    std::string placeholder{};
    std::string text{};
    bool secret = false;
    // Names start with a capital; addresses and codes with the numbers
    bool capital = false;
    bool numbers = false;
    // Nothing typed is an answer too
    bool mayBeEmpty = false;
    // How many characters at most; 0 for what suits the kind
    int most = 0;
    std::string next = "Next";
    std::function<void(const std::string&)> done{};
    // What to say under the box for what is typed so far, at every letter;
    // none for the screen's own note
    std::function<std::string(const std::string&)> says{};
};

// A field over a list to search it: a tap opens the keyboard.
struct SetupSearch
{
    // What is searched for now; empty for all
    std::string text{};
    // Shown while it is empty
    std::string hint{};
    std::function<void()> open{};
    std::function<void()> clear{};
};

// What a screen shows. Only one of the list, the message, the icons and the
// keyboard is there.
struct SetupView
{
    enum class Kind : uint8_t
    {
        List,
        Message,
        Icons,
        // Those of the rooms
        RoomPictures,
        Pictures,
        Typing,
        // The large numbers
        Pad,
        // The QR code a phone signs in with
        Phone,
    };
    Kind kind = Kind::List;
    std::string title{};
    std::function<std::string()> note{};
    // The note says what went wrong
    bool warns = false;
    // An arrow back on the first screen too, where there is nothing to keep
    bool leaves = false;
    // The first is the main one
    std::array<SetupAction, 2> actions{};
    // "Done" is among them
    bool closes = false;
    // In place of the actions
    std::optional<SetupSearch> search{};
    int count = 0;
    SetupList::ReadRow row{};
    SetupList::Tapped tap{};
    SetupTyping typing{};
    // The icons, or the rooms' pictures: the one picked now, and what to do
    // with another
    std::string icon{};
    std::function<void(const std::string&)> pickIcon{};
};

// A row of a short screen, and what a tap on it does.
struct SetupLine
{
    SetupRow row;
    std::function<void(RowTap)> tap{};
    // It wants a second tap, and says so with this
    std::string sure{};
};

// "3 lights"
std::string Counted(size_t n, std::string_view one, std::string_view many);

// One step up or down the list, as the arrows of a row say.
template <typename T>
void MoveBy(std::vector<T>& items, size_t at, RowTap where)
{
    if (where == RowTap::Up && at > 0)
    {
        std::swap(items[at], items[at - 1]);
    }
    else if (where == RowTap::Down && at + 1 < items.size())
    {
        std::swap(items[at], items[at + 1]);
    }
}

class SetupScreens
{
public:
    using Fill = std::function<void(SetupView&)>;

    // What the rest of the setup does when the screens ask.
    struct Hooks
    {
        // The arrow back on the first screen
        std::function<void()> close;
        // Keep what was changed, and close
        std::function<void()> save;
        // Whether a home is set up: its lists have "Done" at the top
        std::function<bool()> configured;
        // The buttons at the top right of a list, before it shows
        std::function<void(SetupView&)> dress;
        // A screen of this kind shows now, or none of it (the setup's own parts)
        std::function<void(SetupView::Kind)> shows;
        // A screen went: what it waited for goes with it
        std::function<void()> popped;
        // Somebody typed
        std::function<void()> typed;
    };

    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, Hooks hooks);

    void Push(Fill fill);
    // This one, and none under it
    void Restart(Fill fill);
    void Pop();
    // Back until that many screens are left.
    void PopTo(size_t screens);
    // This screen in the place of the one on top
    void Swap(Fill fill);
    // Builds the screen on top again, from the setup as it is now
    void Redraw();
    // The same, from the top of its list
    void RedrawFromTop();
    // None at all
    void Clear();

    size_t Depth() const { return m_Steps.size(); }
    bool AtFirst() const { return m_Steps.size() == 1; }
    // Somebody tapped one thing and is through with it: back, or away
    void Leave();
    // Back to so many screens; 0 for away
    void LeaveTo(size_t screens);
    const SetupView& Shown() const { return m_View; }

    // What went wrong last, for the screen it is about: it goes with that
    // screen
    std::string& Trouble() { return m_Trouble; }

    // A short list, of these lines.
    void LinesOf(SetupView& view, std::vector<SetupLine> lines);
    // The keyboard. What `typing` does with the text moves on from it
    void Type(std::string title, std::string note, SetupTyping typing);
    // What is in the box of the keyboard now, without blanks around it
    std::string Typed() const;
    // A question over the screen, before something that can't be undone:
    // `yes` is what the button for it says, and `run` what it does
    void Confirm(const std::string& title, const std::string& text, const std::string& yes, std::function<void()> run);
    // A message, while the link does something
    void Wait(std::string title, std::string note);
    // One of a few, by place in the list
    void Choose(std::string title, std::vector<std::string> names, size_t now, std::function<void(size_t)> picked);
    // The rows as they are now, and the note over them
    void Refresh();
    void RefreshNote();

    // Each frame while it is open.
    void Update(float seconds);

private:
    void Render();
    void TakeTyped();
    void EndConfirm();

    struct Step
    {
        Fill fill;
        float offset = 0.0f;
    };

    Hooks m_Hooks;
    SetupList m_List;
    std::vector<Step> m_Steps;
    SetupView m_View;
    std::string m_Trouble;
    // The row that wants its second tap, and for how long
    int m_Sure = -1;
    float m_SureFor = 0.0f;

    Deki2D::TextComponent* m_Title = nullptr;
    // How far the title is from the edge, beside the arrow back
    float m_TitleX = 0.0f;
    Deki2D::TextComponent* m_Note = nullptr;
    std::array<Deki2D::TextComponent*, 2> m_ActionTexts{};
    Deki::Object* m_Back = nullptr;
    Deki::Object* m_Search = nullptr;
    Deki::Object* m_SearchClear = nullptr;
    Deki2D::TextComponent* m_SearchText = nullptr;
    Deki::Object* m_ListPart = nullptr;
    Deki::Object* m_MessagePart = nullptr;
    Deki::Object* m_IconPart = nullptr;
    Deki::Object* m_TypingPart = nullptr;
    TypeBox m_Typed;
    Deki::Object* m_Ask = nullptr;
    Deki2D::TextComponent* m_AskTitle = nullptr;
    Deki2D::TextComponent* m_AskText = nullptr;
    Deki2D::TextComponent* m_AskYes = nullptr;
    std::function<void()> m_AskRun;
    Deki::Object* m_ShowSecret = nullptr;
    Deki2D::TextComponent* m_ShowText = nullptr;
    Deki2D::TextComponent* m_NextText = nullptr;
    std::array<Deki2D::ShapeComponent*, IconArt::kToPick> m_Icons{};
    // First the one by its name, then none
    Deki::Object* m_RoomPicturePart = nullptr;
    std::array<Deki2D::ShapeComponent*, kRoomPictures.size() + 2> m_RoomPictures{};
};

}
