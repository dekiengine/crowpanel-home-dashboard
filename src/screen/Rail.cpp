#include "screen/Rail.h"

#include "ClipComponent.h"
#include "InputCollider.h"
#include "ScrollComponent.h"
#include "common/Scrolling.h"
#include "common/Bounce.h"
#include "ha/Words.h"
#include "screen/TouchFeedback.h"

#include <algorithm>
#include <cmath>

namespace Home
{

namespace
{
// The picked page's icon: how much larger it grows, and the seconds it takes
// to grow and come back
constexpr float kPopGrow = 0.2f;
constexpr float kPopSeconds = 0.24f;
// A turn too small to turn anything: a picture that is turned is drawn at
// its exact size about its middle, and does not shake as it grows (Bounce.cpp)
constexpr float kNoTurn = 1e-30f;
constexpr float kPi = 3.14159265f;
// Held this long the panel is to be changed, as a tile is (RoomBoard)
constexpr float kHoldSeconds = 0.5f;
// In pixels: further is to scroll
constexpr float kSlop = 10.0f;

void Grow(Deki::Object* icon, float size, float by)
{
    icon->SetScale(size * (1.0f + by), size * (1.0f + by));
    icon->SetRotation(by > 0.0f ? kNoTurn : 0.0f);
}
}

void Rail::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, const std::vector<MenuPage>& menu,
                Events events)
{
    m_Art = &art;
    m_Touch = &touch;
    m_Events = std::move(events);
    m_Menu.assign(menu.begin(), menu.begin() + static_cast<std::ptrdiff_t>(std::min(menu.size(), kMaxPages)));
    m_Scroll = parts.Get<Deki2D::ScrollComponent>("Rail scroll");
    m_Clip = m_Scroll ? In<Deki2D::ClipComponent>(m_Scroll->GetOwner(), "Clip") : nullptr;
    if (!m_Scroll)
    {
        return;
    }
    m_Hit = m_Scroll->GetOwner()->GetComponent<DekiInput::InputCollider>();
    m_Scroll->SetOnBindItem(
        [this](Deki::Object* self, int32_t item)
        {
            Slot& slot = SlotOf(self);
            slot.item = item;
            Fill(slot);
        });
    m_Scroll->EnsureChildObjects(m_Scroll->GetOwner());
    m_Scroll->SetItemCount(Count());
}

void Rail::SetMenu(const std::vector<MenuPage>& menu, int page)
{
    std::vector<MenuPage> next(menu.begin(),
                               menu.begin() + static_cast<std::ptrdiff_t>(std::min(menu.size(), kMaxPages)));
    if (next == m_Menu && page == m_Page)
    {
        return;
    }
    m_Menu = std::move(next);
    m_Page = page;
    if (m_Scroll)
    {
        m_Scroll->SetItemCount(Count());
    }
    for (Slot& slot : m_Slots)
    {
        if (slot.item >= 0 && slot.item < Count())
        {
            Fill(slot);
        }
    }
}

int Rail::Count() const
{
    return static_cast<int>(m_Menu.size()) + (CanAdd() ? 1 : 0);
}

bool Rail::CanAdd() const
{
    return m_Edit && m_Menu.size() < kMaxPages;
}

Rail::Slot& Rail::SlotOf(Deki::Object* self)
{
    const auto known = std::ranges::find(m_Slots, self, &Slot::self);
    if (known != m_Slots.end())
    {
        return *known;
    }
    const size_t at = m_Slots.size();
    Slot slot{ .self = self, .body = self->FindChildByName("Row body") };
    slot.face = slot.body ? slot.body->FindChildByName("Face") : nullptr;
    if (slot.face)
    {
        slot.shape = slot.face->GetComponent<Deki2D::ShapeComponent>();
        slot.hit = slot.face->GetComponent<DekiInput::InputCollider>();
        slot.icon = In<Deki2D::SpriteComponent>(slot.face, "Icon");
        slot.name = In<Deki2D::TextComponent>(slot.face, "Name");
        slot.pencil = slot.face->FindChildByName("Pencil");
        slot.pencilHit = slot.pencil ? slot.pencil->GetComponent<DekiInput::InputCollider>() : nullptr;
        const auto wire = [this, at](Deki::Object* o, bool pencil)
        {
            auto* button = o ? o->GetComponent<Deki2D::ButtonComponent>() : nullptr;
            if (!button)
            {
                return;
            }
            button->AddOnClickCallback([this, at, pencil] { Tapped(at, pencil); });
            m_Touch->AddPress(button, o->GetComponent<Deki2D::ShapeComponent>());
        };
        wire(slot.face, false);
        wire(slot.pencil, true);
    }
    m_Slots.push_back(slot);
    return m_Slots.back();
}

