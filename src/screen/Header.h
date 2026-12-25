#pragma once

// The header: the greeting, the date, the clock, the weather outside, and the
// Wi-Fi chip that shows the connection and opens the Wi-Fi page, and a bell for
// the notifications. A tap on the
// clock shows the frames a second after the date, for filming the panel.

#include "common/HomeClock.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Warnings.h"
#include "screen/WiFiPage.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Home
{

class Header
{
public:
    struct Taps
    {
        std::function<void()> wifiChip;
        // The gear beside it
        std::function<void()> settings;
        // The bell beside the gear
        std::function<void()> bell;
        // The notice, while it opens something, and the alarm
        std::function<void()> notice;
        // The weather outside, while it shows
        std::function<void()> weather;
    };
    // `home`: there is one, and the menu has the gear.
    void Wire(const Parts& parts, bool home, Taps taps);
    // The degrees outside, such as "12°"; empty while they are not known.
    std::string Outside() const;
    void Update(float seconds, const HomeClock& clock, const WiFiPage& wifi);
    // The weather outside: nothing for the degrees while it is not known.
    enum class Sky
    {
        CloudSun,
        Sun,
        Moon,
        Cloud,
        Rain,
        Snow,
    };
    void ShowWeather(std::optional<float> degrees, Sky sky);
    void HideWeather();
    // A line in place of the date, about something in the way; empty for none.
    // `opens`: a tap on it does something.
    void SetNotice(const std::string& notice, bool opens = false);
    // Water, smoke or gas that goes on, the worst first: a red card in place
    // of the greeting and the date. None for no card.
    void SetAlarm(const std::vector<Warning>& warnings);
    // The bell, which opens the notifications
    enum class Bell
    {
        // No home yet, that could tell something
        Hidden,
        Quiet,
        // Something waits
        News,
        // Water, smoke or gas
        Alarm,
    };
    void SetBell(Bell bell);
    // A quiet line after the date; empty for none.
    void SetQuiet(const std::string& line);
    // The page has the whole screen: what has to be said is on a pill over it
    void ShowPill(bool show) { m_Pills = show; }
    void ShowFps(bool show) { m_ShowFps = show; m_ShownSecond = -1; }

private:
    void ShowClock(const HomeClock& clock, const WiFiPage& wifi);
    void ShowWifi(const WiFiPage& wifi);
    void CountFrames(float seconds);
    void ShowPillNow();

    Deki2D::TextComponent* m_Greeting = nullptr;
    Deki2D::TextComponent* m_Date = nullptr;
    Deki2D::TextComponent* m_Clock = nullptr;
    // Off, low, mid, full
    std::array<Deki::Object*, 4> m_WifiIcons{};
    Deki2D::ShapeComponent* m_WifiDot = nullptr;

    Deki::Object* m_BellChip = nullptr;
    Deki2D::SpriteComponent* m_BellIcon = nullptr;
    Deki2D::ShapeComponent* m_BellDot = nullptr;
    // As in the scene
    Bell m_Bell = Bell::Hidden;

    std::optional<int> m_ShownMinute;
    int m_ShownSecond = -1;
    bool m_ShownReal = false;
    std::optional<WiFiPage::Signal> m_ShownSignal;
    float m_WifiPulse = 0.0f;

    Deki2D::TextComponent* m_Weather = nullptr;
    // In Sky's order
    std::array<Deki::Object*, 6> m_WeatherIcons{};
    std::optional<Sky> m_ShownSky;
    std::string m_Notice;
    std::string m_Quiet;
    Deki::Object* m_WeatherTap = nullptr;
    Deki::Object* m_NoticeTap = nullptr;

    Deki::Object* m_Alarm = nullptr;
    // As kAlarmIcons has them
    std::array<Deki::Object*, 3> m_AlarmIcons{};
    Deki2D::TextComponent* m_AlarmWhat = nullptr;
    Deki2D::TextComponent* m_AlarmWhere = nullptr;
    std::vector<Warning> m_ShownAlarm;

    Deki2D::ShapeComponent* m_Pill = nullptr;
    Deki2D::TextComponent* m_PillText = nullptr;
    bool m_Pills = false;
    // The notice only tells of something new
    bool m_NoticeOpens = false;

    bool m_ShowFps = false;
    float m_FpsSeconds = 0.0f;
    int m_FpsFrames = 0;
    int m_Fps = 0;
};

}
