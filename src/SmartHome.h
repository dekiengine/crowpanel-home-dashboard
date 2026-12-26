#pragma once

// The smart home panel. It builds the panel's parts (src/common, home, cards
// and screen), wires them to each other and runs them each frame.
// With no Home Assistant set up it shows the way there (Welcome); with one,
// somebody's own rooms and devices, and nothing that is not theirs.
//
//   home/    the house itself: its rooms (House)
//   cards/   what shows and controls them: the tiles, the inspector beside them with
//            all there is to set on the picked one, the scenes, and what large tiles show
//   screen/  the side menu, the header, the pages, the welcome and Wi-Fi pages, touch
//            feedback and the screen's brightness
//   art/     the picture it is while nobody uses it
//   setup/   the pages where all that is set up, on the panel itself
//   ha/      the link to somebody's own Home Assistant, over net/
//   live/    that home on the rooms and cards
//   common/  colours and helpers, finding objects by name, the clock

#include <deki/Engine.h>

#include "cards/RoomBoard.h"
#include "cards/SceneBar.h"
#include "cards/SceneKeeper.h"
#include "cards/TileSide.h"
#include "art/ArtScreen.h"
#include "common/HomeClock.h"
#include "common/Look.h"
#include "ha/PanelMenu.h"
#include "home/House.h"
#include "live/HomePhotos.h"
#include "live/HomeWatch.h"
#include "live/LiveHome.h"
#include "screen/EditMode.h"
#include "screen/Header.h"
#include "screen/Pages.h"
#include "screen/Rail.h"
#include "screen/RoomLight.h"
#include "screen/ScreenBrightness.h"
#include "screen/ScreenSettings.h"
#include "screen/TouchFeedback.h"
#include "screen/WarningPage.h"
#include "screen/Welcome.h"
#include "screen/WeatherPage.h"
#include "screen/WiFiPage.h"
#include "setup/SetupPage.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace DekiInput
{
struct InputEvent;
}
namespace DekiRendering
{
class CameraComponent;
}

DEKI_CATEGORY("App")
DEKI_DESCRIPTION(
    "The smart home panel, for Home Assistant: a tile for each room, and scenes; inside a room a tile "
    "for each device, with all there is to set on the picked one beside them; pages of all the lights, "
    "heating, blinds and plugs, and of somebody's own, where a tile can be large and show a camera, the "
    "music that plays or the energy of today. A new one shows how to join the Wi-Fi and sign in. Finds its "
    "objects by name in the scene.")
class SmartHome : public Deki::Component
{
public:
    DEKI_TOOLTIP("How fast a room's light fades in and out, per second. Higher is quicker.")
    DEKI_EXPORT
    float fadeSpeed = 6.0f;

    DEKI_TOOLTIP("How bright the screen is at night, when it is to dim, once nobody has touched it for Dim After "
                 "Seconds. A touch brings it back.")
    DEKI_RANGE(0.05f, 1.0f)
    DEKI_EXPORT
    float nightBrightness = 0.3f;

    DEKI_TOOLTIP("Seconds without a touch, at night, before the screen dims or goes off.")
    DEKI_EXPORT
    float dimAfterSeconds = 60.0f;

    ~SmartHome() override;
    void Start() override;
    void Update() override;

private:
    void Wire();
    // Somebody's own home, or the way to it.
    void WireHome(const Home::Parts& parts);
    void WireWelcome(const Home::Parts& parts);
    void UpdateHome(float seconds, const Home::HomeLink::News* news);
    void UpdateWelcome(float seconds);
    // Keeps what was set up, or forgets it, and shows it: the screen starts
    // anew only for another home or something else at the top. False when it could not be
    // kept.
    bool ChangeSetup(const Home::HomeSetup& setup);
    // All that is set on the panel as it came
    bool Reset(const Home::HomeSetup& setup);
    void Refresh();
    void ReadArt();
    void KeepArt();
    void ShowColours();

    void WireBoard(const Home::Parts& parts);
    void OnInput(const DekiInput::InputEvent& event);
    // Nothing lies over the tiles, which can be held and dragged
    bool TilesFree() const;

