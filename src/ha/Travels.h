#pragma once

// Blinds on their way to where the panel sent them. Many tell Home Assistant
// where they are only once they stop, so the panel reckons where one is from
// how long it took the times before. What Home Assistant says always wins: the
// end is only shown once it said so, and a blind that tells where it is on its
// way is not reckoned at all.

#include "ha/Entity.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class Travels
{
public:
    // One was asked to go to `to` percent. `real` is what Home Assistant said
    // last. Nothing happens to one that does not say where it is.
    void Start(const std::string& id, Entity& shown, const Entity& real, float to);
    // Where one on its way was sent
    std::optional<float> Goal(std::string_view id) const;
    // It was asked to stop: it waits there for what Home Assistant says
    void Stop(std::string_view id, Entity& shown);
    // Somebody sets it by hand
    void Drop(std::string_view id);

    // Whether what Home Assistant says now leaves it on its way, as when it
    // only repeats where the blind was. Otherwise the reckoning is over.
    bool Take(const std::string& id, const Entity& real);
    // Moves those on their way. Whether a whole percent of any changed.
    bool Update(float seconds, Entities& shown);
    // Those Home Assistant said nothing of for too long, as it has them; and
    // all of them, when it would not do what was asked.
    std::vector<std::pair<std::string, Entity>> Late();
    std::vector<std::pair<std::string, Entity>> Refused();

    const Entity* Real(std::string_view id) const;

    // The seconds each needs for the whole way, a line each, to be kept
    void Load(std::string_view text);
    // The same as Home Assistant has it: that wins. What it lacks and the panel
    // knows is news, as if it was just learned.
    void Merge(std::string_view text);
    // The same, once after something was learned
    std::optional<std::string> Learned();

private:
    struct Way
    {
        Entity real;
        float from = 0.0f;
        float to = 0.0f;
        // For this way, not the whole one
        float seconds = 0.0f;
        float since = 0.0f;
        bool stopped = false;
        // Home Assistant says where it is on this way: nothing is reckoned
        bool told = false;
    };

    // Seconds for the whole way: a motor can be slower up than down
    struct Whole
    {
        std::optional<float> opens;
        std::optional<float> closes;
        // It says where it is on its way
        bool tells = false;
    };

    static bool IsLate(const Way& way);
    static std::map<std::string, Whole, std::less<>> Read(std::string_view text);
    float Seconds(std::string_view id, float from, float to) const;
    void Learn(const std::string& id, bool opens, float seconds);

    std::map<std::string, Way, std::less<>> m_Ways;
    std::map<std::string, Whole, std::less<>> m_Whole;
    bool m_Learned = false;
};

}
