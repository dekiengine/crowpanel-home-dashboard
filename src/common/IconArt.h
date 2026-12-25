#pragma once

// The icons that are picked while the panel runs, by name ("bulb", "leaf"...).
// The scene has each once, not shown, and its picture is lent to the sprites
// that are (gen_scene.py).

#include "SpriteComponent.h"
#include "common/Parts.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace Home
{

class IconArt
{
public:
    static constexpr size_t kCount = 59;
    // The rest are not for somebody to pick
    static constexpr size_t kToPick = 36;
    static constexpr std::string_view NameOf(size_t icon) { return kNames[icon]; }

    void Wire(const Parts& parts)
    {
        for (size_t i = 0; i < kNames.size(); ++i)
        {
            m_Art[i] = parts.Get<Deki2D::SpriteComponent>("Art " + std::string(kNames[i]));
        }
    }

    // `sprite` shows the icon; one nobody knows is a star.
    void Put(Deki2D::SpriteComponent* sprite, std::string_view icon) const
    {
        const auto found = std::ranges::find(kNames, icon);
        const Deki2D::SpriteComponent* art = m_Art[found != kNames.end() ? found - kNames.begin() : kStar];
        if (sprite && art && sprite->sprite.guid != art->sprite.guid)
        {
            sprite->sprite = art->sprite;
        }
    }

private:
    // The same as ICON_ART in gen_scene.py
    static constexpr std::array<std::string_view, kCount> kNames{
        "house",     "bulb",   "flame", "blinds", "plug",   "fan",    "dots",     "star",   "leaf",    "car",
        "door",      "window", "lock",  "unlock", "shield", "camera", "person",   "washer", "tv",      "film",
        "play",      "pause",  "bell",  "drop",   "thermo", "gauge",  "bolt",     "solar",  "sun",     "moon",
        "cloud_sun", "wind",   "snow",  "vacuum", "wifi",   "spark",  "close",    "plus",   "picture", "pencil",
        "up",        "down",   "stop",  "prev",   "next",   "power",  "calendar", "list",   "check",   "forward",
        "back",      "cloud",  "rain",  "clock",  "help",   "again",  "brush",    "rooms",  "away",
    };
    static constexpr size_t kStar = 7;
    static_assert(kNames[kStar] == "star");

    std::array<Deki2D::SpriteComponent*, kNames.size()> m_Art{};
};

}
