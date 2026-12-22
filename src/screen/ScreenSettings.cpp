#include "screen/ScreenSettings.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

namespace Home
{

namespace
{
template <size_t N>
int OneOf(const JsonView& json, const std::array<int, N>& choices, int usual)
{
    const std::optional<double> n = json.Number();
    return n && std::ranges::contains(choices, static_cast<int>(*n)) ? static_cast<int>(*n) : usual;
}

template <typename T>
T Choice(const JsonView& json, T usual, int count)
{
    const std::optional<double> n = json.Number();
    return n && *n >= 0 && *n < count ? static_cast<T>(static_cast<int>(*n)) : usual;
}
}

bool ScreenSettings::IsNight(int hour) const
{
    return from < until ? hour >= from && hour < until : hour >= from || hour < until;
}

std::string HourInWords(int hour)
{
    return std::format("{}:00", hour);
}

std::string ToJson(const ScreenSettings& settings)
{
    return std::format(R"({{"light":{},"night":{},"from":{},"until":{}}})", static_cast<int>(settings.light),
                       static_cast<int>(settings.night), settings.from, settings.until);
}

ScreenSettings ScreenFromJson(const JsonView& json, const ScreenSettings& usual)
{
    return { .light = Choice(json["light"], usual.light, 4),
             .night = Choice(json["night"], usual.night, 3),
             .from = OneOf(json["from"], kNightFrom, usual.from),
             .until = OneOf(json["until"], kNightUntil, usual.until) };
}

float RoomStops(float average, float lines, float gain)
{
    // What the sensor gives at the most lines and gain in a dark room
    constexpr float kDark = 5.0e-7f;
    return std::max(0.0f, std::log2(std::max(average, 1.0e-4f) / std::max(lines * gain, 1.0f) / kDark));
}

float ScreenInRoom(float stops)
{
    constexpr float kLeast = 0.12f;
    // As bright as it goes from here on: a room by a window, by day
    constexpr float kBright = 11.0f;
    return kLeast + (1.0f - kLeast) * std::clamp(stops / kBright, 0.0f, 1.0f);
}

}
