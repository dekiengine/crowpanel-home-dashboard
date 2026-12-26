#include "live/LiveLists.h"

#include "ha/Thing.h"
#include "ha/Words.h"

#include <utility>

namespace Home
{

namespace
{
// Then it says it does not answer
constexpr float kWaitSeconds = 12.0f;
}

void LiveLists::Show(const std::string& entity, ListKind kind, bool adds, bool removes)
{
    if (kind == ListKind::None)
    {
        if (m_Kind != ListKind::None)
        {
            m_Kind = ListKind::None;
            m_Entity.clear();
            m_Link->Look(m_Which, std::nullopt);
        }
        return;
    }
    if (entity == m_Entity && kind == m_Kind)
    {
        if (std::exchange(m_Removes, removes) != removes)
        {
            MakeRows();
        }
        return;
    }
    m_Entity = entity;
    m_Kind = kind;
    m_Adds = adds;
    m_Removes = removes;
    m_Path.clear();
    Ask();
}

void LiveLists::Ask()
{
    ListAsk ask{ .kind = m_Kind, .entity = m_Entity, .serial = ++m_Serial };
    if (!m_Path.empty())
    {
        ask.contentId = m_Path.back().id;
        ask.contentType = m_Path.back().type;
    }
    m_Link->Look(m_Which, std::move(ask));
    m_Items.clear();
    m_Said.clear();
    m_Waiting = true;
    m_Waited = 0.0f;
    m_Failed = false;
    MakeRows();
}

void LiveLists::Take(const HomeLink::News& news)
{
    for (const ListAnswer& answer : news.lists)
    {
        if (answer.serial != m_Serial || m_Kind == ListKind::None)
        {
            continue;
        }
        m_Waiting = false;
        m_Failed = answer.failed;
        m_Items = m_Said = answer.items;
        if (!m_Path.empty() && !answer.title.empty())
        {
            m_Path.back().title = answer.title;
        }
        MakeRows();
    }
}

void LiveLists::Update(float seconds)
{
    if (!m_Waiting)
    {
        return;
    }
    m_Waited += seconds;
    if (m_Waited >= kWaitSeconds)
    {
        m_Waiting = false;
        m_Failed = true;
        MakeRows();
    }
}

void LiveLists::LetGo()
{
    if (m_Kind != ListKind::None)
    {
        m_Items = m_Said;
        MakeRows();
    }
}

void LiveLists::MakeRows()
{
    m_Rows.clear();
    // Music: the way back up first
    const bool back = m_Kind == ListKind::Music && !m_Path.empty();
    if (back)
    {
        const std::string up = m_Path.size() > 1 ? Drawable(m_Path[m_Path.size() - 2].title) : std::string();
        m_Rows.push_back({ .text = "Back", .side = up.empty() ? std::string("All music") : up });
    }
    if (m_Adds && !m_Waiting && !m_Failed)
    {
        m_Rows.push_back({ .text = "Add to the list",
                           .side = m_Items.empty() ? std::string("Empty") : std::string(),
                           .adds = true });
    }
    for (const ListItem& item : m_Items)
    {
        Row row{ .text = Drawable(item.text), .marked = item.done, .opens = item.opens, .removes = m_Removes };
        if (!item.when.empty())
        {
            row.side = ShortWhen(item.when, item.allDay);
        }
        m_Rows.push_back(std::move(row));
    }
    m_Note = m_Waiting              ? "One moment..."
             : m_Failed             ? "Home Assistant did not give it"
             : !m_Items.empty()     ? ""
             : m_Kind == ListKind::Events ? "Nothing in the next four weeks"
             : m_Kind == ListKind::Items  ? "Nothing on the list"
                                          : "Nothing to play here";
}

bool LiveLists::AddsAt(int row) const
{
    return row >= 0 && row < static_cast<int>(m_Rows.size()) && m_Rows[static_cast<size_t>(row)].adds;
}

int LiveLists::ItemOf(int row) const
{
    // The one to add, or the way back up, comes first
    const auto first = static_cast<int>(m_Rows.size() - m_Items.size());
    return row >= first && row < static_cast<int>(m_Rows.size()) ? row - first : -1;
}

void LiveLists::Remove(int row)
{
    const int at = ItemOf(row);
    if (at < 0 || m_Kind != ListKind::Items || !m_Removes)
    {
        return;
    }
    // Gone at once; the list comes back as Home Assistant has it
    m_Link->Call(RemoveItem(m_Entity, m_Items[static_cast<size_t>(at)]));
    m_Items.erase(m_Items.begin() + at);
    MakeRows();
}

void LiveLists::Tap(int row)
{
    if (m_Kind == ListKind::Music && !m_Path.empty() && row == 0)
    {
        m_Path.pop_back();
        Ask();
        return;
    }
    const int at = ItemOf(row);
    if (at < 0)
    {
        return;
    }
    ListItem& item = m_Items[static_cast<size_t>(at)];
    if (m_Kind == ListKind::Items)
    {
        // Shown at once; the list comes back as Home Assistant has it
        item.done = !item.done;
        m_Link->Call(TickItem(m_Entity, item, item.done));
        MakeRows();
    }
    else if (m_Kind == ListKind::Music)
    {
        if (item.opens)
        {
            m_Path.push_back({ .id = item.id, .type = item.type, .title = item.text });
            Ask();
        }
        else if (item.plays)
        {
            m_Link->Call(PlayMusic(m_Entity, item));
        }
    }
}
}
