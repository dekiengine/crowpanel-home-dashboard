#pragma once

// What shows beside and over the tiles for the picked one: all there is to set
// on it (Inspector), its camera over the whole page (CameraView), and, while
// somebody changes the page, what is under the tiles for it (TileTools).

#include "cards/CameraView.h"
#include "cards/Inspector.h"
#include "cards/RoomBoard.h"
#include "cards/TileTools.h"
#include "common/IconArt.h"
#include "common/Parts.h"
#include "ha/PanelMenu.h"
#include "live/LiveHome.h"

#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace Home
{

class TouchFeedback;

class TileSide
{
public:
    struct Needs
    {
        LiveHome& live;
        RoomBoard& board;
        PanelMenu& menu;
        // The page of the menu that shows
        std::function<size_t()> page;
        std::function<bool()> editing;
        // The scene editor is open, where the inspector is
        std::function<bool()> sceneEditing;
        // The page changed, and shows anew
        std::function<void()> changed;
        // Another device is to be picked for that place on the page
        std::function<void(int place)> replace;
        // Its entity, and the name it has
        std::function<void(std::string device, std::string name)> rename;
        // Something more on that to-do list, by its entity and its name
        std::function<void(std::string list, std::string name)> addItem;
    };

    explicit TileSide(Needs needs)
        : m_Needs(std::move(needs))
    {
    }

    ~TileSide();
    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch);
    // On Home the inspector lies over the tiles, and they take no touch
    bool LiesOver() const { return m_Over; }
    bool Watching() const { return m_CameraView.Wants().has_value(); }

    // All there is to set on that tile, or nothing for -1.
    void Inspect(int tile);
    // The camera on that tile, over the whole page.
    void Watch(int tile);
    // The picked tile changed in the home.
    void Refresh();
    // The same, with all that can be set put where it is again.
    void Renew();
    // The page shows anew: the camera is put away.
    void ShowTiles();
    // The scene editor is open in its place, or no longer is.
    void ShowPanel(bool shown);

    // Each frame: before the home is read, the cameras and lists that show,
    // and after it, what they have. `night`: when the clock knows.
    void Ask();
    void Update(float seconds, std::optional<bool> night);

private:
    // The camera the inspector shows, while it does
    std::optional<LiveStills::Want> InspectorWants() const;
    // The list of the device the inspector shows: a calendar's, music...
    void ShowList();
    void ShowPictures();
    void WireTools(const Parts& parts);
    // Runs on the picked tile, if there is one
    void Picked(const std::function<void(int tile)>& run) const;
    void LieOver(bool over);
    void HoldTouch();
    // The page shows anew, with that tile picked
    void ChangeOwn(const std::function<void(MenuPage& page)>& change);

    Needs m_Needs;
    Inspector m_Inspector;
    CameraView m_CameraView;
    TileTools m_Tools;
    Deki::Object* m_Panel = nullptr;
    Deki::Object* m_Tiles = nullptr;
    Deki::Object* m_Shade = nullptr;
    bool m_Over = false;
    // All touches are for it
    bool m_Holds = false;
    // The last touch began on the card
    bool m_OnCard = false;
    // The cameras that show now
    std::vector<LiveStills::Want> m_Wants;
};

}
