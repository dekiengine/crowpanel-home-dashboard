#include "screen/MorePage.h"

#include "art/Glass.h"

#include "InputCollider.h"

#include <deki/providers/Memory.h>

#include <cstring>
#include <format>
#include <utility>

namespace Home
{

namespace
{
constexpr float kScreenHeight = 600.0f;
// Where the backdrop begins on the screen (tools/page_art.py)
constexpr int kBackX = 88;
constexpr int kBackY = 80;

const char* GroupOf(Card card)
{
    switch (card)
    {
        case Card::Door: return "Group camera";
        case Card::Media: return "Group media";
        case Card::Vacuum: return "Group vacuum";
        case Card::Energy: return "Group energy today";
        case Card::Power: return "Group power";
    }
    return "";
}

std::unique_ptr<Deki2D::Sprite> CopyOf(const Deki2D::Sprite& from)
{
    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->width = from.width;
    sprite->height = from.height;
    sprite->format = from.format;
    sprite->hasTransparency = false;
    sprite->hasAlpha = false;
    const size_t bytes = static_cast<size_t>(from.width) * from.height * sizeof(uint16_t);
    sprite->data = static_cast<uint8_t*>(Deki::Memory::Allocate(bytes, Deki::Memory::External));
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    if (!sprite->data)
    {
        return nullptr;
    }
    std::memcpy(sprite->data, from.data, bytes);
    return sprite;
}

// The cover of a card that is only a line high: the pencil beside its words,
// not over them.
void Flatten(const Parts& parts, Deki::Object* cover, int cardNumber, float height)
{
    if (auto* shape = cover->GetComponent<Deki2D::ShapeComponent>())
    {
        shape->height = height;
    }
    if (auto* touch = cover->GetComponent<DekiInput::InputCollider>())
    {
        touch->height = height;
    }
    if (Deki::Object* dot = parts.Find(std::format("Edit card {} dot", cardNumber)))
    {
        // As far from the left as on the other low ones
        dot->SetLocalPosition(-210.0f * OnePixel(), 0.0f);
    }
    for (const auto& [part, up] : { std::pair("title", 13.0f), std::pair("note", -14.0f) })
    {
        if (Deki::Object* o = parts.Find(std::format("Edit card {} {}", cardNumber, part)))
        {
            o->SetLocalPosition(o->GetX(), up * OnePixel());
        }
    }
}
}

void MorePage::MoveBy(Deki::Object* o, int right, int down)
{
    if (o)
    {
        o->SetLocalPosition(o->GetX() + static_cast<float>(right) * OnePixel(),
                            o->GetY() - static_cast<float>(down) * OnePixel());
    }
}

void MorePage::Wire(const Parts& parts, const HomeSetup& setup)
{
    m_Back = parts.Get<Deki2D::SpriteComponent>("More backdrop");
    for (const Card card : kAllCards)
    {
        SetShown(parts.Find(GroupOf(card)), HasCard(setup, card));
    }
    const std::vector<CardBox> cards = CardsOf(setup);
    for (const CardBox& box : cards)
    {
        const CardBox drawn = DrawnAt(setup, box.card);
        Deki::Object* const group = parts.Find(GroupOf(box.card));
        MoveBy(group, box.x0 - drawn.x0, box.y0 - drawn.y0);
        if (group)
        {
            // A wave from the top left: a column and a row of cards a turn each
            m_Groups.push_back({ .parts = group,
                                 .x = group->GetX(),
                                 .y = group->GetY(),
                                 .turn = (box.x0 - kBackX) / 400 + (box.y0 - kBackY) / 110 });
        }
        // After the room's (EditMode::Card)
        const int number = static_cast<int>(box.card) + 1;
        if (Deki::Object* cover = parts.Find(std::format("Edit card {}", number)))
        {
            if (box.card == Card::Door && setup.camera.empty())
            {
                // Its middle is that of the whole card until here
                MoveBy(cover, 0, (drawn.y0 - 84) / 2);
                Flatten(parts, cover, number, static_cast<float>(box.y1 - box.y0) * OnePixel());
            }
            MoveBy(cover, box.x0 - drawn.x0, box.y0 - drawn.y0);
        }
    }
    Paint(cards);
}

void MorePage::Paint(const std::vector<CardBox>& cards)
{
    const Deki2D::Sprite* plain = m_Back ? m_Back->sprite.Get() : nullptr;
    if (!plain || !plain->data || plain->format != Deki::Texture2D::TextureFormat::RGB565)
    {
        return;
    }
    m_Painted = CopyOf(*plain);
    if (!m_Painted)
    {
        return;
    }
    const int width = m_Painted->width;
    const int height = m_Painted->height;
    const Canvas canvas{ reinterpret_cast<uint16_t*>(m_Painted->data), width, height, { 0, 0, width, height } };
    for (const CardBox& box : cards)
    {
        PaintGlass(canvas, { box.x0 - kBackX, box.y0 - kBackY, box.x1 - kBackX, box.y1 - kBackY },
                   1.0f - static_cast<float>(box.y0) / kScreenHeight,
                   1.0f - static_cast<float>(box.y1) / kScreenHeight);
    }
    m_Back->sprite = m_Painted.get();
}

void MorePage::SettleIn(int from)
{
    m_Settle.Start(from);
    PutGroups();
}

void MorePage::PutGroups()
{
    for (const Group& group : m_Groups)
    {
        group.parts->SetLocalPosition(group.x, group.y - static_cast<float>(m_Settle.LiftOf(group.turn)) * OnePixel());
    }
}

void MorePage::Update(float seconds)
{
    if (m_Settle.Running())
    {
        m_Settle.Update(seconds);
        PutGroups();
    }
    if (m_Painted && m_Back->sprite.Get() != m_Painted.get())
    {
        // Deki lets go of what is not from a file when it clears its own
        m_Back->sprite = m_Painted.get();
    }
}

MorePage::Behind MorePage::Backdrop() const
{
    return { .picture = m_Painted.get(), .x = kBackX, .y = kBackY };
}

}
