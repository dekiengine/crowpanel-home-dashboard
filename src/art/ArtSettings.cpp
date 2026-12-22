#include "art/ArtSettings.h"

#include <algorithm>
#include <format>

namespace Home
{

namespace
{
constexpr size_t kMaxHidden = 200;
constexpr size_t kMaxFrom = 1000;

template <typename T>
T Choice(const JsonView& json, T usual, int count)
{
    const std::optional<double> n = json.Number();
    return n && *n >= 0 && *n < count ? static_cast<T>(static_cast<int>(*n)) : usual;
}

template <size_t N>
int OneOf(const JsonView& json, const std::array<int, N>& choices, int usual)
{
    const std::optional<double> n = json.Number();
    const auto found = n ? std::ranges::find(choices, static_cast<int>(*n)) : choices.end();
    return found != choices.end() ? *found : usual;
}
}

bool ArtSettings::Shows(std::string_view id) const
{
    return !std::ranges::contains(hidden, id);
}

void ArtSettings::Flip(const std::string& id)
{
    if (std::erase(hidden, id) == 0 && hidden.size() < kMaxHidden)
    {
        hidden.push_back(id);
    }
}

std::string InWords(int minutes)
{
    const auto of = [](int n, std::string_view what) { return std::format("{} {}{}", n, what, n == 1 ? "" : "s"); };
    return minutes >= 1440 ? of(minutes / 1440, "day") : minutes >= 60 ? of(minutes / 60, "hour") : of(minutes, "minute");
}

std::string ToJson(const ArtSettings& settings)
{
    std::string out = std::format(
        R"({{"on":{},"after":{},"every":{},"mat":{},"light":{},"night":{},"clock":{},"from":{},"from_name":{},"hidden":[)",
        settings.on, settings.afterMinutes, settings.everyMinutes, static_cast<int>(settings.mat),
        static_cast<int>(settings.light), static_cast<int>(settings.night), settings.clock, JsonQuote(settings.from),
        JsonQuote(settings.fromName));
    for (size_t i = 0; i < settings.hidden.size(); ++i)
    {
        out += (i > 0 ? "," : "") + JsonQuote(settings.hidden[i]);
    }
    return out + "]}";
}

ArtSettings ArtFromJson(const JsonView& json, const ArtSettings& usual)
{
    ArtSettings out = usual;
    out.on = json["on"].Bool(usual.on);
    out.afterMinutes = OneOf(json["after"], kArtAfter, usual.afterMinutes);
    out.everyMinutes = OneOf(json["every"], kArtEvery, usual.everyMinutes);
    out.mat = Choice(json["mat"], usual.mat, 3);
    out.light = Choice(json["light"], usual.light, 3);
    out.night = Choice(json["night"], usual.night, 3);
    out.clock = json["clock"].Bool(usual.clock);
    if (std::string from = json["from"].Text(); from.size() < kMaxFrom)
    {
        out.from = std::move(from);
        out.fromName = json["from_name"].Text();
    }
    json["hidden"].ForEachItem(
        [&out](const JsonView& id)
        {
            if (std::string text = id.Text(); !text.empty() && out.hidden.size() < kMaxHidden)
            {
                out.hidden.push_back(std::move(text));
            }
        });
    return out;
}

}
