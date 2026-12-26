#pragma once

// Beside the tiles: all there is to set on the picked device, and nothing of
// the others. Its parts are put under each other, as many as the device has
// (Details): its switch, its picture or a drawing of it, a thermostat's dial,
// buttons, bars.

#include "cards/ColourField.h"
#include "cards/InspectorList.h"
#include "cards/OpeningView.h"
#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Details.h"
#include "ha/Thing.h"
#include "live/LiveStills.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Deki2D
{
class ArcComponent;
class SliderComponent;
class SwitchComponent;
}
namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class TouchFeedback;

class Inspector
{
public:
    struct Events
    {
        std::function<void(bool on)> turn;
        std::function<void(Level level, float percent)> level;
        // The finger let go of a bar
        std::function<void()> settle;
        std::function<void(int tone)> tone;
        std::function<void(const Swatch& colour)> tint;
        std::function<void(float degrees)> target;
        std::function<void(const std::string& mode)> mode;
        std::function<void(Act act)> act;
        // A row of the list it was given (ShowRows)
        std::function<void(int row)> row;
        // That one off the list
        std::function<void(int row)> remove;
        // The camera's picture over the whole page
        std::function<void()> large;
        std::function<void()> close;
    };

    void Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, Events events);

    // `closes`: it lies over the tiles, and has a cross to put it away.
    void Show(const ThingState& thing, const Details& details, bool closes);
    // With the next Refresh all is put where it is again, also what a finger moved.
    void Renew()
    {
        m_Renew = true;
        m_InstallLeft = 0.0f;
    }
    // The same device, changed.
    void Refresh(const ThingState& thing, const Details& details);
    void Update(float seconds);
    // What is outside of the windows it draws
    void SetNight(bool night) { m_Opening.SetNight(night); }

    // The picture it wants, when the device is a camera
    std::optional<LiveStills::Want> Wants(const std::string& camera) const;
    void ShowPicture(Deki2D::Sprite* picture, std::string_view says);
    // What it lists for the device (Details::list); `note` stands in for
    // rows there are not, or not yet.
    void ShowRows(std::vector<Row> rows, std::string note);
    // What it lists for the device shown
    ListKind ListOf() const { return m_Details.list; }
    bool ListAdds() const { return m_Details.adds; }
    bool ListRemoves() const { return m_Details.removes; }

private:
    static constexpr int kActs = 3;
    static constexpr int kBars = 2;
    static constexpr int kModes = 4;
    static constexpr float kAskSeconds = 4.0f;

    struct Bar
    {
        Deki::Object* root = nullptr;
        Deki2D::SliderComponent* slider = nullptr;
        Deki2D::ShapeComponent* fill = nullptr;
        // The knob is the filled part's round end, with a dot on it; `end` is
        // the round end at the other side
        Deki2D::ShapeComponent* knob = nullptr;
        Deki2D::ShapeComponent* dot = nullptr;
        Deki2D::ShapeComponent* end = nullptr;
        // Where it goes, while it is on its way
        Deki::Object* mark = nullptr;
        Deki2D::TextComponent* label = nullptr;
        Deki2D::TextComponent* value = nullptr;
    };
    struct Button
    {
        Deki2D::ShapeComponent* shape = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* text = nullptr;
    };

    void Fill();
    // The home cannot be reached: nothing of it can be set, and it looks so
    bool Away() const { return m_Details.rests; }
    void DimHead();
    // On and off is all there is to set now: that gets the large button
    bool OnlySwitches() const;
    // Its name, as wide as what is beside it leaves.
    void ShowHead();
    // The parts the device has, one under the other.
    void Place();
    void ShowBars();
    void ShowHeat();
    void ShowActs();
    // Buttons with their names under the pictures, when there is room
    bool NamesActs() const;
    void ShowTones();
    void ShowSwatches();
    void ShowChoice();
    // A choice of more than fit in a row is listed
    bool ListsChoice() const;
    std::vector<Row> RowsNow() const;
    void ShowList();
    // A row of the list, counted from its first
    void TapRow(int at);
    void ShowTarget(float degrees);
    void Nudge(float by);
    // Does `act`, or asks first when it is an update's install
    void Press(Act act);

    Events m_Events;
    const IconArt* m_Art = nullptr;
    TouchFeedback* m_Touch = nullptr;
    ThingState m_Thing;
    Details m_Details;
    bool m_Closes = false;
    bool m_Renew = false;
    // An update installs on a second tap: the seconds left to give it
    float m_InstallLeft = 0.0f;
    // The code moving a widget, not a touch
    bool m_Moving = false;

    Deki2D::TextComponent* m_Name = nullptr;
    Deki2D::TextComponent* m_Info = nullptr;
    // Over all but the cross, while the home cannot be reached
    Deki::Object* m_Veil = nullptr;
    Deki2D::SwitchComponent* m_Switch = nullptr;
    Deki::Object* m_Close = nullptr;
    Deki::Object* m_ValuePart = nullptr;
    Deki2D::TextComponent* m_Value = nullptr;
    Deki2D::TextComponent* m_Under = nullptr;
    Deki::Object* m_PicturePart = nullptr;
    Deki2D::SpriteComponent* m_Picture = nullptr;
    Deki2D::TextComponent* m_PictureNote = nullptr;
    Deki::Object* m_Large = nullptr;
    Deki::Object* m_OpeningPart = nullptr;
    OpeningView m_Opening;
    Deki::Object* m_DialPart = nullptr;
    Deki2D::ArcComponent* m_Dial = nullptr;
    Deki2D::ShapeComponent* m_Indicator = nullptr;
    Deki2D::TextComponent* m_Target = nullptr;
    Deki2D::TextComponent* m_Status = nullptr;
    // Cooler, warmer
    std::array<Button, 2> m_Nudges{};
    Deki::Object* m_ModePart = nullptr;
    std::array<Button, kModes> m_Modes{};
    Deki::Object* m_ActPart = nullptr;
    std::array<Button, kActs> m_Acts{};
    Button m_Go;
    std::array<Bar, kBars> m_Bars{};
    Deki::Object* m_TonePart = nullptr;
    std::array<Button, kTones> m_Tones{};
    ColourField m_Colours;
    Deki::Object* m_SwatchPart = nullptr;
    std::array<Button, kSwatchCount> m_Swatches{};
    // Around the one it shows
    std::array<Deki2D::ShapeComponent*, kSwatchCount> m_Rings{};
    InspectorList m_List;
    // What the device lists, as it was given (ShowRows)
    std::vector<Row> m_Looked;
    std::string m_LookNote;
    Deki2D::TextComponent* m_Note = nullptr;

    // The dial glides to the temperature
    float m_DialShown = 0.0f;
};

}
