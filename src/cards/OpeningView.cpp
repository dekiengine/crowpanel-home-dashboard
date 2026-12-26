#include "cards/OpeningView.h"

#include "art/OpeningArt.h"
#include "art/Photo.h"
#include "common/Glaze.h"
#include "common/Style.h"

#include "SpriteComponent.h"
#include "deki-rendering/QuadBlit.h"

#include <deki/providers/Memory.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace Home
{

namespace
{
constexpr float kRound = 18.0f;
// Of one that does not say where it is: how much it opens in a second while it
// is on its way, and the most it has opened before it says that it is there
constexpr float kTravel = 0.07f;
constexpr float kAlmost = 0.94f;
constexpr float kRate = 3.2f;
// How much of where it goes shows, and how long that takes to come and go
constexpr float kShine = 0.36f;
constexpr float kShineSeconds = 0.3f;

float Part(float percent)
{
    return std::clamp(percent / 100.0f, 0.0f, 1.0f);
}

// Less than this is not seen: a fifth of a pixel of the tallest
constexpr float kSeen = 0.0015f;

// A sprite of the pixels in `data`, or of new ones
std::unique_ptr<Deki2D::Sprite> SpriteOf(int width, int height, bool alpha, uint8_t* data)
{
    using Format = Deki::Texture2D::TextureFormat;
    auto sprite = std::make_unique<Deki2D::Sprite>();
    const size_t bytes = static_cast<size_t>(width) * height * (alpha ? 3 : 2);
    sprite->data = data ? data : static_cast<uint8_t*>(Deki::Memory::Allocate(bytes, Deki::Memory::External));
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    sprite->width = width;
    sprite->height = height;
    sprite->format = alpha ? Format::RGB565A8 : Format::RGB565;
    sprite->hasTransparency = false;
    sprite->hasAlpha = alpha;
    return sprite->data ? std::move(sprite) : nullptr;
}
}

void OpeningView::Wire(const Parts& parts)
{
    m_Wall = parts.Get<Deki2D::SpriteComponent>("Insp opening wall");
    m_Moving = parts.Get<Deki2D::SpriteComponent>("Insp opening moving");
    m_Back = parts.Get<Deki2D::ShapeComponent>("Insp opening part");
    SetTall(kOpeningTall);
}

void OpeningView::Show(const std::optional<Opening>& opening, bool another)
{
    const bool turns = !opening || !m_Opening || opening->kind != m_Opening->kind;
    m_Opening = opening;
    if (!opening)
    {
        return;
    }
    // One that can't say where it is, still says where it goes
    const std::optional<float> goal = opening->travels ? std::optional(opening->open) : opening->goal;
    if (goal && Part(*goal) != m_Goal)
    {
        m_Goal = Part(*goal);
        m_GoalStale = true;
    }
    if (another || turns)
    {
        m_WallStale = m_WallStale || turns;
        m_Open = opening->travels ? 1.0f - Part(opening->open) : Part(opening->open);
        m_Slats = Part(opening->slats.value_or(0.0f));
        m_Shine = goal ? kShine : 0.0f;
    }
}

void OpeningView::SetTall(int tall)
{
    if (tall == m_Tall)
    {
        return;
    }
    m_Tall = tall;
    m_WallStale = true;
    if (m_Back)
    {
        m_Back->height = static_cast<float>(tall) * OnePixel();
    }
}

void OpeningView::SetNight(bool night)
{
    m_WallStale = m_WallStale || night != m_Night;
    m_Night = night;
}

void OpeningView::Update(float seconds)
{
    if (!m_Opening || !m_Wall || !m_Moving)
    {
        return;
    }
    const float open = Part(m_Opening->open);
    const float slats = Part(m_Opening->slats.value_or(0.0f));
    const auto glide = [seconds](float from, float to)
    {
        const float now = Approach(from, to, kRate, seconds);
        return MoveTowards(now, to, 0.02f * seconds);
    };
    if (m_Opening->travels)
    {
        m_Open = MoveTowards(m_Open, open > 0.5f ? kAlmost : 1.0f - kAlmost, kTravel * seconds);
    }
    else
    {
        m_Open = glide(m_Open, open);
    }
    m_Slats = glide(m_Slats, slats);
    const bool goes = m_Opening->travels || m_Opening->goal;
    m_Shine = MoveTowards(m_Shine, goes ? kShine : 0.0f, kShine / kShineSeconds * seconds);
    if (m_WallStale)
    {
        PaintWall();
    }
    else if (std::fabs(m_Open - m_OpenDrawn) < kSeen && std::fabs(m_Slats - m_SlatsDrawn) < kSeen &&
             m_Shine == m_ShineDrawn && !(m_GoalStale && m_Shine > 0.0f))
    {
        return;
    }
    PaintMoving();
}

void OpeningView::PaintWall()
{
    constexpr size_t kEach = 3;
    m_WallStale = false;
    m_GoalStale = true;
    m_Around.Resize(kOpeningWide, m_Tall);
    PaintAround(m_Around.All(), m_Opening->kind, m_Night);
    std::unique_ptr<Deki2D::Sprite> sprite = SpriteOf(kOpeningWide, m_Tall, true, nullptr);
    if (!sprite)
    {
        return;
    }
    const uint16_t* in = m_Around.pixels.data();
    uint8_t* out = sprite->data;
    for (int y = 0; y < m_Tall; ++y)
    {
        for (int x = 0; x < kOpeningWide; ++x, ++in, out += kEach)
        {
            std::memcpy(out, in, sizeof(*in));
            out[2] = static_cast<uint8_t>(Rounded(x, y, kOpeningWide, m_Tall, kRound) * 255.0f + 0.5f);
        }
    }
    PressIn(sprite->data, kOpeningWide, m_Tall, kRound, Rgb{ kGroove.r, kGroove.g, kGroove.b });
    m_Wall->sprite = sprite.get();
    m_WallSprite = std::move(sprite);
}

void OpeningView::PaintGoal()
{
    m_GoalStale = false;
    const Region part = MovesIn(kOpeningWide, m_Tall, m_Opening->kind);
    m_There.resize(static_cast<size_t>(part.Wide()) * part.Tall());
    const Canvas canvas{ m_There.data(), kOpeningWide, m_Tall, part };
    const Canvas around = m_Around.All();
    for (int y = part.y0; y < part.y1; ++y)
    {
        std::copy(around.Row(y) + part.x0, around.Row(y) + part.x1, canvas.Row(y) + part.x0);
    }
    PaintOpening(canvas, m_Opening->kind, m_Goal, Part(m_Opening->slats.value_or(0.0f)), m_Night);
}

void OpeningView::PaintMoving()
{
    if (m_Shine > 0.0f && m_GoalStale)
    {
        PaintGoal();
    }
    m_OpenDrawn = m_Open;
    m_SlatsDrawn = m_Slats;
    m_ShineDrawn = m_Shine;
    const Region part = MovesIn(kOpeningWide, m_Tall, m_Opening->kind);
    // A new sprite around the pixels of the one before: what a sprite shows
    // stays as it is while it lives, and the renderer may keep copies of it
    std::unique_ptr<Deki2D::Sprite>& old = m_Pages[1 - m_Shown];
    uint8_t* data = nullptr;
    if (old && old->width == part.Wide() && old->height == part.Tall())
    {
        data = std::exchange(old->data, nullptr);
        QuadBlit::ForgetScaled(data, static_cast<size_t>(part.Wide()) * part.Tall() * sizeof(uint16_t));
    }
    std::unique_ptr<Deki2D::Sprite> sprite = SpriteOf(part.Wide(), part.Tall(), false, data);
    if (!sprite)
    {
        return;
    }
    const Canvas canvas{ reinterpret_cast<uint16_t*>(sprite->data), kOpeningWide, m_Tall, part };
    const Canvas around = m_Around.All();
    for (int y = part.y0; y < part.y1; ++y)
    {
        std::copy(around.Row(y) + part.x0, around.Row(y) + part.x1, canvas.Row(y) + part.x0);
    }
    PaintOpening(canvas, m_Opening->kind, m_Open, m_Slats, m_Night);
    if (m_Shine > 0.0f)
    {
        ShineThrough(canvas, { m_There.data(), kOpeningWide, m_Tall, part }, m_Shine);
    }
    m_Moving->GetOwner()->SetLocalPosition(static_cast<float>(part.x0 + part.x1 - kOpeningWide) * 0.5f * OnePixel(),
                                           static_cast<float>(m_Tall - part.y0 - part.y1) * 0.5f * OnePixel());
    m_Moving->sprite = sprite.get();
    old = std::move(sprite);
    m_Shown = 1 - m_Shown;
}

}
