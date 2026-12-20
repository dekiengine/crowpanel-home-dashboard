#pragma once

// Finds the Home Assistants in the home network, so that nobody has to know
// an address: they answer to the question who is one (mDNS, RFC 6762).

#include <atomic>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

struct FoundHome
{
    // As its owner called it, such as "Home"
    std::string name;
    // "http://192.168.1.20:8123"
    std::string server;

    bool operator==(const FoundHome&) const = default;
};

// The question, as it goes out.
std::string FindQuestion();
// Reads an answer that came from the address `from`. False when it is none of
// a Home Assistant's.
bool ReadFound(std::string_view packet, const std::string& from, FoundHome& home);

// Asks, and listens for some seconds.
std::vector<FoundHome> FindHomes(const std::atomic<bool>& stop);

}
