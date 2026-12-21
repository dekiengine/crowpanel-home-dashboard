#include "ha/NewDevices.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// FNV-1a
uint32_t NumberOf(std::string_view id)
{
    uint32_t hash = 2166136261u;
    for (const char c : id)
    {
        hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;
    }
    return hash;
}

}

KnownDevices::KnownDevices(std::string_view text)
{
    m_Seen.reserve(text.size() / 8);
    for (size_t at = 0; at + 8 <= text.size(); at += 8)
    {
        uint32_t number = 0;
        const char* first = text.data() + at;
        if (std::from_chars(first, first + 8, number, 16).ptr == first + 8)
        {
            m_Seen.push_back(number);
        }
    }
    std::ranges::sort(m_Seen);
    const auto twice = std::ranges::unique(m_Seen);
    m_Seen.erase(twice.begin(), twice.end());
}

bool KnownDevices::Has(std::string_view id) const
{
    return std::ranges::binary_search(m_Seen, NumberOf(id));
}

bool KnownDevices::Add(std::string_view id)
{
    const uint32_t number = NumberOf(id);
    const auto at = std::ranges::lower_bound(m_Seen, number);
    if (at != m_Seen.end() && *at == number)
    {
        return false;
    }
    m_Seen.insert(at, number);
    return true;
}

std::string KnownDevices::Text() const
{
    std::string text;
    text.reserve(m_Seen.size() * 8);
    for (const uint32_t number : m_Seen)
    {
        text += std::format("{:08x}", number);
    }
    return text;
}

bool CanArrive(const ListedDevice& device)
{
    return Fits(device, Use::Light) || Fits(device, Use::InRoom);
}

std::vector<std::string> TakeNew(const std::vector<std::string>& ids, KnownDevices& known, bool first)
{
    std::vector<std::string> out;
    for (const std::string& id : ids)
    {
        if (known.Add(id) && !first)
        {
            out.push_back(id);
        }
    }
    return out;
}

std::string NewDevicesText(size_t count)
{
    return count == 0 ? std::string() : count == 1 ? std::string("1 new device") : std::format("{} new devices", count);
}

}
