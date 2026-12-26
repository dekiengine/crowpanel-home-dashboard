#pragma once

// The weather now, the next hours and the next days, over the page: a tap on
// the weather in the header opens it. All of it is what Home Assistant has from
// the weather service of the home, asked for only while this is open.

#include "common/HomeClock.h"
#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Forecast.h"
#include "ha/HomeLink.h"
#include "screen/WeatherShow.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class WeatherPage
{
public:
    ~WeatherPage();
    void Wire(const Parts& parts, const IconArt& art, HomeLink& link);

    // `weather`: the entity it is of.
    void Open(const std::string& weather);
    void Close();
    // It lies over the page
    bool IsOpen() const { return m_Open; }

    // `now`: the entity as it is. `rests`: the home cannot be reached.
    void Update(float seconds, const HomeLink::News* news, const Entity* now, bool rests, const HomeClock& clock);

private:
    static constexpr int kHours = 8;
    static constexpr int kDays = 5;
    // Those SkyIcon knows, large
    static constexpr std::array<std::string_view, 8> kSkies{ "sun",  "moon", "cloud_sun", "cloud",
                                                             "rain", "snow", "bolt",      "wind" };

    struct Hour
    {
        Deki::Object* slot = nullptr;
        // Where it is in the scene
        float x = 0.0f;
        float y = 0.0f;
        Deki2D::TextComponent* time = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* degrees = nullptr;
        Deki2D::TextComponent* rain = nullptr;
    };
    struct Day
    {
        Deki::Object* slot = nullptr;
        // Where it is in the scene
        float x = 0.0f;
        float y = 0.0f;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* rain = nullptr;
        Deki2D::TextComponent* low = nullptr;
        Deki2D::TextComponent* high = nullptr;
        // From the coldest to the warmest of all the days, and of this one
        Deki2D::ShapeComponent* bar = nullptr;
        Deki2D::ShapeComponent* span = nullptr;
        // From where on the bar to where, in meters; nothing for none
        float from = 0.0f;
        float wide = 0.0f;
    };

    void ShowSky(const std::string& condition);
    void ShowIcon(Deki2D::SpriteComponent* icon, const std::string& condition) const;
    void ShowNow(const Entity* now);
    void ShowHours(const HomeClock& clock, bool rests);
    void ShowDays(const HomeClock& clock);
    // Where what comes in is now, and the degrees and bars that grow.
    void Move();
    void PutSpan(const Day& day, float grown) const;

    const IconArt* m_Art = nullptr;
    HomeLink* m_Link = nullptr;
    Deki::Object* m_Page = nullptr;
    bool m_Open = false;
    // What of it changed since it was shown
    bool m_Due = false;
    int m_ShownHour = -1;
    bool m_ShownRests = false;
    std::string m_Of;
    ForecastNews m_Hourly;
    ForecastNews m_Daily;
    bool m_HasHourly = false;
    WeatherShow m_Show;
    // What is written about now, and where it is in the scene
    struct Word
    {
        Deki::Object* text = nullptr;
        float x = 0.0f;
        float y = 0.0f;
    };
    std::array<Word, 4> m_Words{};
    std::array<Deki2D::SpriteComponent*, kSkies.size()> m_Skies{};
    bool m_Moving = false;
    std::optional<float> m_NowDegrees;
    // As it was shown
    Entity m_Now;
    std::string m_RainUnit;

    Deki2D::SpriteComponent* m_Icon = nullptr;
    Deki2D::TextComponent* m_Degrees = nullptr;
    Deki2D::TextComponent* m_Sky = nullptr;
    Deki2D::TextComponent* m_Range = nullptr;
    Deki2D::TextComponent* m_Damp = nullptr;
    Deki2D::TextComponent* m_Wind = nullptr;
    Deki2D::TextComponent* m_Note = nullptr;
    std::array<Hour, kHours> m_Hours{};
    std::array<Day, kDays> m_Days{};
};

}
