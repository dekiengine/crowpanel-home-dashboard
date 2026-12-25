#include "common/Compact.h"

#include "setup/SetupList.h"

#include "ScrollComponent.h"
#include "common/Scrolling.h"
#include "ha/Words.h"
#include "screen/TouchFeedback.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
// In pixels from a row's middle (gen_scene.py): its right end, and how much
// each button there takes
constexpr float kRight = 472.0f;
constexpr float kButton = 52.0f;
constexpr float kNameLeft = -412.0f;
constexpr float kNameLeftNoIcon = -452.0f;
constexpr float kValueWidth = 300.0f;

constexpr std::array<std::string_view, 3> kButtons{ "Up", "Down", "Remove" };

void Place(Deki2D::TextComponent* text, float left, float right, float y)
{
    if (text)
    {
        const float px = OnePixel();
        text->width = (right - left) * px;
        text->GetOwner()->SetLocalPosition(WholePixels((left + right) * 0.5f * px), y * px);
    }
}
}

void SetupList::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch)
{
    m_Art = &art;
    m_Touch = &touch;
    m_Scroll = parts.Get<Deki2D::ScrollComponent>("Setup scroll");
    m_Clip = m_Scroll ? In<Deki2D::ClipComponent>(m_Scroll->GetOwner(), "Clip") : nullptr;
    if (m_Scroll)
    {
        m_Scroll->SetOnBindItem(
            [this](Deki::Object* self, int32_t row)
            {
                Slot& slot = SlotOf(self);
                slot.row = row;
                Fill(slot);
            });
    }
}

void SetupList::Show(int count, ReadRow read, Tapped tapped, float offset)
{
    m_Count = count;
    m_Read = std::move(read);
    m_Tapped = std::move(tapped);
    if (!m_Scroll)
    {
        return;
    }
    m_Scroll->EnsureChildObjects(m_Scroll->GetOwner());
    for (Slot& slot : m_Slots)
    {
        slot.row = -1;
    }
    m_Scroll->SetItemCount(count);
    m_Scroll->ScrollTo(offset, false);
    Refresh();
}

float SetupList::Offset() const
{
    return m_Scroll ? m_Scroll->GetScrollPosition() : 0.0f;
}

void SetupList::Refresh()
{
    for (Slot& slot : m_Slots)
    {
        Fill(slot);
    }
}

void SetupList::Update()
{
    if (!m_Clip)
    {
        return;
    }
    for (const Slot& slot : m_Slots)
    {
        if (slot.self && slot.body && slot.self->IsActive())
        {
            KeepSharp(slot.self, slot.body);
            for (DekiInput::InputCollider* hit : slot.hits)
            {
                CutHit(hit, *m_Clip);
            }
        }
    }
}

// The scroll makes a few rows and uses them over and over: each is looked
// through once.
SetupList::Slot& SetupList::SlotOf(Deki::Object* self)
{
    const auto known = std::ranges::find(m_Slots, self, &Slot::self);
    if (known != m_Slots.end())
    {
        return *known;
    }
    DressNew(self);
    const size_t at = m_Slots.size();
    Slot slot{ .self = self, .body = self->FindChildByName("Row body") };
    Deki::Object* face = slot.body ? slot.body->FindChildByName("Face") : nullptr;
    const auto wire = [this, at](Deki::Object* o, RowTap where)
    {
        auto* button = o ? o->GetComponent<Deki2D::ButtonComponent>() : nullptr;
        if (!button)
        {
            return;
        }
        button->AddOnClickCallback(
            [this, at, where]
            {
                const int row = m_Slots[at].row;
                if (m_Tapped && row >= 0 && row < m_Count)
                {
                    // A copy: the tap can put another list in its place
                    const Tapped tapped = m_Tapped;
                    tapped(row, where);
                }
            });
        m_Touch->AddPress(button, o->GetComponent<Deki2D::ShapeComponent>());
    };
    if (face)
    {
        slot.face = face->GetComponent<Deki2D::ShapeComponent>();
        slot.icon = In<Deki2D::SpriteComponent>(face, "Icon");
        slot.name = In<Deki2D::TextComponent>(face, "Name");
        slot.note = In<Deki2D::TextComponent>(face, "Note");
        slot.value = In<Deki2D::TextComponent>(face, "Value");
        slot.open = face->FindChildByName("Open");
        slot.tick = In<Deki2D::ShapeComponent>(face, "Tick");
        slot.mark = slot.tick ? slot.tick->GetOwner()->FindChildByName("Mark") : nullptr;
        slot.hits[3] = face->GetComponent<DekiInput::InputCollider>();
        wire(face, RowTap::Row);
        for (size_t b = 0; b < kButtons.size(); ++b)
        {
            slot.buttons[b] = face->FindChildByName(std::string(kButtons[b]));
            slot.hits[b] = In<DekiInput::InputCollider>(face, kButtons[b]);
            wire(slot.buttons[b], static_cast<RowTap>(static_cast<int>(RowTap::Up) + static_cast<int>(b)));
        }
    }
    m_Slots.push_back(slot);
    return m_Slots.back();
}

void SetupList::Fill(Slot& slot)
{
    const bool used = m_Read && slot.row >= 0 && slot.row < m_Count;
    SetShown(slot.body, used);
    if (!used)
    {
        return;
    }
    const SetupRow row = m_Read(slot.row);
    const bool removes = row.end == SetupRow::End::Remove;
    SetShown(ObjectOf(slot.icon), !row.icon.empty());
    if (!row.icon.empty())
    {
        m_Art->Put(slot.icon, row.icon);
    }
    SetShown(slot.open, row.end == SetupRow::End::Open);
    SetShown(ObjectOf(slot.tick), row.end == SetupRow::End::Tick);
    SetShown(slot.mark, row.ticked);
    if (slot.tick)
    {
        slot.tick->color = row.ticked ? kAccent : kTrack;
    }
    SetShown(slot.buttons[0], row.up);
    SetShown(slot.buttons[1], row.down);
    SetShown(slot.buttons[2], removes);

    // What is free to the left of those
    const bool moves = row.up || row.down;
    const float right = kRight - (row.end == SetupRow::End::None ? 16.0f : kButton) - (moves ? 2.0f * kButton : 0.0f);
    const float valueLeft = row.value.empty() ? right : right - kValueWidth;
    Place(slot.name, row.icon.empty() ? kNameLeftNoIcon : kNameLeft, valueLeft - 8.0f, row.note.empty() ? 0.0f : 10.0f);
    Place(slot.note, row.icon.empty() ? kNameLeftNoIcon : kNameLeft, valueLeft - 8.0f, -12.0f);
    Place(slot.value, right - kValueWidth, right - 14.0f, 0.0f);
    SetTextFit(slot.name, Drawable(row.name));
    SetTextFit(slot.note, Drawable(row.note));
    SetTextFit(slot.value, Drawable(row.value));
    if (slot.name)
    {
        slot.name->SetColor(row.warns ? kWarm : kText);
    }
}

}
