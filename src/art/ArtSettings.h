#pragma once

// How the panel looks while nobody uses it: a picture on the wall, as somebody
// set it.

#include "net/Json.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

struct ArtSettings
{
    // What is round the picture
    enum class Mat
    {
        None,
        White,
        Dark,
    };
    enum class Light
    {
        Soft,
        Medium,
        Full,
    };
    enum class Night
    {
        // As by day
        Same,
        Dim,
        Off,
    };

    bool on = false;
    // Without a touch, until it shows
    int afterMinutes = 5;
    // Until the next picture; 0 to stay with one
    int everyMinutes = 30;
    Mat mat = Mat::None;
    Light light = Light::Medium;
    Night night = Night::Dim;
    bool clock = false;
    // Where the pictures come from: empty for Home Assistant's photos when it
    // has any, else the panel's; kFromPanel for those only; or a folder of
    // Home Assistant's Media, by its id, with its name
    std::string from{};
    std::string fromName{};
    // The pictures left out, by id: a new one is in by itself
    std::vector<std::string> hidden{};

    bool Shows(std::string_view id) const;
    void Flip(const std::string& id);

    bool operator==(const ArtSettings&) const = default;
};

inline constexpr std::string_view kFromPanel = "panel";

// What there is to choose from
inline constexpr std::array kArtAfter{ 1, 2, 5, 10, 30, 60 };
inline constexpr std::array kArtEvery{ 1, 5, 30, 60, 1440, 0 };

// "5 minutes", "1 hour", "1 day"
std::string InWords(int minutes);

std::string ToJson(const ArtSettings& settings);
// What makes no sense is as in `usual`.
ArtSettings ArtFromJson(const JsonView& json, const ArtSettings& usual);

}
