#pragma once

// The home's devices as the panel shows them, and what is asked of them. What
// somebody sets shows at once, and for a moment whatever Home Assistant says,
// which can still be from before. A finger on a bar changes it every frame;
// Home Assistant gets it a few times a second, and the last always. What
// Home Assistant says of a level is gone to percent by percent (Glides), and a
// blind that says nothing on its way is reckoned (Travels).

#include "ha/Can.h"
#include "ha/Details.h"
#include "ha/Glides.h"
#include "ha/HomeLink.h"
#include "ha/Travels.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class LiveThings
{
public:
    void Start(HomeLink& link) { m_Link = &link; }

    const Entities& All() const { return m_Shown; }
    const Entity* Find(std::string_view id) const;

    // What Home Assistant says. Whether something shown changed.
    bool Take(const HomeLink::News& news);
    // What the panel works out itself, such as the energy of today.
    void Put(std::string_view id, Entity entity) { m_Shown.insert_or_assign(std::string(id), std::move(entity)); }
    // The same, by itself: it goes back to what Home Assistant says.
    bool Update(float seconds);

    // The home cannot be reached: what it did not answer did not happen, and
    // nothing waits to be sent. All is shown as Home Assistant said it last.
    void LetGo();

    // Lamps, plugs, fans, thermostats...
    void Switch(const std::vector<std::string>& ids, bool on);
    void SetLevel(const std::vector<std::string>& ids, Level level, float percent);
    // The finger let go. A blind is sent only now: its motor would start and
    // stop with every move of the finger.
    void Settle(const std::string& id);
    // Where a blind on its way was sent
    std::optional<float> Goal(std::string_view id) const { return m_Travels.Goal(id); }
    // 0 warm, 1 neutral, 2 cool
    void SetTone(const std::vector<std::string>& ids, int tone);
    // On the lights of `ids` that take a colour
    void SetTint(const std::vector<std::string>& ids, const Swatch& colour);
    void SetTarget(const std::string& id, float degrees);
    void SetMode(const std::string& id, const std::string& mode);
    // All but a lock's, which can want a code (LiveLocks).
    void Do(const std::string& id, Act act);
    // `call` is one of MoveCover's
    void MoveBlind(const std::string& id, Move move, ServiceCall call);

    // How long each blind takes, as Travels keeps it
    void LoadBlinds(std::string_view text) { m_Travels.Load(text); }
    void MergeBlinds(std::string_view text) { m_Travels.Merge(text); }
    std::optional<std::string> LearnedBlinds() { return m_Travels.Learned(); }

private:
    struct Held
    {
        // As Home Assistant has it
        Entity real;
        float left = 0.0f;
        // A switch: let go as soon as Home Assistant has the same state
        bool quick = false;
        // A blind still to be sent: where it was shown before the finger came
        std::optional<float> was{};
    };
    struct Due
    {
        ServiceCall call;
        bool waits = false;
        float left = 0.0f;
    };

    // Asks a blind to go to `to`, and shows it on its way.
    void Go(const std::string& id, float to, ServiceCall call);
    // `change` is what it will be.
    void Hold(const std::string& id, bool quick, const std::function<void(Entity&)>& change);
    // What was asked did not happen. Whether that changed what is shown.
    bool TakeBack();
    // What Home Assistant has, of one that is shown otherwise
    const Entity& RealOf(const std::string& id, const Entity& shown) const;
    // Only the last of those with the same key, a few times a second.
    void Send(const std::string& key, ServiceCall call);

    HomeLink* m_Link = nullptr;
    Entities m_Shown;
    std::map<std::string, Held, std::less<>> m_Held;
    Glides m_Glides;
    Travels m_Travels;
    std::map<std::string, Due, std::less<>> m_Dues;
    // What each thermostat was set to before it was turned off
    std::map<std::string, std::string, std::less<>> m_Modes;
};

}