void Rail::Tapped(size_t at, bool pencil)
{
    const int item = m_Slots[at].item;
    if (item < 0 || item >= Count())
    {
        return;
    }
    if (item == static_cast<int>(m_Menu.size()))
    {
        m_Events.add();
        return;
    }
    // While the panel is changed a tap on the button shows its page, to
    // arrange; the pencil has the rest
    if (pencil && m_Edit)
    {
        m_Events.edit(item);
        return;
    }
    m_Events.picked(item);
}

void Rail::Fill(Slot& slot)
{
    const bool used = slot.item >= 0 && slot.item < Count();
    SetShown(slot.body, used);
    if (!used || !slot.shape)
    {
        Bounce(slot.pencil, false);
        return;
    }
    const bool adds = slot.item == static_cast<int>(m_Menu.size());
    const bool shown = !adds && slot.item == m_Page;
    slot.shape->color = shown ? kPicked : adds ? kChip : WithAlpha(kChip, 0.0f);
    if (slot.icon)
    {
        m_Art->Put(slot.icon, adds ? "plus" : m_Menu[static_cast<size_t>(slot.item)].icon);
        slot.icon->tintColor = shown ? kAccent : adds ? kText : kDim;
    }
    if (slot.name)
    {
        SetTextFit(slot.name, adds ? std::string("Add page") : Drawable(m_Menu[static_cast<size_t>(slot.item)].name));
        slot.name->SetColor(shown || adds ? kText : kDim);
    }
    SetShown(slot.pencil, m_Edit && !adds);
    // Its pencil bounces while the pages can be changed
    Bounce(slot.pencil, m_Edit && !adds);
}

void Rail::Show(int page)
{
    const bool other = page != m_Page;
    m_Page = page;
    if (m_Popped)
    {
        Grow(m_Popped, m_PopSize, 0.0f);
        m_Popped = nullptr;
    }
    for (Slot& slot : m_Slots)
    {
        Fill(slot);
        if (other && slot.item == page && slot.icon && slot.self && slot.self->IsActive())
        {
            m_Popped = slot.icon->GetOwner();
            m_PopSize = m_Popped->GetScaleX();
            m_Pop = 0.0f;
        }
    }
    if (m_Scroll && (page < m_Scroll->GetFirstVisibleIndex() || page > m_Scroll->GetLastVisibleIndex()))
    {
        m_Scroll->ScrollToItem(page, false);
    }
}

void Rail::ShowEdit(bool edit)
{
    m_Edit = edit;
    if (!m_Scroll)
    {
        return;
    }
    const float at = m_Scroll->GetScrollPosition();
    m_Scroll->SetItemCount(Count());
    m_Scroll->ScrollTo(at, false);
    for (Slot& slot : m_Slots)
    {
        Fill(slot);
    }
}

void Rail::TouchDown(Point at)
{
    m_Waiting = !m_Edit && m_Hit && m_Hit->GetOwner()->IsActiveInHierarchy() && m_Hit->HitTest(at.x, at.y);
    if (!m_Waiting)
    {
        return;
    }
    m_Down = at;
    m_HeldFor = 0.0f;
    m_HeldItem = -1;
    for (const Slot& slot : m_Slots)
    {
        if (slot.self && slot.self->IsActive() && slot.hit && slot.item >= 0 && slot.item < Count() &&
            slot.hit->HitTest(at.x, at.y))
        {
            m_HeldItem = slot.item;
        }
    }
}

void Rail::TouchMove(Point at)
{
    if (std::hypot(at.x - m_Down.x, at.y - m_Down.y) > kSlop * OnePixel())
    {
        m_Waiting = false;
    }
}

void Rail::UpdateHold(float seconds)
{
    if (!m_Waiting)
    {
        return;
    }
    m_HeldFor += seconds;
    if (m_HeldFor < kHoldSeconds)
    {
        return;
    }
    m_Waiting = false;
    // The finger's lifting is no tap
    for (const Slot& slot : m_Slots)
    {
        if (slot.hit)
        {
            slot.hit->CancelInput();
        }
    }
    m_Hit->CancelInput();
    m_Events.hold(m_HeldItem);
}

void Rail::Update(float seconds)
{
    UpdateHold(seconds);
    if (m_Popped)
    {
        m_Pop += seconds;
        const bool over = m_Pop >= kPopSeconds;
        Grow(m_Popped, m_PopSize, over ? 0.0f : kPopGrow * std::sin(kPi * m_Pop / kPopSeconds));
        if (over)
        {
            m_Popped = nullptr;
        }
    }
    if (!m_Clip)
    {
        return;
    }
    for (const Slot& slot : m_Slots)
    {
        if (slot.self && slot.body && slot.self->IsActive())
        {
            KeepSharp(slot.self, slot.body);
            CutHit(slot.hit, *m_Clip);
            CutHit(slot.pencilHit, *m_Clip);
        }
    }
}

}
