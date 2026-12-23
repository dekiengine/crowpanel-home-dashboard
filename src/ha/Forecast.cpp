#include "ha/Forecast.h"

#include "ha/Entity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace Home
{

namespace
{
// Two days by the hour, ten by the day: the page shows fewer
constexpr size_t kMostSteps = 48;

std::optional<float> Real(const JsonView& value)
{
    const std::optional<double> number = value.Number();
    return number ? std::optional(static_cast<float>(*number)) : std::nullopt;
}

struct Sky
{
    std::string_view condition;
    std::string_view words;
    std::string_view icon;
};
// All that Home Assistant has
constexpr std::array<Sky, 15> kSkies{ {
    { "clear-night", "Clear", "moon" },
    { "cloudy", "Cloudy", "cloud" },
    { "exceptional", "Unusual weather", "cloud" },
    { "fog", "Fog", "cloud" },
    { "hail", "Hail", "rain" },
    { "lightning", "Thunder", "bolt" },
    { "lightning-rainy", "Thunderstorm", "bolt" },
    { "partlycloudy", "Partly cloudy", "cloud_sun" },
    { "pouring", "Heavy rain", "rain" },
    { "rainy", "Rain", "rain" },
    { "snowy", "Snow", "snow" },
    { "snowy-rainy", "Sleet", "snow" },
    { "sunny", "Sunny", "sun" },
    { "windy", "Windy", "wind" },
    { "windy-variant", "Windy and cloudy", "wind" },
} };

const Sky* SkyOf(std::string_view condition)
{
    const auto sky = std::ranges::find(kSkies, condition, &Sky::condition);
    return sky != kSkies.end() ? &*sky : nullptr;
}
}

std::string ForecastMessage(int id, std::string_view weather, bool daily)
{
    return std::format(
        "{{\"id\":{},\"type\":\"weather/subscribe_forecast\",\"entity_id\":{},\"forecast_type\":\"{}\"}}", id,
        JsonQuote(weather), daily ? "daily" : "hourly");
}

ForecastNews ReadForecast(const JsonView& event, bool daily)
{
    ForecastNews out{ .daily = daily };
    event["forecast"].ForEachItem(
        [&out](const JsonView& one)
        {
            const std::optional<double> at = ReadTime(one["datetime"].Text());
            if (!at || out.steps.size() >= kMostSteps)
            {
                return;
            }
            out.steps.push_back({ .at = static_cast<int64_t>(*at),
                                  .condition = one["condition"].Text(),
                                  .degrees = Real(one["temperature"]),
                                  .low = Real(one["templow"]),
                                  .chance = Real(one["precipitation_probability"]),
                                  .rain = Real(one["precipitation"]) });
        });
    return out;
}

std::string SkyWords(std::string_view condition)
{
    const Sky* sky = SkyOf(condition);
    return sky ? std::string(sky->words) : std::string();
}

std::string_view SkyIcon(std::string_view condition)
{
    const Sky* sky = SkyOf(condition);
    return sky ? sky->icon : "cloud";
}

std::string RainText(const ForecastStep& step, std::string_view unit)
{
    if (step.chance)
    {
        const long percent = std::lround(*step.chance / 5.0f) * 5;
        return percent > 0 ? std::format("{}%", percent) : std::string();
    }
    // Less than that wets nobody
    return step.rain && *step.rain >= 0.1f ? std::format("{:.1f} {}", *step.rain, unit.empty() ? "mm" : unit)
                                           : std::string();
}

}
