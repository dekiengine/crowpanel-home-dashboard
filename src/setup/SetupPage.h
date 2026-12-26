#pragma once

// Setting the panel up, all on the panel: finding Home Assistant and signing
// in to it, and then which rooms, devices, menu and buttons the panel shows.
//
// It is a stack of small screens (SetupScreens). Every change is made to a
// copy of the setup (SetupState), which is kept with "Done" and forgotten with
// "Cancel". The screens of each part of it are a class of their own; this one
// opens and closes it, and has the first screens, which lead to them.

#include "art/ArtSettings.h"
#include "art/Gallery.h"
#include "common/IconArt.h"
#include "common/Parts.h"
#include "ha/HomeLink.h"
#include "ha/HomeSetup.h"
#include "ha/Warnings.h"
#include "live/HomePhotos.h"
#include "live/LiveLocks.h"
#include "setup/ArtScreens.h"
#include "setup/ScreenScreens.h"
#include "setup/CardScreens.h"
#include "setup/ColourScreens.h"
#include "setup/DevicePicker.h"
#include "setup/ItemScreen.h"
#include "setup/LockCodeScreen.h"
#include "setup/MenuScreens.h"
#include "setup/PlaceScreens.h"
#include "setup/RoomScreens.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"
#include "setup/SignInScreens.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class TouchFeedback;

class SetupPage
{
public:
    struct Events
    {
        // Keep this; one without a server is to be forgotten. False when it
        // could not be kept.
        std::function<bool(const HomeSetup&)> save;
        // Show the page, or put it away
        std::function<void(bool)> show;
        // The Wi-Fi page; the settings open again after it
        std::function<void()> wifi;
        // How to change the panel, to read; the settings open again after it
        std::function<void()> guide;
        // New devices the panel has no room for (HomeWatch): their ids
        std::function<const std::vector<std::string>&()> waiting;
        // Somebody saw those, and placed the ones they wanted
        std::function<void()> seen;
        // The panel shows how the home was: it cannot be reached
        std::function<bool()> rests;
        // Water, smoke or gas somebody saw, and that goes on
        std::function<std::vector<Warning>()> warnings;
        // That again, over the whole screen
        std::function<void()> warn;
        // Keep this setup, and all that is set on the panel as it came. False
        // when it could not be kept.
        std::function<bool(const HomeSetup&)> reset;
        // The picture, at once
        std::function<void()> art;
        // The screen off, until a touch
        std::function<void()> dark;
        // The panel in other colours, at once
        std::function<void()> colours;
    };

    // `setup`: what the panel runs on. It is read whenever the page opens.
    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, HomeLink& link, const HomeSetup& setup,
              Gallery& gallery, ArtSettings& artSettings, HomePhotos& photos, ScreenSettings& screen,
              ThemeChoice& colours, Events events);

    // Where to open it: at one of the lists, or at the one thing somebody
    // tapped to change (EditMode), and then it closes after that.
    enum class At
    {
        // Connecting, or all the panel shows
        Main,
        // All there is to set, and two parts of it
        Settings,
        Connection,
        Help,
        // What is on the menu, one page of it, and a new one
        Menu,
        Page,
        NewPage,
        // The rooms, which are the page "Home"
        Rooms,
        // What shows on a page of the menu
        Add,
        // One room, the blinds, one blind
        Room,
        Blinds,
        Blind,
        // Another device in the place of one on a page of somebody's own
        ReplaceDevice,
        // Another name for a device, in Home Assistant; nothing else
        Rename,
        // Something more on a to-do list; nothing else
        Item,
        // What came to the home since somebody last looked
        New,
        // All that wants to be seen to: what the bell opens
        Notices,
    };
    struct Where
    {
        At at = At::Main;
        // The room, the blind, or the device's place on its page
        int index = 0;
        // The page, as the menu shows it
        MenuPage page{};
        // For another name, and for a to-do list: the entity, and the name it has
        std::string device{};
        std::string name{};
    };
    void Open(Where where);
    void Open(At at) { Open(Where{ .at = at }); }
    void Close();
    bool IsOpen() const { return m_Open; }

    // It opens to take the code of a lock, and stays until that one is right or
    // nobody types it.
    void AskLockCode(LiveLocks::Pad::Ask ask);
    void CodeWrong(std::string_view why) { m_Code.Wrong(why); }
    void CodeRight() { m_Code.Right(); }

    // An answer to what it asked of the link.
    void Take(SetupAnswer answer);
    void Take(const std::vector<CallAnswer>& answers);
    // Each frame. `network`: this device is in one.
    void Update(float seconds, bool network);

private:
    // Its copy of the setup, from what the panel runs on
    void Begin();
    void GoTo(const Where& where);
    void Save();
    // "Done" at the same place on every list
    void Dress(SetupView& view);
    // The buttons of the first screen: "Done", and "Cancel" once something changed
    void CloseButtons(SetupView& view);
    void ShowMain(SetupView& view);
    void ShowNew(SetupView& view);
    // The new devices, each to choose where it shows
    std::vector<SetupLine> NewLines();
    void ShowNotices(SetupView& view);
    // All there is to set, in five parts
    void ShowSettings(SetupView& view);
    void ShowScreen(SetupView& view);
    void ShowWarnings(SetupView& view);
    void ShowConnection(SetupView& view);
    void ShowHelp(SetupView& view);
    SetupLine SignInLine();
    void GoOn(std::function<void()> to);
    // The panel as on its first day, with the same Wi-Fi and home
    void Reset();
    // How the link is, under the button that opens this
    void ShowStatus();

    Events m_Events;
    const HomeSetup* m_Setup = nullptr;
    HomeLink* m_Link = nullptr;
    bool m_Open = false;
    // How the link was last frame
    LinkState m_LinkWas = LinkState::Off;
    // And how many warnings went on
    size_t m_WarningsWere = 0;

    SetupScreens m_Screens;
    SetupState m_State;
    DevicePicker m_Picker{ m_Screens, m_State };
    SignInScreens m_SignIn{ m_Screens, m_State };
    RoomScreens m_Rooms{ m_Screens, m_State, m_Picker };
    MenuScreens m_Menu{ m_Screens, m_State, m_Picker,
                        [this] { m_Screens.Push([this](SetupView& view) { m_Rooms.ShowRooms(view); }); } };
    CardScreens m_Cards{ m_Screens, m_State, m_Picker };
    PlaceScreens m_Places{ m_Screens, m_State, m_Menu };
    ArtScreens m_Art{ m_Screens };
    ScreenScreens m_Screen{ m_Screens };
    ColourScreens m_Colours{ m_Screens };
    LockCodeScreen m_Code{ m_Screens };
    ItemScreen m_Item{ m_Screens };

    Deki2D::TextComponent* m_Status = nullptr;
    Deki::Object* m_OpenButton = nullptr;
};

}
