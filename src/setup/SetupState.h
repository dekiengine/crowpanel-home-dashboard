#pragma once

// What the setup changes while it is open: a copy of the setup, which is kept
// with "Done" and forgotten with "Cancel", and the home's devices as Home
// Assistant lists them, to pick from.

#include "ha/HomeList.h"
#include "ha/HomeSetup.h"

#include <string>
#include <vector>

namespace Home
{

struct SetupState
{
    // As it was when the setup opened, and as it is now
    HomeSetup kept{};
    HomeSetup draft{};
    HomeList home{};
    // What came to the home and nobody has looked at yet: ids (HomeWatch)
    std::vector<std::string> fresh{};
    // Somebody saw those since the setup opened
    bool freshSeen = false;
    // What was added last, to say so
    std::string added{};
    // Gives a device another name in Home Assistant: its entity, and the name
    // it has now (SetupPage)
    std::function<void(std::string, std::string)> rename{};
    // Home Assistant cannot be reached: it gives no names now
    bool away = false;
    // What a row for that says under it
    std::string RenameNote() const
    {
        return away ? "Can't reach your home right now" : "Changes its name in Home Assistant";
    }

    bool Changed() const { return !(draft == kept); }
    // The home, as Home Assistant wrote it (kListTemplate), and with the energy
    // of today among its devices when the meters for it are picked.
    void Read(std::string list);
    // Nothing of it: the setup is closed. A large home's list is half a
    // megabyte.
    void Clear();

    // "Sofa lamp"; made from the id of one with no name, or that Home
    // Assistant does not list ("Bed light" of "light.bed_light")
    std::string NameOf(const std::string& id) const;
    std::string NameOf(const ListedDevice& device) const;
    // "Sofa lamp and 2 more"
    std::string NamesOf(const std::vector<std::string>& ids) const;
    // Under its name, in plain words: "Living room · Light". Its id only to
    // tell it from another of the same name in the same room.
    std::string NoteOf(const ListedDevice& device) const;

    // The menu as it shows now, the panel's own if nobody arranged it
    std::vector<MenuPage> MenuNow() const;
    // The menu to change: the panel's own is written down first
    std::vector<MenuPage>& Menu();
    // Where a page as the menu shows it is in it
    size_t PlaceInMenu(const MenuPage& shown) const;
};

}
