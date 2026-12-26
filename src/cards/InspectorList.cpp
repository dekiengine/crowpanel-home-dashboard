#include "cards/InspectorList.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// In pixels, on the screen the scene is laid out for (gen_scene.py): a row,
// the step to the next, and what turns the pages
constexpr float kRowStep = 50.0f;
constexpr float kPagerTall = 40.0f;
}

void InspectorList::Wire(const Parts& parts, const IconArt& art, std::function<void(int at)> tapped,
                         std::function<void(int at)> removed)
{
    m_Art = &art;
    m_Tapped = std::move(tapped);
    m_Removed = std::move(removed);
    m_Part = parts.Find("Insp list");
    for (int i = 0; i < kRows; ++i)
    {
        const std::string name = std::format("Insp row {}", i);
        parts.HomeButton(name,
                     [this, i]
                     {
                         if (const int at = m_First + i; at < static_cast<int>(m_Shown.size()))
                         {
                             m_Tapped(at);
                         }
                     });
        parts.HomeButton(name + " remove",
                         [this, i]
                         {
                             if (const int at = m_First + i;
                                 at < static_cast<int>(m_Shown.size()) && m_Shown[at].removes)
                             {
                                 m_Removed(at);
                             }
                         });
        Deki::Object* o = parts.Find(name);
        Deki::Object* icon = o ? o->FindChildByName(name + " icon") : nullptr;
        Deki::Object* text = o ? o->FindChildByName(name + " text") : nullptr;
        m_Slots[i] = { .shape = parts.Get<Deki2D::ShapeComponent>(name),
                       .icon = icon ? icon->GetComponent<Deki2D::SpriteComponent>() : nullptr,
                       .text = text ? text->GetComponent<Deki2D::TextComponent>() : nullptr,
                       .side = parts.Get<Deki2D::TextComponent>(name + " side"),
                       .remove = parts.Find(name + " remove") };
    }
    m_Pager = parts.Find("Insp pager");
    m_Page = parts.Get<Deki2D::TextComponent>("Insp page");
    m_NoteText = parts.Get<Deki2D::TextComponent>("Insp list note");
    parts.Button("Insp page back",
                 [this]
                 {
                     m_First = std::max(0, m_First - std::max(m_Fit, 1));
                     Draw();
                 });
    parts.Button("Insp page next",
                 [this]
                 {
                     if (m_First + m_Fit < static_cast<int>(m_Shown.size()))
                     {
                         m_First += m_Fit;
                         Draw();
                     }
                 });
}

void InspectorList::Show(std::vector<Row> rows, std::string note, bool items, bool away)
{
    m_Shown = std::move(rows);
    m_Note = std::move(note);
    m_Items = items;
    m_Away = away;
    Draw();
}

void InspectorList::Share(const Slot& slot, const Row& row)
{
    if (!slot.shape || !slot.text || !slot.side || !slot.icon)
    {
        return;
    }
    const float px = OnePixel();
    const float left = -slot.shape->width * 0.5f + 14.0f * px;
    float right = slot.shape->width * 0.5f - (row.removes ? 46.0f : 8.0f) * px;
    if (row.marked || row.opens || row.adds)
    {
        slot.icon->GetOwner()->SetLocalPosition(WholePixels(right - 12.0f * px), 0.0f);
        right -= 28.0f * px;
    }
    if (!row.side.empty())
    {
        const float from = right - 92.0f * px;
        slot.side->width = right - from;
        slot.side->GetOwner()->SetLocalPosition(WholePixels((from + right) * 0.5f), 0.0f);
        right = from - 4.0f * px;
    }
    slot.text->width = right - left;
    slot.text->GetOwner()->SetLocalPosition(WholePixels((left + right) * 0.5f), 0.0f);
}

void InspectorList::Draw()
{
    if (!m_Part || !m_Part->IsActive())
    {
        return;
    }
    const int count = static_cast<int>(m_Shown.size());
    const float tall = m_Tall;
    const int all = std::clamp(static_cast<int>((tall + kRowStep - kLeastTall) / kRowStep), 1, kRows);
    const bool pages = count > all;
    m_Fit = std::min(
        kRows, pages ? std::max(1, static_cast<int>((tall - kPagerTall + kRowStep - kLeastTall) / kRowStep)) : all);
    // On the page of the one picked, the first time
    if (m_First >= count)
    {
        m_First = 0;
    }
    m_First = m_First / m_Fit * m_Fit;
    const float px = OnePixel();
    for (int i = 0; i < kRows; ++i)
    {
        const Slot& slot = m_Slots[i];
        const int at = m_First + i;
        const bool shown = i < m_Fit && at < count;
        SetShown(ObjectOf(slot.shape), shown);
        if (!shown || !slot.shape)
        {
            continue;
        }
        const Row& row = m_Shown[at];
        slot.shape->GetOwner()->SetLocalPosition(
            0.0f, WholePixels((tall * 0.5f - kLeastTall * 0.5f - kRowStep * static_cast<float>(i)) * px));
        const Deki::Color face = row.marked && !m_Items ? kPicked : kChip;
        slot.shape->color = face;
        SetShown(slot.remove, row.removes && !m_Away);
        Share(slot, row);
        SetTextFit(slot.text, row.text);
        if (slot.text)
        {
            slot.text->SetColor(m_Away ? kDim : row.marked && m_Items ? kDim : kText);
        }
        if (slot.icon)
        {
            slot.icon->tintColor = m_Away ? kDim : kAccent;
        }
        SetText(slot.side, row.side);
        SetShown(ObjectOf(slot.icon), row.marked || row.opens || row.adds);
        m_Art->Put(slot.icon, row.adds ? "plus" : row.marked ? "check" : "forward");
    }
    SetShown(m_Pager, pages);
    if (m_Pager)
    {
        m_Pager->SetLocalPosition(0.0f, WholePixels((kPagerTall * 0.5f - tall * 0.5f) * px));
        SetText(m_Page, std::format("{} of {}", m_First / m_Fit + 1, (count + m_Fit - 1) / m_Fit));
    }
    SetShown(ObjectOf(m_NoteText), count == 0);
    SetText(m_NoteText, m_Away ? std::string_view("Can't reach your home right now") : std::string_view(m_Note));
}

}
