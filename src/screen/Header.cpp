#include "screen/Header.h"

#include "ha/Words.h"

#include <cmath>
#include <format>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
constexpr std::array<std::string_view, 3> kAlarmIcons{ "drop", "flame", "cloud" };
}

void Header::Wire(const Parts& parts, bool home, Taps taps)
{
    m_Greeting = parts.Get<Deki2D::TextComponent>("Greeting");
    m_Date = parts.Get<Deki2D::TextComponent>("Date");
    m_Clock = parts.Get<Deki2D::TextComponent>("Clock");
    parts.Button("Wifi chip", std::move(taps.wifiChip));
    SetShown(ObjectOf(parts.Button("Settings chip", taps.settings)), !home);
    parts.Button("Rail gear", std::move(taps.settings));
    m_Pill = parts.Get<Deki2D::ShapeComponent>("Home note");
    m_PillText = parts.Get<Deki2D::TextComponent>("Home note text");
    parts.Button("Home note",
                 [this, notice = taps.notice]
                 {
                     if (!m_ShownAlarm.empty())
                     {
                         notice();
                     }
                 });
    SetShown(ObjectOf(m_Pill), false);
    m_BellChip = ObjectOf(parts.Button("Bell chip", std::move(taps.bell)));
    m_BellIcon = parts.Get<Deki2D::SpriteComponent>("Bell chip icon");
    m_BellDot = parts.Get<Deki2D::ShapeComponent>("Bell chip dot");
    m_NoticeTap = ObjectOf(parts.Button("Notice", taps.notice));
    SetShown(m_NoticeTap, false);
    m_Alarm = ObjectOf(parts.Button("Alarm", std::move(taps.notice)));
    for (size_t i = 0; i < kAlarmIcons.size(); ++i)
    {
        m_AlarmIcons[i] = parts.Find("Alarm " + std::string(kAlarmIcons[i]));
    }
    m_AlarmWhat = parts.Get<Deki2D::TextComponent>("Alarm what");
    m_AlarmWhere = parts.Get<Deki2D::TextComponent>("Alarm where");
    m_WeatherTap = ObjectOf(parts.Button("Weather chip", std::move(taps.weather)));
    m_WifiIcons = { parts.Find("Wifi chip off"), parts.Find("Wifi chip low"), parts.Find("Wifi chip mid"),
                    parts.Find("Wifi chip full") };
    m_WifiDot = parts.Get<Deki2D::ShapeComponent>("Wifi chip dot");
    m_Weather = parts.Get<Deki2D::TextComponent>("Weather");
    m_WeatherIcons = { parts.Find("Weather icon"), parts.Find("Weather sun"), parts.Find("Weather moon"),
                       parts.Find("Weather cloud"), parts.Find("Weather rain"), parts.Find("Weather snow") };
    parts.Button("Clock", [this] { ShowFps(!m_ShowFps); });
}

void Header::Update(float seconds, const HomeClock& clock, const WiFiPage& wifi)
{
    CountFrames(seconds);
    ShowClock(clock, wifi);
    ShowWifi(wifi);
    ShowPillNow();
}

void Header::ShowPillNow()
{
    const bool alarm = !m_ShownAlarm.empty();
    std::string says = !m_Notice.empty() && !m_NoticeOpens ? m_Notice : m_Quiet;
    if (alarm)
    {
        const Warning& first = m_ShownAlarm.front();
        says = DangerWord(first.danger);
        says += "  ·  " + Drawable(first.room.empty() ? first.name : first.room);
    }
    const bool shown = m_Pills && !says.empty();
    SetShown(ObjectOf(m_Pill), shown);
    if (!shown || !m_Pill || !m_PillText)
    {
        return;
    }
    SetText(m_PillText, says);
    m_Pill->color = alarm ? kRed : kAccent;
    m_Pill->width = WholePixels(static_cast<float>(m_PillText->GetTextWidth() / 2 * 2 + 44) * OnePixel());
}

void Header::ShowWeather(std::optional<float> degrees, Sky sky)
{
    if (!degrees)
    {
        HideWeather();
        return;
    }
    SetText(m_Weather, std::format("{}°", std::lround(*degrees)));
    SetShown(m_WeatherTap, true);
    if (sky != m_ShownSky)
    {
        m_ShownSky = sky;
        for (size_t i = 0; i < m_WeatherIcons.size(); ++i)
        {
            SetShown(m_WeatherIcons[i], i == static_cast<size_t>(sky));
        }
    }
}

void Header::HideWeather()
{
    m_ShownSky.reset();
    SetText(m_Weather, "");
    SetShown(m_WeatherTap, false);
    for (Deki::Object* icon : m_WeatherIcons)
    {
        SetShown(icon, false);
    }
}

void Header::SetNotice(const std::string& notice, bool opens)
{
    SetShown(m_NoticeTap, opens);
    m_NoticeOpens = opens;
    if (notice != m_Notice)
    {
        m_Notice = notice;
        m_ShownSecond = -1;
        if (m_Date)
        {
            m_Date->SetColor(notice.empty() ? kDim : kWarm);
        }
    }
}

