#pragma once
// Gives a device another name in Home Assistant itself: the panel shows
// Home Assistant's names, so that is where one is changed.

#include <atomic>
#include <string>
#include <string_view>

namespace Home
{

// The device behind `entity` where its name comes from that one, else the
// entity. Empty when it is done; else why not, in words for the screen.
std::string RenameInHome(const std::string& server, const std::string& token, const std::string& entity,
                         const std::string& name, const std::atomic<bool>& stop);

// "Bedside lamp" for "Bedside lamp Light": Home Assistant adds the kind to a
// device's name where the device has nothing else to say. Left alone where
// one word would remain ("Night Light").
std::string_view WithoutKind(std::string_view name, std::string_view entity);

}
