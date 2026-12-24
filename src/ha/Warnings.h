#pragma once

// What somebody must know at once: water where none should be, smoke, gas. It
// goes by the sensors for those that Home Assistant has. A warning stays until
// somebody has seen it, also when it is over by then; one that was seen and
// goes on is told in the header.

#include "ha/Entity.h"
#include "ha/HomeSetup.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// The worst first
enum class Danger : uint8_t
{
    Smoke,
    Monoxide,
    Gas,
    Water,
};
// What a sensor of that class warns of; nothing for the other sensors.
std::optional<Danger> DangerOf(std::string_view id, std::string_view cls);
// "Water leak"
std::string_view DangerWord(Danger danger);
// What to do about it
std::string_view DangerAdvice(Danger danger);
// As IconArt has them
std::string_view DangerIcon(Danger danger);

struct Warning
{
    std::string entity;
    Danger danger = Danger::Smoke;
    // "Kitchen"; empty for a sensor in no room
    std::string room;
    // The sensor's own
    std::string name;
    // The time it began, as the clock had it; empty when it was so already
    // when the panel looked first
    std::string since;
    // The sensor says it still is
    bool on = true;
    bool seen = false;

    bool operator==(const Warning&) const = default;
};

class Warnings
{
public:
    // Looks at the setup's sensors as they are now. `time`: what the clock says.
    void Look(const HomeSetup& setup, const Entities& entities, const std::string& time);
    // What goes on, new ones before those somebody saw and the worst of them
    // first, and then what is over. None when all were seen
    std::vector<Warning> ToShow() const;
    // Seen, but still so
    bool GoesOn() const;
    // Those, the worst first
    std::vector<Warning> Ongoing() const;
    // Somebody saw them all: what is over is gone
    void See();
    // They want to see again what goes on
    void ShowAgain();
    // "Water leak: Kitchen", for the header; empty for none that goes on
    std::string Notice() const;

private:
    // In Danger's order, the newest of each last
    std::vector<Warning> m_All;
    // Sensors that said there is nothing: when one warns after that, the panel
    // knows since when
    std::vector<std::string> m_Quiet;
};

}  // namespace Home
