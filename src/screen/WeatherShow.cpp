#include "screen/WeatherShow.h"

#include <cmath>
#include <format>

namespace Home
{

namespace
{
// In seconds: the sky growing in the middle of the card, and going from there
// to its place. The card itself does not move: that is most of the screen to
// draw anew each time
constexpr float kGrowFrom = 0.02f;
constexpr float kGrowSeconds = 0.3f;
constexpr float kGoFrom = 0.55f;
constexpr float kGoSeconds = 0.45f;
constexpr float kCountFrom = 0.6f;
constexpr float kCountSeconds = 0.7f;
constexpr float kBarSeconds = 0.6f;
// The hours and the days wait for the sky to be on its way
constexpr float kRestFrom = 0.6f;
// The weather comes up with it
constexpr float kFallSeconds = 0.8f;
// How much larger the sky is at first, and in pixels the band at the top of the card that the weather is in
// (gen_scene.py)
constexpr float kLarge = 2.2f;
constexpr float kBandWide = 728.0f;
constexpr float kBandTall = 140.0f;
// They come and go this far from its edges
constexpr float kEdge = 26.0f;
constexpr float kTurns = 6.2831853f;

float Share(float at, float from, float seconds)
{
    return std::clamp((at - from) / seconds, 0.0f, 1.0f);
}
}  // namespace

void WeatherShow::Wire(const Parts& parts)
{
    m_Icon = parts.Find("Weather now icon");
    if (m_Icon)
    {
        m_IconX = m_Icon->GetX();
        m_IconY = m_Icon->GetY();
        m_IconSize = m_Icon->GetScaleX();
    }
    if (const Deki::Object* first = parts.Find("Weather grain 0"))
    {
        m_BandY = first->GetY();
    }
    // Spread as if by chance, and the same each time
    for (int i = 0; i < kGrains; ++i)
    {
        const auto part = [i](float step, float from) { return std::fmod(static_cast<float>(i) * step + from, 1.0f); };
        m_Grains[static_cast<size_t>(i)] = {
            .shape = parts.Get<Deki2D::ShapeComponent>(std::format("Weather grain {}", i)),
            .x = (part(0.618034f, 0.1f) - 0.5f) * kBandWide,
            .y = (part(0.754878f, 0.3f) - 0.5f) * kBandTall,
            .own = part(0.569840f, 0.2f),
        };
    }
    for (int i = 0; i < kClouds; ++i)
    {
        m_Clouds[static_cast<size_t>(i)].sprite =
            parts.Get<Deki2D::SpriteComponent>(std::format("Weather drift {}", i));
    }
}

void WeatherShow::Start()
{
    m_At = m_DaysAt = 0.0f;
    m_CameHours = m_CameDays = false;
    constexpr std::array<Cloud, kClouds> kFrom{ {
        { .x = -70.0f, .y = 26.0f, .size = 1.5f },
        { .x = 215.0f, .y = 34.0f, .size = 1.1f },
        { .x = 90.0f, .y = 14.0f, .size = 1.8f },
    } };
    for (size_t i = 0; i < m_Clouds.size(); ++i)
    {
        m_Clouds[i].x = kFrom[i].x;
        m_Clouds[i].y = kFrom[i].y;
        m_Clouds[i].size = kFrom[i].size;
    }
    Update(0.0f);
}

void WeatherShow::SetSky(std::string_view condition)
{
    const auto has = [condition](std::string_view word) { return condition.contains(word); };
    m_Kind = has("sunny")                          ? Kind::Haze
             : has("night")                        ? Kind::Stars
             : has("snow")                         ? Kind::Snow
             : has("pouring") || has("lightning-") ? Kind::Pour
             : has("rain") || has("hail")          ? Kind::Rain
             : has("wind")                         ? Kind::Wind
                                                   : Kind::Clouds;
}

void WeatherShow::HoursCame()
{
    if (!m_CameHours && m_At >= kRestFrom)
    {
        m_CameHours = true;
        m_Hours.Start(1);
    }
}

void WeatherShow::DaysCame()
{
    if (!m_CameDays && m_At >= kRestFrom)
    {
        m_CameDays = true;
        m_DaysAt = 0.0f;
        m_Days.Start(1);
    }
}

bool WeatherShow::Moves() const
{
    return m_At < kCountFrom + kCountSeconds || !m_CameHours || !m_CameDays || m_Words.Running() || m_Hours.Running() ||
           m_Days.Running() || m_DaysAt < kBarSeconds;
}

float WeatherShow::Counted() const
{
    return EaseOut(Share(m_At, kCountFrom, kCountSeconds));
}

float WeatherShow::Grown() const
{
    return m_CameDays ? EaseOut(Share(m_DaysAt, 0.0f, kBarSeconds)) : 0.0f;
}

void WeatherShow::Update(float seconds)
{
    // One slow frame, as the first is, is not to skip half of it
    const float step = std::min(seconds, 0.04f);
    if (m_At < kWordsFrom && m_At + step >= kWordsFrom)
    {
        m_Words.Start(1);
    }
    m_At += step;
    m_Words.Update(step);
    m_Hours.Update(step);
    m_Days.Update(step);
    if (m_CameDays)
    {
        m_DaysAt += step;
    }
    PutIcon();
    PutGrains(step);
    PutClouds(step);
}

void WeatherShow::PutIcon()
{
    if (!m_Icon)
    {
        return;
    }
    const float grown = EaseOut(Share(m_At, kGrowFrom, kGrowSeconds));
    const float gone = EaseInOut(Share(m_At, kGoFrom, kGoSeconds));
    // From the middle of the card, where it is as high as its place
    m_Icon->SetLocalPosition(WholePixels(m_IconX * gone), m_IconY);
    const float size = m_IconSize * std::lerp(kLarge, 1.0f, gone) * std::max(grown, 0.02f);
    m_Icon->SetScale(size, size);
}

WeatherShow::Look WeatherShow::LookOf(Kind kind)
{
    switch (kind)
    {
        case Kind::Haze:
            return {
                .wide = 6.0f, .tall = 6.0f, .across = 5.0f, .down = -13.0f, .sways = 9.0f, .alpha = 0.55f, .count = 14
            };
        case Kind::Stars: return { .wide = 4.0f, .tall = 4.0f, .alpha = 0.8f, .count = 16 };
        case Kind::Rain:
            return { .wide = 3.0f, .tall = 14.0f, .down = 190.0f, .alpha = 0.6f, .count = 12, .clouds = 2 };
        case Kind::Pour:
            return { .wide = 3.0f, .tall = 20.0f, .down = 330.0f, .alpha = 0.7f, .count = 16, .clouds = 3 };
        case Kind::Snow:
            return {
                .wide = 6.0f, .tall = 6.0f, .down = 34.0f, .sways = 12.0f, .alpha = 0.85f, .count = 16, .clouds = 1
            };
        case Kind::Wind:
            return { .wide = 54.0f, .tall = 3.0f, .across = 300.0f, .alpha = 0.4f, .count = 8, .clouds = 1 };
        case Kind::Clouds: break;
    }
    return { .clouds = 3 };
}

Deki::Color WeatherShow::ColourOf(Kind kind) const
{
    switch (kind)
    {
        case Kind::Haze: return kWarm;
        case Kind::Rain:
        case Kind::Pour: return kCool;
        case Kind::Stars:
        case Kind::Snow: return kText;
        default: return kDim;
    }
}

void WeatherShow::PutGrains(float seconds)
{
    const Look look = LookOf(m_Kind);
    const Deki::Color colour = ColourOf(m_Kind);
    const float come = Share(m_At, kGrowFrom, kFallSeconds);
    const float px = OnePixel();
    for (int i = 0; i < kGrains; ++i)
    {
        Grain& grain = m_Grains[static_cast<size_t>(i)];
        const bool shown = i < look.count;
        SetShown(ObjectOf(grain.shape), shown);
        if (!shown || !grain.shape)
        {
            continue;
        }
        // No two alike in how fast they go
        const float pace = 0.75f + 0.5f * grain.own;
        const auto round = [](float at, float most)
        {
            return at > most * 0.5f ? at - most : at < -most * 0.5f ? at + most : at;
        };
        grain.x = round(grain.x + look.across * pace * seconds, kBandWide);
        grain.y = round(grain.y - look.down * pace * seconds, kBandTall);
        const float sway = look.sways * std::sin(m_At * 1.1f * pace + grain.own * kTurns);
        const float edgeX = kBandWide * 0.5f - std::fabs(grain.x);
        const float edgeY = kBandTall * 0.5f - std::fabs(grain.y);
        const float edge = std::clamp(std::min(edgeX, edgeY) / kEdge, 0.0f, 1.0f);
        const float glows = m_Kind == Kind::Stars ? 0.55f + 0.45f * std::sin(m_At * 2.2f * pace + grain.own * kTurns)
                                                  : 0.55f + 0.45f * grain.own;
        if (const float wide = look.wide * px; grain.shape->width != wide)
        {
            grain.shape->width = wide;
        }
        if (const float tall = look.tall * px; grain.shape->height != tall)
        {
            grain.shape->height = tall;
        }
        grain.shape->GetOwner()->SetLocalPosition(WholePixels((grain.x + sway) * px),
                                                  m_BandY + WholePixels(grain.y * px));
        grain.shape->color = WithAlpha(colour, look.alpha * edge * glows * come);
    }
}

void WeatherShow::PutClouds(float seconds)
{
    const Look look = LookOf(m_Kind);
    // They come in fast, and then drift
    const float come = EaseOut(Share(m_At, kGrowFrom, kFallSeconds));
    const float px = OnePixel();
    for (int i = 0; i < kClouds; ++i)
    {
        Cloud& cloud = m_Clouds[static_cast<size_t>(i)];
        const bool shown = i < look.clouds;
        SetShown(ObjectOf(cloud.sprite), shown);
        if (!shown || !cloud.sprite)
        {
            continue;
        }
        // Right of the degrees, and its side not past the card's
        constexpr float kFrom = -120.0f;
        constexpr float kTo = 294.0f;
        cloud.x += (7.0f + 3.0f * static_cast<float>(i)) * seconds;
        if (cloud.x > kTo)
        {
            cloud.x = kFrom;
        }
        const float edge = std::clamp(std::min(cloud.x - kFrom, kTo - cloud.x) / kEdge, 0.0f, 1.0f);
        cloud.sprite->GetOwner()->SetLocalPosition(WholePixels((cloud.x - 60.0f * (1.0f - come)) * px),
                                                   m_BandY + WholePixels(cloud.y * px));
        cloud.sprite->GetOwner()->SetScale(cloud.size, cloud.size);
        cloud.sprite->tintColor = WithAlpha(kDim, 0.2f * edge * come);
    }
}

}  // namespace Home
