#pragma once

// The code of a lock or an alarm: typed on large numbers, or on the keyboard
// when there can be letters in it. It is shown as dots, sent once, and kept
// nowhere.

#include "common/Parts.h"
#include "live/LiveLocks.h"
#include "setup/SetupScreens.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

class LockCodeScreen
{
public:
    explicit LockCodeScreen(SetupScreens& screens)
        : m_Screens(screens)
    {
    }

    // `close`: nobody types it, or it was right.
    void Wire(const Parts& parts, std::function<void()> close);

    // Asks for it, on the only screen.
    void Start(LiveLocks::Pad::Ask ask);
    bool Asking() const { return m_Ask.has_value(); }
    void Wrong(std::string_view why);
    void Right();
    // Each frame while it asks.
    void Update(float seconds);
    // Nobody waits for it any more; whoever asked hears so.
    void Forget();
    // A screen of this kind shows now.
    void Shows(SetupView::Kind kind);
    // Somebody typed.
    void Touched() { m_Idle = 0.0f; }

private:
    void ShowCode(SetupView& view);
    void PadKey(int key);
    void PutDots();
    void SendCode(const std::string& code);

    SetupScreens& m_Screens;
    std::function<void()> m_Close;
    std::optional<LiveLocks::Pad::Ask> m_Ask;
    // As typed on the large numbers so far
    std::string m_Code;
    // Sent, and not answered yet
    bool m_Sent = false;
    // Seconds since somebody typed
    float m_Idle = 0.0f;
    Deki::Object* m_PadPart = nullptr;
    static constexpr size_t kMostCode = 12;
    std::array<Deki2D::ShapeComponent*, kMostCode> m_Dots{};
};

}
