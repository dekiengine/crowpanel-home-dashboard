#pragma once

// The weather to come, as Home Assistant has it from the weather service the
// home uses: by the hour and by the day. Text in, text out, so tests/ can
// check it.

#include "net/Json.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

struct ForecastStep
{
    // Seconds since 1970, its start
    int64_t at = 0;
    // "sunny", "rainy"...
    std::string condition{};
    // The highest of a day
    std::optional<float> degrees{};
    // The lowest of a day
    std::optional<float> low{};
    // How likely rain is, 0 to 100; not every service says
    std::optional<float> chance{};
    // How much, in the home's unit
    std::optional<float> rain{};

    bool operator==(const ForecastStep&) const = default;
};

// What came of one of the two.
struct ForecastNews
{
    bool daily = false;
    std::vector<ForecastStep> steps{};
    // The service has none of that kind
    bool none = false;

    bool operator==(const ForecastNews&) const = default;
};

// A subscription: told at once, and again as it changes.
std::string ForecastMessage(int id, std::string_view weather, bool daily);
ForecastNews ReadForecast(const JsonView& event, bool daily);

// "Partly cloudy", and the icon for it by name.
std::string SkyWords(std::string_view condition);
std::string_view SkyIcon(std::string_view condition);
// "40%", or "1.2 mm" where the service says only how much; empty for dry.
std::string RainText(const ForecastStep& step, std::string_view unit);

}
