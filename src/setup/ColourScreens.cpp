#include "common/Compact.h"

#include "setup/ColourScreens.h"

#include "InputCollider.h"
#include "ShapeComponent.h"
#include "SpriteComponent.h"
#include "art/Photo.h"
#include "common/Glaze.h"
#include "common/Style.h"

#include <deki/providers/Memory.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// As gen_scene.py has the field, in pixels
constexpr int kWide = 600;
constexpr int kTall = 408;
constexpr float kRound = 16.0f;
// The ring stays inside of it at its edges
constexpr float kInset = 23.0f;

// The hue from left to right, light at the top. Tiles are quieter than buttons.
Rgb FieldAt(size_t row, float across, float down)
{
    const float hue = std::clamp(across, 0.0f, 1.0f);
    const float light = std::lerp(row == 0 ? 0.95f : 0.72f, row == 0 ? 0.12f : 0.32f, std::clamp(down, 0.0f, 1.0f));
    return FromHue(hue, light, row == 0 ? 0.36f : 0.78f);
}
}  // namespace

ColourScreens::~ColourScreens() = default;

void ColourScreens::Wire(const Parts& parts, ThemeChoice& choice, std::function<void()> changed)
{
    m_Choice = &choice;
    m_Changed = std::move(changed);
    m_Part = parts.Find("Setup colours");
    m_Cards = parts.Find("Colour cards");
    for (size_t r = 0; r < kRows; ++r)
    {
        for (size_t i = 0; i < kEach; ++i)
        {
            const std::string name = std::format("Colour {} {}", r, i);
            parts.Button(name, [this, r, i] { Pick(r, i); });
            m_Pieces[r][i] = { .shape = parts.Get<Deki2D::ShapeComponent>(name),
                               .ring = parts.Find(name + " ring"),
                               .tick = parts.Get<Deki2D::SpriteComponent>(name + " tick") };
        }
    }
    m_Own = parts.Find("Colour own");
    m_Field = parts.Get<Deki2D::SpriteComponent>("Colour own field");
    m_Ring = parts.Get<Deki2D::ShapeComponent>("Colour own ring");
    m_Dot = parts.Get<Deki2D::ShapeComponent>("Colour own dot");
    m_Hit = m_Own ? m_Own->GetComponent<DekiInput::InputCollider>() : nullptr;
    if (!m_Hit)
    {
        return;
    }
    m_Hit->onPointerDown.push_back(
        [this](float x, float y)
        {
            m_Held = true;
            Take(x, y);
        });
    m_Hit->onPointerMove.push_back(
        [this](float x, float y)
        {
            if (m_Held)
            {
                Take(x, y);
            }
        });
    m_Hit->onPointerUp.push_back([this](float, float) { m_Held = false; });
}

void ColourScreens::Show(SetupView& view)
{
    m_OwnRow.reset();
    view.kind = SetupView::Kind::Colours;
    view.title = "Colours";
    PutPieces();
}

void ColourScreens::ShowOwn(SetupView& view, size_t row)
{
    m_OwnRow = row;
    view.kind = SetupView::Kind::Colours;
    view.title = "Your own colour";
}

void ColourScreens::Shows(SetupView::Kind kind)
{
    const bool on = kind == SetupView::Kind::Colours;
    SetShown(m_Part, on);
    SetShown(m_Cards, on && !m_OwnRow);
    SetShown(m_Own, on && m_OwnRow.has_value());
    m_Held = false;
    if (on && m_OwnRow)
    {
        PaintField();
        PutRing();
    }
    else if (m_Sprite && m_Field)
    {
        m_Field->sprite = static_cast<Deki2D::Sprite*>(nullptr);
        m_Sprite.reset();
    }
}

void ColourScreens::Pick(size_t row, size_t piece)
{
    if (piece + 1 == kEach)
    {
        m_Screens.Push([this, row](SetupView& view) { ShowOwn(view, row); });
        return;
    }
    Change(row, row == 0 ? kTileColours[piece] : kButtonColours[piece]);
}

void ColourScreens::Change(size_t row, const Rgb& colour)
{
    if (Chosen(row) != colour)
    {
        Chosen(row) = colour;
        m_Changed();
    }
    // They keep their own colours when all else changes
    PutPieces();
}

