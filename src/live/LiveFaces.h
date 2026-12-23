#pragma once

// What a tile shows when it is made larger, for the devices that have more to
// show than their name: a music player, the energy of today, the power the
// house draws now. The scene has a few of each (gen_scene.py), and one goes on
// the tile that shows its device, and off it when that is gone. A device there
// is none left for has a plain tile.

#include "cards/EnergyCard.h"
#include "cards/MediaCard.h"
#include "cards/PowerCard.h"
#include "ha/HomeLink.h"
#include "ha/HomeSetup.h"
#include "live/HomePictures.h"
#include "live/LiveThings.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Deki2D
{
class ClipComponent;
}

namespace Home
{

class LiveFaces
{
public:
    void Wire(const Parts& parts);
    void Start(HomeLink& link, HomePictures& pictures, const LiveThings& things, const HomeSetup& setup);
    void Change(const HomeSetup& setup);

    // Whether a tile of that size has more to show of the device.
    bool Has(std::string_view id, TileSize size) const;
    // Each frame, the tiles that have one: between the two, Show for each. It
    // is in meters, and `clip` is what cuts the tile off. False when there is
    // none left. `rests`: the page is being changed.
    void Begin(bool rests);
    bool Show(std::string_view id, Deki::Object* tile, float width, float height, const Deki2D::ClipComponent& clip);
    void End();
    // That tile is of something else from now on.
    void Leave(const Deki::Object* tile);
    // The finger on them is somebody else's now.
    void CancelInput();

    void ShowDay(const EnergyDay& day);
    // `now`: seconds since 1970, when this device knows. `watts`: what the
    // house draws, if the meter says.
    void Update(float seconds, std::optional<double> now, std::optional<float> watts, bool rests);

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
        run(m_EnergyPlace);
        run(m_PowerPlace);
    }

    HomeLink* m_Link = nullptr;
    HomePictures* m_Pictures = nullptr;
    const LiveThings* m_Things = nullptr;
    std::string m_PowerId;
    bool m_Solar = false;

    // Where they wait
    Deki::Object* m_Home = nullptr;
    std::array<Music, kMusic> m_Music{};
    Place m_EnergyPlace;
    EnergyCard m_Energy;
    Place m_PowerPlace;
    PowerCard m_Power;
    bool m_Rests = false;
    uint32_t m_Frame = 0;
};

}
