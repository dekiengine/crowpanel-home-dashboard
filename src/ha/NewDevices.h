#pragma once

// What came to the home since the panel last looked, and is in no room there:
// the panel says so once, so that somebody can give it a page or hide it.
// Every device the panel ever saw is remembered, as a number made of its id,
// which is four bytes for each.

#include "ha/HomeList.h"
#include "ha/HomeSetup.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class KnownDevices
{
public:
    KnownDevices() = default;
    // As Text() wrote it
    explicit KnownDevices(std::string_view text);

    bool Has(std::string_view id) const;
    // Whether it was not there
    bool Add(std::string_view id);
    bool Empty() const { return m_Seen.empty(); }
    size_t Count() const { return m_Seen.size(); }
    std::string Text() const;

private:
    // In order
    std::vector<uint32_t> m_Seen;
};

// Whether the panel takes it up by itself: lights and what else a room has to
// switch or work. Not what a device brings along to set it up or to read:
// buttons, numbers, selects, sensors.
bool CanArrive(const ListedDevice& device);

// Those of `ids` the panel never saw before; all are known after it. `first`:
// the panel never looked before, and nothing of what is there is new.
std::vector<std::string> TakeNew(const std::vector<std::string>& ids, KnownDevices& known, bool first);

// "1 new device", "3 new devices"
std::string NewDevicesText(size_t count);

}