void ColourScreens::PutPieces()
{
    for (size_t r = 0; r < kRows; ++r)
    {
        const auto& colours = r == 0 ? kTileColours : kButtonColours;
        const auto now = static_cast<size_t>(std::ranges::find(colours, Chosen(r)) - colours.begin());
        for (size_t i = 0; i < kEach; ++i)
        {
            const Piece& piece = m_Pieces[r][i];
            SetShown(piece.ring, i == now);
            if (i < colours.size() && piece.shape)
            {
                piece.shape->color = ColourOf(colours[i]);
            }
            if (piece.tick)
            {
                SetShown(ObjectOf(piece.tick), i == now && i < colours.size());
                piece.tick->tintColor = i < colours.size() && Luminance(colours[i]) > 0.36f
                                            ? Deki::Color(29, 26, 24)
                                            : Deki::Color(255, 255, 255);
            }
        }
    }
}

void ColourScreens::Take(float x, float y)
{
    if (!m_OwnRow)
    {
        return;
    }
    const float px = OnePixel();
    const float across = (x - m_Own->GetWorldX()) / (static_cast<float>(kWide) - 2.0f * kInset) / px + 0.5f;
    const float down = 0.5f - (y - m_Own->GetWorldY()) / (static_cast<float>(kTall) - 2.0f * kInset) / px;
    m_Next = FieldAt(*m_OwnRow, across, down);
    if (m_Ring)
    {
        m_Ring->GetOwner()->SetLocalPosition(
            WholePixels((std::clamp(across, 0.0f, 1.0f) - 0.5f) * (static_cast<float>(kWide) - 2.0f * kInset) * px),
            WholePixels((0.5f - std::clamp(down, 0.0f, 1.0f)) * (static_cast<float>(kTall) - 2.0f * kInset) * px));
        SetShown(ObjectOf(m_Ring), true);
        if (m_Dot)
        {
            m_Dot->color = ColourOf(*m_Next);
        }
    }
}

// Where the colour it has is, when it is one of these
void ColourScreens::PutRing()
{
    SetShown(ObjectOf(m_Ring), false);
}

void ColourScreens::Update()
{
    if (m_Next && m_OwnRow)
    {
        Change(*m_OwnRow, *std::exchange(m_Next, std::nullopt));
    }
}

void ColourScreens::PaintField()
{
    if (!m_Field || !m_OwnRow)
    {
        return;
    }
    // Large steps, drawn as steps: a colour is easier to hit
    constexpr int kAcross = 20;
    constexpr int kDown = 12;
    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->data =
        static_cast<uint8_t*>(Deki::Memory::Allocate(static_cast<size_t>(kWide) * kTall * 3, Deki::Memory::External));
    if (!sprite->data)
    {
        return;
    }
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    sprite->width = kWide;
    sprite->height = kTall;
    sprite->format = Deki::Texture2D::TextureFormat::RGB565A8;
    sprite->hasTransparency = false;
    sprite->hasAlpha = true;
    std::array<uint16_t, kAcross> colours{};
    uint8_t* out = sprite->data;
    for (int y = 0, was = -1; y < kTall; ++y)
    {
        if (const int step = y * kDown / kTall; step != was)
        {
            was = step;
            for (int i = 0; i < kAcross; ++i)
            {
                colours[static_cast<size_t>(i)] = ColourOf(FieldAt(*m_OwnRow, (static_cast<float>(i) + 0.5f) / kAcross,
                                                                   (static_cast<float>(step) + 0.5f) / kDown))
                                                      .ToRGB565();
            }
        }
        for (int x = 0; x < kWide; ++x, out += 3)
        {
            std::memcpy(out, &colours[static_cast<size_t>(x * kAcross / kWide)], 2);
            out[2] = static_cast<uint8_t>(Rounded(x, y, kWide, kTall, kRound) * 255.0f + 0.5f);
        }
    }
    PressIn(sprite->data, kWide, kTall, kRound, Rgb{ kGroove.r, kGroove.g, kGroove.b });
    m_Field->sprite = sprite.get();
    m_Sprite = std::move(sprite);
}

}  // namespace Home
