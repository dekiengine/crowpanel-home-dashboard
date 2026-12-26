#include "screen/WeatherPage.h"

#include "FocusSystem.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

namespace Home
{

namespace
{
constexpr int64_t kHourSeconds = 3600;
constexpr std::array<std::string_view, 7> kWeekdays{ "Sunday",   "Monday", "Tuesday", "Wednesday",
                                                     "Thursday", "Friday", "Saturday" };

std::string Round(std::optional<float> degrees)
{
    return degrees ? std::format("{}°", std::lround(*degrees)) : std::string();
}

Deki::Color TintOf(std::string_view sky)
{
    return sky == "sun" || sky == "bolt" ? kWarm : sky == "rain" ? kCool : kDim;
}

// A day as a number that grows with it
int DayOf(const HomeClock::Time& t)
{
    return (t.year * 12 + t.month) * 31 + t.day;
}
}

WeatherPage::~WeatherPage()
{
    // The screen can start anew under it
    Close();
}

void WeatherPage::Wire(const Parts& parts, const IconArt& art, HomeLink& link)
{
    m_Art = &art;
    m_Link = &link;
    m_Page = parts.Find("Weather page");
    m_Show.Wire(parts);
    parts.Button("Weather shade", [this] { Close(); });
    parts.Button("Weather back", [this] { Close(); });
    m_Icon = parts.Get<Deki2D::SpriteComponent>("Weather now icon");
    for (size_t i = 0; i < kSkies.size(); ++i)
    {
        m_Skies[i] = parts.Get<Deki2D::SpriteComponent>("Sky " + std::string(kSkies[i]));
    }
    m_Degrees = parts.Get<Deki2D::TextComponent>("Weather now");
    m_Sky = parts.Get<Deki2D::TextComponent>("Weather now sky");
    m_Range = parts.Get<Deki2D::TextComponent>("Weather now range");
    m_Damp = parts.Get<Deki2D::TextComponent>("Weather now damp");
    m_Wind = parts.Get<Deki2D::TextComponent>("Weather now wind");
    m_Note = parts.Get<Deki2D::TextComponent>("Weather note");
    const std::array<Deki2D::TextComponent*, 4> words{ m_Sky, m_Range, m_Damp, m_Wind };
    for (size_t i = 0; i < words.size(); ++i)
    {
        if (Deki::Object* text = ObjectOf(words[i]))
        {
            m_Words[i] = { .text = text, .x = text->GetX(), .y = text->GetY() };
        }
    }
    const auto across = [&parts](const std::string& name)
    {
        const Deki::Object* o = parts.Find(name);
        return o ? o->GetX() : 0.0f;
    };
    const auto down = [&parts](const std::string& name)
    {
        const Deki::Object* o = parts.Find(name);
        return o ? o->GetY() : 0.0f;
    };
    for (int i = 0; i < kHours; ++i)
    {
        const auto text = [&](std::string_view what)
        { return parts.Get<Deki2D::TextComponent>(std::format("Weather hour {} {}", what, i)); };
        m_Hours[i] = { .slot = parts.Find(std::format("Weather hour {}", i)),
                       .x = across(std::format("Weather hour {}", i)),
                       .y = down(std::format("Weather hour {}", i)),
                       .time = text("time"),
                       .icon = parts.Get<Deki2D::SpriteComponent>(std::format("Weather hour icon {}", i)),
                       .degrees = text("degrees"),
                       .rain = text("rain") };
    }
    for (int i = 0; i < kDays; ++i)
    {
        const auto text = [&](std::string_view what)
        { return parts.Get<Deki2D::TextComponent>(std::format("Weather day {} {}", what, i)); };
        m_Days[i] = { .slot = parts.Find(std::format("Weather day {}", i)),
                      .x = across(std::format("Weather day {}", i)),
                      .y = down(std::format("Weather day {}", i)),
                      .name = text("name"),
                      .icon = parts.Get<Deki2D::SpriteComponent>(std::format("Weather day icon {}", i)),
                      .rain = text("rain"),
                      .low = text("low"),
                      .high = text("high"),
                      .bar = parts.Get<Deki2D::ShapeComponent>(std::format("Weather day bar {}", i)),
                      .span = parts.Get<Deki2D::ShapeComponent>(std::format("Weather day span {}", i)) };
    }
}

void WeatherPage::Open(const std::string& weather)
{
    if (m_Open || !m_Page || weather.empty())
    {
        return;
    }
    if (weather != m_Of)
    {
        m_Of = weather;
        m_Hourly = {};
        m_Daily = {};
        m_HasHourly = false;
    }
    m_Open = m_Due = m_Moving = true;
    m_Show.Start();
    m_Link->Watch(weather);
    SetShown(m_Page, true);
    // A touch goes to all that is under the finger: not to what is behind it
    Deki2D::FocusSystem::PushScope(m_Page, nullptr);
}

void WeatherPage::Close()
{
    if (m_Open)
    {
        m_Open = false;
        m_Link->Watch(std::nullopt);
        SetShown(m_Page, false);
        Deki2D::FocusSystem::PopScope(m_Page);
    }
}

void WeatherPage::Update(float seconds, const HomeLink::News* news, const Entity* now, bool rests,
                         const HomeClock& clock)
{
    if (!m_Open)
    {
        return;
    }
    if (news)
    {
        for (const ForecastNews& one : news->forecasts)
        {
            (one.daily ? m_Daily : m_Hourly) = one;
            m_HasHourly |= !one.daily;
            m_Due = true;
        }
    }
    const int hour = clock.Now().hour;
    if (now && *now != m_Now)
    {
        m_Now = *now;
        m_RainUnit = now->unit;
        m_Due = true;
    }
    if (m_Due || hour != m_ShownHour || rests != m_ShownRests)
    {
        m_Due = false;
        m_ShownHour = hour;
        m_ShownRests = rests;
        ShowDays(clock);
        ShowNow(now);
        ShowHours(clock, rests);
        m_Moving = true;
    }
    m_Show.Update(seconds);
    if (!m_Hourly.steps.empty())
    {
        m_Show.HoursCame();
    }
    if (!m_Daily.steps.empty())
    {
        m_Show.DaysCame();
    }
    if (m_Moving)
    {
        // Once more after the last of it, for its end
        m_Moving = m_Show.Moves();
        Move();
    }
}

void WeatherPage::Move()
{
    const float px = OnePixel();
    const auto put = [px](const auto& row, int lift)
    {
        if (row.slot)
        {
            row.slot->SetLocalPosition(row.x, row.y - static_cast<float>(lift) * px);
        }
    };
    for (size_t i = 0; i < m_Words.size(); ++i)
    {
        const Word& word = m_Words[i];
        if (word.text)
        {
            word.text->SetLocalPosition(word.x, word.y - static_cast<float>(m_Show.WordLift(static_cast<int>(i))) * px);
        }
    }
    for (int i = 0; i < kHours; ++i)
    {
        put(m_Hours[static_cast<size_t>(i)], m_Show.HourLift(i));
    }
    for (int i = 0; i < kDays; ++i)
    {
        put(m_Days[static_cast<size_t>(i)], m_Show.DayLift(i));
        PutSpan(m_Days[static_cast<size_t>(i)], m_Show.Grown());
    }
    SetText(m_Degrees,
            m_NowDegrees && m_Show.Counted() > 0.0f ? Round(*m_NowDegrees * m_Show.Counted()) : std::string());
}

void WeatherPage::PutSpan(const Day& day, float grown) const
{
    if (!day.span || !day.bar || day.wide <= 0.0f)
    {
        return;
    }
    // Whole pixels, and two halves alike, so its ends stay sharp
    const float round = day.bar->height;
    const float width = 2.0f * WholePixels(std::max(round * 2.0f, day.wide * grown) * 0.5f);
    const float left = std::clamp(day.from, 0.0f, day.bar->width - width);
    if (day.span->width != width)
    {
        day.span->width = width;
    }
    day.span->GetOwner()->SetLocalPosition(ObjectOf(day.bar)->GetX() - day.bar->width * 0.5f + WholePixels(left) +
                                               width * 0.5f,
                                           ObjectOf(day.bar)->GetY());
}

void WeatherPage::ShowSky(const std::string& condition)
{
    const std::string_view name = SkyIcon(condition);
    const Deki2D::SpriteComponent* sky = m_Skies[std::ranges::find(kSkies, name) - kSkies.begin()];
    if (m_Icon && sky)
    {
        if (m_Icon->sprite.guid != sky->sprite.guid)
        {
            m_Icon->sprite = sky->sprite;
        }
        m_Icon->tintColor = TintOf(name);
    }
}

void WeatherPage::ShowIcon(Deki2D::SpriteComponent* icon, const std::string& condition) const
{
    if (icon)
    {
        const std::string_view name = SkyIcon(condition);
        m_Art->Put(icon, name);
        icon->tintColor = TintOf(name);
    }
}

void WeatherPage::ShowNow(const Entity* now)
{
    const bool known = now && now->Available();
    SetShown(ObjectOf(m_Icon), known);
    if (known)
    {
        ShowSky(now->state);
        m_Show.SetSky(now->state);
    }
    m_NowDegrees = known ? now->target : std::nullopt;
    SetText(m_Sky, known ? SkyWords(now->state) : std::string());
    SetText(m_Damp, known && now->wanted ? std::format("Humidity {}%", std::lround(*now->wanted)) : std::string());
    SetText(m_Wind,
            known && now->wind ? std::format("Wind {} {}", std::lround(*now->wind), now->windUnit) : std::string());
}

void WeatherPage::ShowHours(const HomeClock& clock, bool rests)
{
    const std::optional<int64_t> now = clock.Seconds();
    auto step = m_Hourly.steps.begin();
    while (step != m_Hourly.steps.end() && now && step->at + kHourSeconds <= *now)
    {
        ++step;
    }
    const bool any = step != m_Hourly.steps.end();
    for (Hour& hour : m_Hours)
    {
        const bool shown = step != m_Hourly.steps.end();
        SetShown(hour.slot, shown);
        if (!shown)
        {
            continue;
        }
        const HomeClock::Time at = clock.Of(step->at);
        const bool first = now && step->at <= *now;
        SetText(hour.time, first ? std::string("Now") : std::format("{:02}:{:02}", at.hour, at.minute));
        ShowIcon(hour.icon, step->condition);
        SetText(hour.degrees, Round(step->degrees));
        SetText(hour.rain, RainText(*step, m_RainUnit));
        ++step;
    }
    SetText(m_Note, any           ? ""
                    : rests       ? "The forecast is back once your home is"
                    : m_HasHourly ? "Your weather service has no hours to show"
                                  : "Getting the forecast...");
}

void WeatherPage::ShowDays(const HomeClock& clock)
{
    std::vector<const ForecastStep*> days;
    const int today = clock.IsReal() ? DayOf(clock.Now()) : 0;
    for (const ForecastStep& step : m_Daily.steps)
    {
        if (days.size() < m_Days.size() && DayOf(clock.Of(step.at)) >= today)
        {
            days.push_back(&step);
        }
    }
    std::optional<float> coldest;
    std::optional<float> warmest;
    for (const ForecastStep* day : days)
    {
        if (day->low && day->degrees)
        {
            coldest = std::min(coldest.value_or(*day->low), *day->low);
            warmest = std::max(warmest.value_or(*day->degrees), *day->degrees);
        }
    }
    for (size_t i = 0; i < m_Days.size(); ++i)
    {
        Day& row = m_Days[i];
        SetShown(row.slot, i < days.size());
        if (i >= days.size())
        {
            continue;
        }
        const ForecastStep& day = *days[i];
        const HomeClock::Time at = clock.Of(day.at);
        SetText(row.name, DayOf(at) == today ? std::string_view("Today") : kWeekdays[static_cast<size_t>(at.weekday)]);
        ShowIcon(row.icon, day.condition);
        SetText(row.rain, RainText(day, m_RainUnit));
        SetText(row.low, Round(day.low));
        SetText(row.high, Round(day.degrees));
        const bool spans = day.low && day.degrees && *warmest > *coldest;
        SetShown(ObjectOf(row.span), spans);
        row.wide = 0.0f;
        if (spans && row.span && row.bar)
        {
            const float whole = *warmest - *coldest;
            const float from = (*day.low - *coldest) / whole;
            const float to = (*day.degrees - *coldest) / whole;
            // At least a dot, in the middle of it
            row.wide = std::max(row.bar->height * 2.0f, (to - from) * row.bar->width);
            row.from = (from + to) * 0.5f * row.bar->width - row.wide * 0.5f;
            // Cold days blue, warm ones amber
            const float warm = std::clamp((*day.low + *day.degrees) * 0.5f / 25.0f, 0.0f, 1.0f);
            const auto mix = [warm](uint8_t a, uint8_t b) { return static_cast<uint8_t>(std::lerp(a, b, warm)); };
            row.span->color = Deki::Color(mix(kCool.r, kWarm.r), mix(kCool.g, kWarm.g), mix(kCool.b, kWarm.b));
        }
    }
    const bool knows = !days.empty() && DayOf(clock.Of(days[0]->at)) == today && days[0]->low && days[0]->degrees;
    SetText(m_Range,
            knows ? std::format("High {}  ·  Low {}", Round(days[0]->degrees), Round(days[0]->low)) : std::string());
}

}
