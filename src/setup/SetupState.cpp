#include "common/Compact.h"

#include "setup/SetupState.h"

#include "ha/Places.h"
#include "ha/Thing.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

void SetupState::Read(std::string list)
{
    if (!draft.grid.empty() || !draft.solar.empty())
    {
        list += std::format("\nE\t{}\tEnergy today\t\tenergy\t", kEnergyToday);
    }
    list += std::format("\nE\t{}\tClock and weather\t\t\t\nE\t{}\tScenes\t\t\t", kClockTile, kScenesTile);
    home = HomeList(std::move(list));
}

void SetupState::Clear()
{
    fresh.clear();
    freshSeen = false;
    kept = {};
    draft = {};
    home = {};
    added.clear();
}

std::string SetupState::NameOf(const std::string& id) const
{
    if (const size_t meters = MetersOf(id).size(); meters > 1)
    {
        return std::format("{} meters", meters);
    }
    if (id.empty())
    {
        return "None";
    }
    const ListedDevice* device = home.Find(id);
    return device ? NameOf(*device) : Nice(std::string_view(id).substr(id.find('.') + 1));
}

std::string SetupState::NameOf(const ListedDevice& device) const
{
    // Home Assistant had no name for it: the id stands in
    return device.name == device.id ? Nice(device.id.substr(device.id.find('.') + 1)) : std::string(device.name);
}

std::string SetupState::NamesOf(const std::vector<std::string>& ids) const
{
    return ids.empty()       ? std::string("None")
           : ids.size() == 1 ? NameOf(ids[0])
                             : std::format("{} and {} more", NameOf(ids[0]), ids.size() - 1);
}

std::string SetupState::NoteOf(const ListedDevice& device) const
{
    const std::string_view room = home.RoomOf(device);
    const std::string_view kind = KindWord(device.id, device.cls);
    std::string out = room.empty() ? std::string(kind) : std::format("{} · {}", room, kind);
    const bool twin = std::ranges::any_of(home.Devices(),
                                          [&device, kind](const ListedDevice& other)
                                          {
                                              return other.id != device.id && other.name == device.name &&
                                                     other.room == device.room && KindWord(other.id, other.cls) == kind;
                                          });
    return twin ? std::format("{} · {}", out, device.id) : out;
}

std::vector<MenuPage> SetupState::MenuNow() const
{
    return draft.menu.empty() ? PlainMenu() : draft.menu;
}

std::vector<MenuPage>& SetupState::Menu()
{
    draft.menu = MenuNow();
    return draft.menu;
}

size_t SetupState::PlaceInMenu(const MenuPage& shown) const
{
    const std::vector<MenuPage> menu = MenuNow();
    const auto found = std::ranges::find(menu, shown, Dressed);
    return found == menu.end() ? 0 : static_cast<size_t>(found - menu.begin());
}

}
