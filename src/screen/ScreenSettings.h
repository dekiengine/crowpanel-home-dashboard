#pragma once

// How bright the screen is by day and at night, as somebody set it.

#include "net/Json.h"

#include <array>
#include <string>

namespace Home
{

struct ScreenSettings
{
    enum class Light
    {
        Full,
        Medium,
        Soft,
        // By the light in the room, as the panel's camera sees it
        Room,
    };
    // Once nobody has touched it for a while
    enum class Night
    {
        // As by day
        Same,
        Dim,
        Off,
    };

    Light light = Light::Full;
    Night night = Night::Dim;
    // Hours of the clock; the night may go over midnight
    int from = 22;
    int until = 6;

    bool IsNight(int hour) const;

    bool operator==(const ScreenSettings&) const = default;
};

// What there is to choose from
inline constexpr std::array kNightFrom{ 19, 20, 21, 22, 23, 0, 1, 2 };
inline constexpr std::array kNightUntil{ 4, 5, 6, 7, 8, 9, 10, 11 };

// "22:00"
std::string HourInWords(int hour);

std::string ToJson(const ScreenSettings& settings);
// What makes no sense is as in `usual`.
ScreenSettings ScreenFromJson(const JsonView& json, const ScreenSettings& usual);

// How bright a room is, from a picture of it: `average` is how bright that is,
// 0 to 1, taken over `lines` of the sensor's at `gain`. In stops: one more is
// twice the light. 0 is a dark room.
float RoomStops(float average, float lines, float gain);
// How bright the screen is to be there, 0 to 1
float ScreenInRoom(float stops);

}
