#include "screen/WarningPage.h"

#include "FocusSystem.h"
#include "ha/Words.h"

#include <string>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
constexpr std::array<std::string_view, 3> kIcons{ "drop", "flame", "cloud" };
constexpr float kPulseSeconds = 1.8f;
// How much wider than the icon's disc the ring gets
constexpr float kRingGrows = 0.6f;
const Deki::Color kAlarmBack(58, 14, 20);
const Deki::Color kOverBack(28, 33, 44);
const Deki::Color kOver(174, 185, 203);

std::string WhereOf(const Warning& one)
{
    return Drawable(one.room.empty() ? one.name : one.room);
}
}  // namespace

WarningPage::~WarningPage()
{
    // The screen can start anew under it
    Show(false);
}

void WarningPage::Wire(const Parts& parts, std::function<void()> seen)
{
    m_Page = parts.Find("Warning page");
    m_Back = parts.Get<Deki2D::ShapeComponent>("Warning back");
    m_Dot = parts.Get<Deki2D::ShapeComponent>("Warning dot");
    m_Ring = parts.Get<Deki2D::ShapeComponent>("Warning ring");
    m_RingSize = m_Ring ? m_Ring->width : 0.0f;
    for (size_t i = 0; i < kIcons.size(); ++i)
    {
        m_Icons[i] = parts.Find("Warning " + std::string(kIcons[i]));
    }
    m_What = parts.Get<Deki2D::TextComponent>("Warning what");
    m_Where = parts.Get<Deki2D::TextComponent>("Warning where");
    m_Since = parts.Get<Deki2D::TextComponent>("Warning since");
    m_Advice = parts.Get<Deki2D::TextComponent>("Warning advice");
    m_More = parts.Get<Deki2D::TextComponent>("Warning more");
    parts.Button("Warning seen", std::move(seen));
}

void WarningPage::Show(bool shown)
{
    if (shown != m_Open)
    {
        m_Open = shown;
        SetShown(m_Page, shown);
        // Nothing under it takes a touch
        shown ? Deki2D::FocusSystem::PushScope(m_Page, nullptr) : Deki2D::FocusSystem::PopScope(m_Page);
    }
}

void WarningPage::Update(float seconds, const std::vector<Warning>& warnings)
{
    if (!m_Page)
    {
        return;
    }
    if (warnings != m_Shown)
    {
        m_Shown = warnings;
        if (!warnings.empty())
        {
            Tell(warnings);
        }
        Show(!warnings.empty());
    }
    if (!m_Open || !m_Ring)
    {
        return;
    }
    const bool on = m_Shown.front().on;
    m_Pulse += seconds / kPulseSeconds;
    if (m_Pulse >= 1.0f)
    {
        m_Pulse = 0.0f;
    }
    m_Ring->width = m_Ring->height = WholePixels(m_RingSize * (1.0f + kRingGrows * EaseOut(m_Pulse)));
    m_Ring->color = WithAlpha(kRed, on ? 0.7f * (1.0f - m_Pulse) : 0.0f);
}

// The first one large, and the others in a line under it.
void WarningPage::Tell(const std::vector<Warning>& warnings)
{
    const Warning& first = warnings.front();
    for (size_t i = 0; i < kIcons.size(); ++i)
    {
        SetShown(m_Icons[i], kIcons[i] == DangerIcon(first.danger));
    }
    if (m_Back && m_Dot)
    {
        m_Back->color = first.on ? kAlarmBack : kOverBack;
        m_Dot->color = first.on ? kRed : kOver;
    }
    SetText(m_What, DangerWord(first.danger));
    SetTextFit(m_Where, WhereOf(first));
    // Its own name only where the line above has the room's
    std::string line = first.room.empty() ? std::string() : Drawable(first.name);
    if (!first.since.empty())
    {
        const std::string when = (first.on ? "since " : "at ") + first.since;
        line += line.empty() ? when : " · " + when;
    }
    SetTextFit(m_Since, line);
    SetText(m_Advice, first.on                        ? std::string(DangerAdvice(first.danger))
                      : first.danger == Danger::Water ? "It is dry again. Have a look all the same."
                                                      : "It is over now. Have a look all the same.");
    std::string more;
    for (size_t i = 1; i < warnings.size(); ++i)
    {
        more += (i == 1 ? "Also: " : ", ") + std::string(DangerWord(warnings[i].danger)) + " in " +
                WhereOf(warnings[i]) + (warnings[i].on ? "" : " (over)");
    }
    SetTextFit(m_More, more);
}

}  // namespace Home
