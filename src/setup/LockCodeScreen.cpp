#include "common/Compact.h"

#include "setup/LockCodeScreen.h"

#include "common/Style.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// Nobody is there any more
constexpr float kLeaveSeconds = 45.0f;
// The keys as the scene counts them: 0 to 9 are the numbers
constexpr int kDelete = 10;
constexpr int kKeys = 12;

void Wipe(std::string& code)
{
    std::ranges::fill(code, '\0');
    code.clear();
}
}

void LockCodeScreen::Start(LiveLocks::Pad::Ask ask)
{
    m_Ask = std::move(ask);
    m_Sent = false;
    m_Idle = 0.0f;
    m_Screens.Restart([this](SetupView& view) { ShowCode(view); });
}

void LockCodeScreen::Shows(SetupView::Kind kind)
{
    SetShown(m_PadPart, kind == SetupView::Kind::Pad);
    if (kind == SetupView::Kind::Pad)
    {
        PutDots();
    }
}

void LockCodeScreen::Wire(const Parts& parts, std::function<void()> close)
{
    m_Close = std::move(close);
    m_PadPart = parts.Find("Setup pad");
    for (int key = 0; key < kKeys; ++key)
    {
        parts.Button(std::format("Setup pad {}", key), [this, key] { PadKey(key); });
    }
    for (size_t i = 0; i < m_Dots.size(); ++i)
    {
        m_Dots[i] = parts.Get<Deki2D::ShapeComponent>(std::format("Setup pad dot {}", i));
    }
}

void LockCodeScreen::ShowCode(SetupView& view)
{
    view.kind = m_Ask->digits ? SetupView::Kind::Pad : SetupView::Kind::Typing;
    view.title = m_Ask->title;
    view.leaves = true;
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this]
    {
        return m_Sent ? "One moment..." : m_Screens.Trouble().empty() ? "Type its code" : m_Screens.Trouble();
    };
    view.typing = {
        .placeholder = "Code", .secret = true, .next = "OK", .done = [this](const std::string& code) { SendCode(code); }
    };
}

void LockCodeScreen::PadKey(int key)
{
    if (!m_Ask || m_Sent)
    {
        return;
    }
    m_Idle = 0.0f;
    if (key < kDelete)
    {
        if (m_Code.size() < m_Dots.size())
        {
            m_Code.push_back(static_cast<char>('0' + key));
        }
    }
    else if (key == kDelete)
    {
        if (!m_Code.empty())
        {
            m_Code.pop_back();
        }
    }
    else if (!m_Code.empty())
    {
        std::string code = std::exchange(m_Code, {});
        SendCode(code);
        Wipe(code);
        return;
    }
    PutDots();
}

// As many dots as there are numbers, about the middle
void LockCodeScreen::PutDots()
{
    constexpr float kApart = 24.0f;
    for (size_t i = 0; i < m_Dots.size(); ++i)
    {
        Deki::Object* dot = ObjectOf(m_Dots[i]);
        SetShown(dot, i < m_Code.size());
        if (dot)
        {
            const float at = static_cast<float>(i) - (static_cast<float>(m_Code.size()) - 1.0f) * 0.5f;
            dot->SetLocalPosition(at * kApart * OnePixel(), dot->GetY());
        }
    }
}

void LockCodeScreen::SendCode(const std::string& code)
{
    if (!m_Ask || m_Sent)
    {
        return;
    }
    m_Sent = true;
    m_Idle = 0.0f;
    m_Screens.Trouble().clear();
    m_Screens.Redraw();
    // Last: it can be refused at once
    m_Ask->typed(code);
}

void LockCodeScreen::Wrong(std::string_view why)
{
    if (m_Ask)
    {
        m_Sent = false;
        m_Idle = 0.0f;
        m_Screens.Trouble() = why;
        m_Screens.Redraw();
    }
}

void LockCodeScreen::Right()
{
    if (m_Ask)
    {
        m_Close();
    }
}

void LockCodeScreen::Update(float seconds)
{
    m_Idle += seconds;
    if (m_Idle >= kLeaveSeconds)
    {
        m_Close();
    }
}

void LockCodeScreen::Forget()
{
    Wipe(m_Code);
    m_Sent = false;
    if (const auto ask = std::exchange(m_Ask, std::nullopt))
    {
        ask->left();
    }
}

}