void Header::SetAlarm(const std::vector<Warning>& warnings)
{
    if (warnings == m_ShownAlarm)
    {
        return;
    }
    m_ShownAlarm = warnings;
    const bool shown = !warnings.empty();
    if (shown)
    {
        const Warning& first = warnings.front();
        for (size_t i = 0; i < kAlarmIcons.size(); ++i)
        {
            SetShown(m_AlarmIcons[i], kAlarmIcons[i] == DangerIcon(first.danger));
        }
        SetText(m_AlarmWhat, DangerWord(first.danger));
        std::string where = Drawable(first.room.empty() ? first.name : first.room);
        if (const size_t more = warnings.size() - 1; more > 0)
        {
            where += std::format("{}{} more", where.empty() ? "" : "  ·  ", more);
        }
        SetTextFit(m_AlarmWhere, where);
    }
    SetShown(m_Alarm, shown);
    SetShown(ObjectOf(m_Greeting), !shown);
    SetShown(ObjectOf(m_Date), !shown);
}

void Header::SetBell(Bell bell)
{
    if (bell == m_Bell)
    {
        return;
    }
    m_Bell = bell;
    SetShown(m_BellChip, bell != Bell::Hidden);
    const Deki::Color colour = bell == Bell::Alarm ? kRed : kWarm;
    if (m_BellIcon)
    {
        m_BellIcon->tintColor = bell == Bell::Alarm ? kRed : kDim;
    }
    if (m_BellDot)
    {
        m_BellDot->color = WithAlpha(colour, bell == Bell::Quiet ? 0.0f : 1.0f);
    }
}

void Header::SetQuiet(const std::string& line)
{
    if (line != m_Quiet)
    {
        m_Quiet = line;
        m_ShownSecond = -1;
    }
}

// Frames counted over each second.
void Header::CountFrames(float seconds)
{
    ++m_FpsFrames;
    m_FpsSeconds += seconds;
    if (m_FpsSeconds >= 1.0f)
    {
        m_Fps = static_cast<int>(std::lround(m_FpsFrames / m_FpsSeconds));
        m_FpsFrames = 0;
        m_FpsSeconds = 0.0f;
    }
}

void Header::ShowClock(const HomeClock& clock, const WiFiPage& wifi)
{
    const HomeClock::Time& now = clock.Now();
    // Nothing until there is a time to show
    const int minute = clock.IsReal() ? now.MinuteOfDay() : -1;
    if (minute != m_ShownMinute)
    {
        m_ShownMinute = minute;
        SetText(m_Clock, clock.Text());
        SetText(m_Greeting, clock.IsReal() ? HomeClock::Greeting(now.hour) : "Hello");
    }
    // The date once there is one; until then, how the Wi-Fi is. Once a second:
    // it is a new string each time.
    if (!clock.IsReal() || now.second != m_ShownSecond || clock.IsReal() != m_ShownReal)
    {
        m_ShownSecond = now.second;
        m_ShownReal = clock.IsReal();
        std::string date = !m_Notice.empty() ? m_Notice : m_ShownReal ? HomeClock::Date(now) : wifi.Says();
        if (!m_Quiet.empty() && m_Notice.empty())
        {
            // Without a date the Wi-Fi's own words are there: one of the two
            date = m_ShownReal ? date + "  ·  " + m_Quiet : m_Quiet;
        }
        SetText(m_Date, m_ShowFps ? std::format("{}  ·  {} fps", date, m_Fps) : date);
    }
}

// The signal, or a dot when Wi-Fi wants seeing to.
void Header::ShowWifi(const WiFiPage& wifi)
{
    using enum WiFiPage::Signal;
    const WiFiPage::Signal signal = wifi.GetSignal();
    if (signal != m_ShownSignal)
    {
        m_ShownSignal = signal;
        const int shown = signal == Low ? 1 : signal == Mid ? 2 : signal == Full || signal == Connecting ? 3 : 0;
        for (int i = 0; i < static_cast<int>(m_WifiIcons.size()); ++i)
        {
            if (m_WifiIcons[i] && m_WifiIcons[i]->IsActive() != (i == shown))
            {
                m_WifiIcons[i]->SetActive(i == shown);
            }
        }
        if (m_WifiDot)
        {
            m_WifiDot->color = signal == None || signal == Off ? kWarm : WithAlpha(kWarm, 0.0f);
        }
    }
    // Joining: the icon breathes.
    if (signal == Connecting || m_WifiPulse > 0.0f)
    {
        // Kept to a turn: sinf is slow on large angles.
        constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
        m_WifiPulse = signal == Connecting ? std::fmod(m_WifiPulse + 0.05f, kTurn) : 0.0f;
        if (auto* sprite = m_WifiIcons[3] ? m_WifiIcons[3]->GetComponent<Deki2D::SpriteComponent>() : nullptr)
        {
            const float a = signal == Connecting ? 0.45f + 0.4f * std::sin(m_WifiPulse) : 1.0f;
            sprite->tintColor = WithAlpha(kDim, a);
        }
    }
}

std::string Header::Outside() const
{
    return m_Weather && m_Weather->GetOwner()->IsActive() ? std::string(m_Weather->GetText()) : std::string();
}

}
