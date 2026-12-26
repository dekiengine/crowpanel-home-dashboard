#pragma once

// Somebody's own home on the panel: it takes what Home Assistant says to the
// rooms and tiles, and what is done on the panel to Home Assistant. What is
// not set up says so or is not there.

#include "cards/SceneBar.h"
#include "ha/Details.h"
#include "ha/HomeLink.h"
#include "ha/Kept.h"
#include "ha/Reach.h"
#include "ha/Warnings.h"
#include "home/House.h"
#include "live/HomePictures.h"
#include "live/LiveDoor.h"
#include "live/LiveFaces.h"
#include "live/LiveLists.h"
#include "live/LiveLocks.h"
#include "live/LiveStills.h"
#include "live/LiveThings.h"
#include "live/LiveTiles.h"
#include "live/LiveVacuum.h"
#include "screen/Header.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Home
{

class LiveHome
{
public:
    struct Panel
    {
        House& house;
        SceneBar& scenes;
        Header& header;
        const IconArt& art;
        TouchFeedback& touch;
        HomeGate& gate;
    };

    // The house has its rooms from here on.
    // `pad`: for the locks that want a code. `changed`: a room is not as it was.
    void Start(const Parts& parts, const Panel& panel, HomeLink& link, const HomeSetup& setup, LiveLocks::Pad pad,
               std::function<void(int room)> changed);
    // Other rooms and devices, with the same at the top (SameTop).
    void Change(const HomeSetup& setup);
    // `news`: from the link, when there is some. `network`: the panel is in its
    // Wi-Fi.
    void Update(float seconds, const HomeLink::News* news, bool network, const HomeClock& clock);
    // The home cannot be reached: what shows is how it was.
    bool Rests() const { return m_Reach.Rests(); }
    // To somebody who just touched what cannot be done now; else empty
    std::string Refusal() const { return m_Reach.Telling() ? m_Reach.Says() : std::string(); }
    // The weather outside, once it is known
    const Entity* Weather() const { return Find(m_Setup.weather); }
    const std::string& WeatherId() const { return m_Setup.weather; }
    // Water, smoke or gas at home
    Warnings& Warned() { return m_Warnings; }
    // How many new devices wait for a place: the header says so
    void SetWaiting(size_t count) { m_Waiting = count; }

    // The page shown has these.
    void ShowTiles(std::vector<Spot> spots) { m_Tiles.Show(std::move(spots), Clock()); }
    // `changed` from here on: one is not as it was.
    void OnTiles(std::function<void()> changed) { m_TilesChanged = std::move(changed); }
    // `moved` from here on: what can be set is to be shown where it is again,
    // wherever a finger left it.
    void OnMoved(std::function<void()> moved) { m_Moved = std::move(moved); }
    void TapTile(int tile);
    const std::vector<Spot>& Spots() const { return m_Tiles.Spots(); }
    const std::vector<ThingState>& Tiles() const { return m_Tiles.Things(); }
    Details DetailsFor(int tile) const;
    // What the inspector sets on one
    void SwitchTile(int tile, bool on);
    void SetLevel(int tile, Level level, float percent);
    // The finger let go of the bar
    void Settle(int tile);
    void SetTone(int tile, int tone);
    void SetTint(int tile, const Swatch& colour);
    void SetTarget(int tile, float degrees);
    void SetMode(int tile, const std::string& mode);
    void Do(int tile, Act act);

    // A room's lights, as one
    void SwitchLights(int room, bool on);
    void MoveBlinds(bool open);
    // What the cameras see (LiveStills)
    LiveStills& Stills() { return m_Stills; }
    // What the large tiles show (LiveFaces)
    LiveFaces& Faces() { return m_Faces; }
    // What the inspector lists (LiveLists)
    LiveLists& Lists() { return m_Lists; }

    // The scene on button `i`.
    void RunScene(int i);
    const std::vector<ScenePlan>& Scenes() const { return m_Setup.scenes; }
    // The buttons changed on the panel.
    void SetScenes(std::vector<ScenePlan> scenes);
    // The devices of `part` as they are now, for a scene.
    std::vector<KeptState> Keep(Part part) const { return KeepNow(m_Setup, m_Things.All(), part); }

private:
    // Seconds since 1970, once this device's clock is set.
    static std::optional<double> Clock();
    void Take(const HomeLink::News& news);
    void ShowRooms();
    void TakeDay(const EnergyDay& day);
    void ShowWeather();
    void ShowNotice();
    // Whether the home gets what somebody does now. If not the panel says so,
    // and shows what is.
    bool Gets();
    void Rest(bool rests);
    // The gate follows the link at once, before anything looks different: what
    // changes the home is shut as soon as it cannot be reached.
    void MindGate();
    // What somebody did on a large tile
    void OnFace(const FaceAct& act);
    void WorkFrontDoor();
    const Entity* Find(std::string_view id) const { return m_Things.Find(id); }
    // Somebody set something: the panel shows it at once.
    void Changed();

    HomeSetup m_Setup;
    LiveThings m_Things;
    Warnings m_Warnings;
    Reach m_Reach;
    bool m_Resting = false;
    HomeLink* m_Link = nullptr;
    std::optional<Panel> m_Panel;
    std::function<void(int)> m_Changed;
    LiveTiles m_Tiles;
    std::function<void()> m_TilesChanged;
    std::function<void()> m_Moved;
    LiveLocks m_Locks;
    LiveLists m_Lists;
    // On a tile
    LiveLists m_Todo;
    LiveDoor m_Door;
    HomePictures m_Pictures;
    LiveFaces m_Faces;
    LiveStills m_Stills;
    LiveVacuum m_Vacuum;
    // Home Assistant did not do something: seconds it is still said
    float m_Refused = 0.0f;
    // New devices that wait for a place (HomeWatch)
    size_t m_Waiting = 0;
    bool m_NoteRead = false;
    float m_SceneLit = 0.0f;
    // Seconds the front door still waits for the second tap
    float m_DoorAsks = 0.0f;
};

}
