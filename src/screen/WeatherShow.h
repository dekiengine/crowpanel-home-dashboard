#pragma once

// How the weather page comes in, and the weather it has at its top. The sky of
// now grows large in the middle and goes to its place, the degrees counting up
// as it does; the hours and the days follow one after the
// other. Rain, snow, wind, stars, clouds or a warm haze stay for as long as
// the page is open.

#include "common/Parts.h"
#include "common/Settle.h"
#include "common/Style.h"

#include <array>
#include <string_view>

namespace Home
{

class WeatherShow
{
public:
    static constexpr int kGrains = 16;
    static constexpr int kClouds = 3;

    void Wire(const Parts& parts);
    // The page opens.
    void Start();
    // What the sky is now, as Home Assistant calls it.
    void SetSky(std::string_view condition);
    // They are there to show, the first time since the page opened.
    void HoursCame();
    void DaysCame();
    void Update(float seconds);

    // Of the degrees, how much is counted, and of the days' bars how much is
    // there: 0 to 1
    float Counted() const;
    float Grown() const;
    // How many pixels under its place a line about now, an hour or a day is
    // (Settle)
    int WordLift(int word) const { return m_At < kWordsFrom ? Settle::kAway : m_Words.LiftOf(word); }
    int HourLift(int hour) const { return m_CameHours ? m_Hours.LiftOf(hour) : Settle::kAway; }
    int DayLift(int day) const { return m_CameDays ? m_Days.LiftOf(day * 2) : Settle::kAway; }
    // Something of that still moves.
    bool Moves() const;

private:
    enum class Kind : uint8_t
    {
        Haze,
        Stars,
        Rain,
        Pour,
        Snow,
        Wind,
        Clouds,
    };
    // Of all of them there are: in pixels, and pixels a second
    struct Look
    {
        float wide = 0.0f;
        float tall = 0.0f;
        float across = 0.0f;
        float down = 0.0f;
        // From side to side as it goes
        float sways = 0.0f;
        // How strong the strongest is
        float alpha = 0.0f;
        int count = 0;
        int clouds = 0;
    };
    struct Grain
    {
        Deki2D::ShapeComponent* shape = nullptr;
        // In the band, in pixels from its middle
        float x = 0.0f;
        float y = 0.0f;
        // 0 to 1, for what is not to be the same for all
        float own = 0.0f;
    };
    struct Cloud
    {
        Deki2D::SpriteComponent* sprite = nullptr;
        float x = 0.0f;
        float y = 0.0f;
        float size = 1.0f;
    };

    // The sky is past where they are then
    static constexpr float kWordsFrom = 0.78f;

    static Look LookOf(Kind kind);
    Deki::Color ColourOf(Kind kind) const;
    void PutIcon();
    void PutGrains(float seconds);
    void PutClouds(float seconds);

    Deki::Object* m_Icon = nullptr;
    // Where it is in the scene, and the middle of the band the weather is in
    float m_IconX = 0.0f;
    float m_IconY = 0.0f;
    float m_IconSize = 1.0f;
    float m_BandY = 0.0f;
    std::array<Grain, kGrains> m_Grains{};
    std::array<Cloud, kClouds> m_Clouds{};

    Kind m_Kind = Kind::Clouds;
    // Seconds since the page opened, and since the days came
    float m_At = 0.0f;
    float m_DaysAt = 0.0f;
    bool m_CameHours = false;
    bool m_CameDays = false;
    Settle m_Words{ 0.05f, 0.24f };
    Settle m_Hours{ 0.045f, 0.24f };
    Settle m_Days{ 0.035f, 0.24f };
};

}  // namespace Home
