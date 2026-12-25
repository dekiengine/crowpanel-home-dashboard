#include "common/Compact.h"

#include "setup/ItemScreen.h"

#include "ha/Lists.h"

#include <algorithm>
#include <utility>

namespace Home
{

namespace
{
constexpr int kMostTyped = 80;
constexpr const char* kNotConnected = "Home Assistant is not connected. Try again in a moment.";
}

void ItemScreen::Start(std::string list, std::string name)
{
    Forget();
    m_List = std::move(list);
    m_Name = std::move(name);
    m_Screens.Push([this](SetupView& view) { Show(view); });
}

void ItemScreen::Forget()
{
    m_List.clear();
    m_Item.clear();
    m_Again.clear();
    m_There = false;
    m_Tag = 0;
}

void ItemScreen::Show(SetupView& view)
{
    view.kind = SetupView::Kind::Typing;
    view.title = "Add to " + m_Name;
    view.leaves = true;
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : m_Item.empty()             ? std::string("It is added in Home Assistant too")
               : m_There                    ? "Added: " + m_Item
                                            : "Adding: " + m_Item;
    };
    view.actions[0] = { .text = "Done", .run = [this] { Done(); } };
    view.typing = { .placeholder = "What to add",
                    .text = m_Again,
                    .capital = true,
                    .most = kMostTyped,
                    .next = "Add",
                    .done = [this](const std::string& text) { Add(text); } };
}

void ItemScreen::Add(const std::string& text)
{
    // Below 0: the locks count theirs up from there (LiveLocks)
    ServiceCall call = AddItem(m_List, text);
    call.tag = --m_LastTag;
    m_Item = text;
    m_There = false;
    m_Again.clear();
    m_Tag = call.tag;
    if (!m_Link->Call(std::move(call)))
    {
        m_Tag = 0;
        m_Again = text;
        m_Screens.Trouble() = kNotConnected;
    }
    m_Screens.Redraw();
}

// With what is still in the box: nobody types something for nothing.
void ItemScreen::Done()
{
    // No tag: the line at the top says so when Home Assistant would not
    if (const std::string text = m_Screens.Typed(); !text.empty() && !m_Link->Call(AddItem(m_List, text)))
    {
        m_Again = text;
        m_Screens.Trouble() = kNotConnected;
        m_Screens.Redraw();
        return;
    }
    m_Close();
}

void ItemScreen::Take(const std::vector<CallAnswer>& answers)
{
    const auto answer = std::ranges::find(answers, m_Tag, &CallAnswer::tag);
    if (m_Tag == 0 || answer == answers.end())
    {
        return;
    }
    m_Tag = 0;
    m_There = answer->done;
    if (!answer->done)
    {
        // Somebody may be typing the next one: the box stays as it is
        m_Screens.Trouble() = "Home Assistant did not add: " + m_Item;
    }
    m_Screens.RefreshNote();
}

}
