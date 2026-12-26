#pragma once

// What a tile shows when it is made larger, for the devices that have more to
// show than their name: a music player, the energy of today, the power the
// house draws now, a lamp or a thermostat to set right there, the clock, a
// to-do list, the scenes (HomeCards). The scene has a few of each (gen_scene.py), and one goes on
// the tile that shows its device, and off it when that is gone. A device there
// is none left for has a plain tile.

#include "cards/EnergyCard.h"
#include "cards/HomeCards.h"
#include "cards/MediaCard.h"
#include "cards/PowerCard.h"
#include "ha/HomeLink.h"
#include "common/HomeClock.h"
#include "ha/HomeSetup.h"
#include "live/HomePictures.h"
#include "live/LiveThings.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Deki2D
{
class ClipComponent;
}

namespace Home
{

class LiveFaces
{
public:
    // `act`: what somebody does on them, but for the music
    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, OnFaceAct act);
    void Start(HomeLink& link, HomePictures& pictures, const LiveThings& things, const HomeSetup& setup);
    void Change(const HomeSetup& setup);

    // Whether a tile of that size has more to show of the device.
    bool Has(const Spot& spot, TileSize size) const;
    // Each frame, the tiles that have one: between the two, Show for each. It
    // is in meters, and `clip` is what cuts the tile off. False when there is
    // none left. `rests`: the page is being changed.
    void Begin(bool rests);
    bool Show(const Spot& spot, Deki::Object* tile, float width, float height, const Deki2D::ClipComponent& clip);
    void End();
    // That tile is of something else from now on.
    void Leave(const Deki::Object* tile);
    // All of them as they are, wherever a finger left something.
    void ShowAnew();
    // The finger on them is somebody else's now.
    void CancelInput();

    void ShowDay(const EnergyDay& day);
    // `now`: seconds since 1970, when this device knows. `watts`: what the
    // house draws, if the meter says.
    void Update(float seconds, std::optional<double> now, const HomeClock& clock, std::optional<float> watts,
                bool rests);
    // The to-do list on a tile now; empty for none, and what is on it
    std::string ListShown() const { return m_TodoPlace->place.shown ? m_Todo.ids.front() : std::string(); }
    void ShowList(const std::vector<Row>& rows, const std::string& note) { m_Todo.Tell(rows, note); }
    void SetScenes(const std::vector<std::string>& names) { m_Scenes.Load(names); }
    // The scene that just ran, or none
    void MarkScene(std::optional<int> button) { m_Scenes.Mark(button); }
    // The lock at the front door waits for the second tap
    void AskLock(bool asks) { m_LockAsks = asks; }

private:
    // As in the scene
    static constexpr int kMusic = static_cast<int>(HomePictures::kCovers);

    struct Place
    {
        Deki::Object* root = nullptr;
        // The device it is of, also while it waits: it can come back
        std::string id{};
        bool shown = false;
        // Goes up with each frame it is shown
        uint32_t last = 0;
    };
    struct Music
    {
        Place place{};
        MediaCard card{};
        // As last shown
        std::optional<Entity> player{};
        // The cover it has, or that is on its way: the player's word for it,
        // and its side
        std::string picture{};
        int side = 0;
    };

    // One of HomeCards
    enum class Kind : uint8_t
    {
        None,
        Music,
        Energy,
        Power,
        Clock,
        Dial,
        Level,
        Todo,
        Scenes,
        Lock,
    };
    struct Slot
    {
        Kind kind = Kind::None;
        HomeCard* card = nullptr;
        Place place{};
        FaceFrame frame{};
        // What the tile is of: the device, or all of a room's lights
        Spot spot{};
        // Those as last shown
        std::vector<Entity> seen{};
        bool sets = false;
    };
    static constexpr size_t kDials = 4;
    static constexpr size_t kLevels = 6;

    Kind KindOf(std::string_view id, TileSize size) const;
    bool ShowCard(Kind kind, const Spot& spot, Deki::Object* tile, const FaceFrame& frame,
                  const Deki2D::ClipComponent& clip);
    // Whether there is something to set on it now
    bool Refresh(Slot& slot);
    void Command(int which, std::string_view command);
    void ShowPlayer(int which, std::optional<double> now);
    Music* MusicFor(std::string_view id);
    void PutOn(Place& place, Deki::Object* tile);

    template <typename Run>
    void EachPlace(Run&& run)
    {
        for (Music& music : m_Music)
        {
            run(music.place);
        }
        for (Slot& slot : m_Slots)
        {
            run(slot.place);
        }
        run(m_EnergyPlace);
        run(m_PowerPlace);
    }

    HomeLink* m_Link = nullptr;
    HomePictures* m_Pictures = nullptr;
    const LiveThings* m_Things = nullptr;
    std::string m_PowerId;
    std::string m_WeatherId;
    std::string m_LockId;
    // The camera the lock is on
    std::string m_DoorId;
    bool m_Solar = false;

    // Where they wait
    Deki::Object* m_Home = nullptr;
    std::array<Music, kMusic> m_Music{};
    Place m_EnergyPlace;
    EnergyCard m_Energy;
    Place m_PowerPlace;
    PowerCard m_Power;
    ClockCard m_Clock;
    TodoCard m_Todo;
    ScenesCard m_Scenes;
    LockCard m_Lock;
    std::array<DialCard, kDials> m_Dials;
    std::array<LevelCard, kLevels> m_Levels;
    std::array<Slot, 4 + kDials + kLevels> m_Slots{};
    const Slot* m_TodoPlace = &m_Slots[1];
    bool m_LockAsks = false;
    bool m_Away = false;
    bool m_Rests = false;
    uint32_t m_Frame = 0;
};

}
