#pragma once

// The header: the greeting, the date, the clock, the weather outside, and the
// Wi-Fi chip that shows the connection and opens the Wi-Fi page, a gear for the
// settings. A tap on the
// clock shows the frames a second after the date, for filming the panel.

#include "common/HomeClock.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "screen/WiFiPage.h"

#include <array>
#include <functional>
#include <optional>
#include <string>

namespace Home
{

class Header
{
public:
    // `wifiChip`: the Wi-Fi chip tapped; `settings`: the gear beside it.
    void Wire(const Parts& parts, std::function<void()> wifiChip, std::function<void()> settings);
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
    void SetNotice(const std::string& notice);
    void ShowFps(bool show) { m_ShowFps = show; m_ShownSecond = -1; }

private:
    void ShowClock(const HomeClock& clock, const WiFiPage& wifi);
    void ShowWifi(const WiFiPage& wifi);
    void CountFrames(float seconds);

    Deki2D::TextComponent* m_Greeting = nullptr;
    Deki2D::TextComponent* m_Date = nullptr;
    Deki2D::TextComponent* m_Clock = nullptr;
    // Off, low, mid, full
    std::array<Deki::Object*, 4> m_WifiIcons{};
    Deki2D::ShapeComponent* m_WifiDot = nullptr;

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

    bool m_ShowFps = false;
    float m_FpsSeconds = 0.0f;
    int m_FpsFrames = 0;
    int m_Fps = 0;
};

}