    // A page of the menu.
    void ShowPage(int page);
    // Changing the panel where it is: everything gets a pencil.
    void WireEdit(const Home::Parts& parts);
    void SetEditing(bool on, bool guide = true);
    // The tiles of the page shown, in their new order and sizes
    void Arrange(const std::vector<Home::RoomBoard::Placed>& tiles);
    void EditTile(const Home::RoomBoard::Edited& edited);
    // Another device for that place on the page shown
    void ReplaceTile(int place);
    // The page as it is now, with what is beside and under its tiles.
    void ShowBoard();
    float ScreenTarget() const;

    // Before all that has something at it
    Home::HomeGate m_Gate;

    // The house.
    Home::House m_House;
    // There is a home set up
    bool m_HasHome = false;
    Home::HomeSetup m_Setup;
    Home::LiveHome m_Live;
    // Not the screen's own: a change of the setup starts the screen anew, and
    // the link to Home Assistant stays up through that
    static Home::HomeLink& Link();
    Home::HomeLink& m_Link = Link();
    Home::HomeWatch m_Watch;
    // What was kept is to be shown, with the next frame
    bool m_Refresh = false;
    // Seconds until the panel starts anew, 0 for not
    float m_RestartIn = 0.0f;

    // The cards.
    Deki::Object* m_InspectorCard = nullptr;
    Deki::Object* m_SceneButtons = nullptr;
    Home::RoomBoard m_Board;
    Home::SceneBar m_Scenes;
    Home::SceneKeeper m_SceneKeeper;

    // The screen.
    Home::HomeClock m_Clock;
    Home::Header m_Header;
    Home::Pages m_Pages;
    Home::WeatherPage m_WeatherPage;
    Home::WarningPage m_WarningPage;
    Home::Rail m_Rail;
    Home::IconArt m_Art;
    Home::EditMode m_Edit;
    // Of m_Menu, the one that shows
    int m_Page = 0;
    // The room they are in, on the page of rooms; -1 for none
    int m_Room = -1;
    Home::PanelMenu m_Menu{ m_Setup };
    Home::TileSide m_Side{ { .live = m_Live,
                             .board = m_Board,
                             .menu = m_Menu,
                             .page = [this] { return static_cast<size_t>(m_Page); },
                             .editing = [this] { return m_Edit.On(); },
                             .sceneEditing = [this] { return m_SceneKeeper.IsOpen(); },
                             .changed = [this] { ShowBoard(); },
                             .replace = [this](int place) { ReplaceTile(place); },
                             .rename =
                                 [this](std::string device, std::string name)
                             {
                                 m_SetupPage.Open({ .at = Home::SetupPage::At::Rename,
                                                    .device = std::move(device),
                                                    .name = std::move(name) });
                             },
                             .addItem =
                                 [this](std::string list, std::string name)
                             {
                                 m_SetupPage.Open({ .at = Home::SetupPage::At::Item,
                                                    .device = std::move(list),
                                                    .name = std::move(name) });
                             } } };
    Home::WiFiPage m_WifiPage;
    Home::Welcome m_Welcome;
    // Seconds the Wi-Fi page still says it went well, on the way to the next step
    float m_JoinedFor = 0.0f;
    // Before those that use it
    Home::Gallery m_Gallery;
    Home::HomePhotos m_Photos;
    Home::ArtSettings m_ArtSettings;
    // As they are kept
    Home::ArtSettings m_KeptArt;
    Home::ScreenSettings m_ScreenSettings;
    Home::ScreenSettings m_KeptScreen;
    Home::ThemeChoice m_Colours;
    Home::ThemeChoice m_KeptColours;
    Home::ArtScreen m_ArtScreen;
    Home::SetupPage m_SetupPage;
    Home::TouchFeedback m_Touch;
    // Seconds since the screen was last touched
    float m_Idle = 0.0f;
    // A finger is on it: what can wait does, for all of it to go with the finger
    bool m_Touching = false;
    // Until the next tile is painted ahead of time
    float m_AheadIn = 0.0f;
    Home::ScreenBrightness m_Screen;
    Home::RoomLight m_RoomLight;
    // Somebody switched the screen off, until the next touch
    bool m_DarkNow = false;

    DekiRendering::CameraComponent* m_Camera = nullptr;
    size_t m_Listener = 0;
};
