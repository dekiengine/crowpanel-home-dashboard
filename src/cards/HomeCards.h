#pragma once

// What the large tiles of Home show and do: the time and the weather, a
// thermostat's dial, a lamp or a blind with a bar as tall as the tile, a to-do
// list, the scenes, and the lock at the front door on its camera. Each is one
// of a few in the scene (gen_scene.py), and LiveFaces puts it on its tile.

#include "cards/FaceFrame.h"
#include "common/IconArt.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "common/TicksComponent.h"
#include "ha/Details.h"
#include "ha/Thing.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Deki2D
{
class SliderComponent;
}
namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class TouchFeedback;

// What somebody did on one of them.
struct FaceAct
{
    enum class What : uint8_t
    {
        // It on or off, or open or closed
        Switch,
        // `value`: 0 to 100, and the finger let go
        Level,
        Settle,
        // `value`: of kSwatches
        Tint,
        // `value`: degrees
        Target,
        // `value`: the row of the list
        Tick,
        // The same, to take it off the list
        Remove,
        // `value`: the button
        Scene,
        Lock,
    };
    What what = What::Switch;
    // Of the device, or of all of a room's lights
    std::vector<std::string> ids{};
    float value = 0.0f;
};
using OnFaceAct = std::function<void(const FaceAct& act)>;

class HomeCard
{
public:
    virtual ~HomeCard() = default;
    void Start(const Parts& parts, const IconArt& art, TouchFeedback& touch, const std::string& name, OnFaceAct act);
    virtual void Place(const FaceFrame& frame) = 0;
    // The device it is of, as it is now.
    virtual void Show([[maybe_unused]] const ThingState& thing, [[maybe_unused]] const Details& details) {}
    // `rests`: nothing on it does anything. `away`: that is as the home cannot
    // be reached, and it looks so.
    void Rest(bool rests, bool away)
    {
        m_Rests = rests;
        m_Away = away;
    }

    // The device it is of, or a room's lights
    std::vector<std::string> ids{};
    // What takes a touch on it
    const std::vector<DekiInput::InputCollider*>& Hits() const { return m_Hits; }

protected:
    virtual void Wire(const Parts& parts) = 0;
    void Act(FaceAct::What what, float value = 0.0f) const;
    // A button of it, by its name after the card's
    Deki2D::ShapeComponent* Button(const Parts& parts, const std::string& part, std::function<void()> tap);
    template <typename T>
    T* Get(const Parts& parts, const std::string& part) const
    {
        return parts.Get<T>(m_Name + part);
    }

    // A button and what takes the touch, in pixels
    void Resize(Deki2D::ShapeComponent* shape, float width, float height) const;

    const IconArt* m_Art = nullptr;
    // "Dial 0 "
    std::string m_Name;
    bool m_Rests = false;
    bool m_Away = false;
    std::vector<DekiInput::InputCollider*> m_Hits;

private:
    TouchFeedback* m_Touch = nullptr;
    OnFaceAct m_Act;
};

class ClockCard : public HomeCard
{
public:
    void Place(const FaceFrame& frame) override;
    void Tell(const std::string& time, const std::string& date, const Entity* weather);

private:
    void Wire(const Parts& parts) override;

    Deki2D::TextComponent* m_Time = nullptr;
    Deki2D::TextComponent* m_Date = nullptr;
    Deki2D::TextComponent* m_Degrees = nullptr;
    Deki2D::SpriteComponent* m_Sky = nullptr;
};

class DialCard : public HomeCard
{
public:
    void Place(const FaceFrame& frame) override;
    void Show(const ThingState& thing, const Details& details) override;

private:
    void Wire(const Parts& parts) override;
    void Step(float by);

    TicksComponent* m_Ticks = nullptr;
    Deki2D::TextComponent* m_Target = nullptr;
    Deki2D::TextComponent* m_Now = nullptr;
    Deki2D::SpriteComponent* m_Thermo = nullptr;
    Deki2D::TextComponent* m_Title = nullptr;
    // Cooler, warmer
    std::array<Deki2D::ShapeComponent*, 2> m_Buttons{};
    std::array<Deki2D::SpriteComponent*, 2> m_Signs{};
    std::optional<Details::Heat> m_Heat;
};

class LevelCard : public HomeCard
{
public:
    ~LevelCard() override { LetGo(); }
    // Every frame: gives the finger back once it is off the bar
    void Update();
    void Place(const FaceFrame& frame) override;
    void Show(const ThingState& thing, const Details& details) override;

private:
    static constexpr int kColours = 3;
    void Wire(const Parts& parts) override;
    void PlaceLying(const FaceFrame& frame);
    void PlaceStanding(const FaceFrame& frame);
    void PlaceBar(float x, float y, float width, float height);
    void PlaceHandle();
    void LetGo();

    Deki2D::ShapeComponent* m_Badge = nullptr;
    Deki2D::SpriteComponent* m_Icon = nullptr;
    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Says = nullptr;
    Deki2D::ShapeComponent* m_Groove = nullptr;
    // The shade at its walls, over what fills it
    Deki2D::ShapeComponent* m_Walls = nullptr;
    Deki2D::SliderComponent* m_Slider = nullptr;
    DekiInput::InputCollider* m_Bar = nullptr;
    Deki2D::ShapeComponent* m_Fill = nullptr;
    // The shade at the end of the fill, while the bar stands
    Deki2D::ShapeComponent* m_Brow = nullptr;
    Deki2D::ShapeComponent* m_Handle = nullptr;
    std::array<Deki2D::ShapeComponent*, kColours> m_Swatches{};
    std::array<Deki2D::ShapeComponent*, kColours> m_Rings{};
    FaceFrame m_Frame;
    int m_TitlePixels = 17;
    // There is room for the colours
    bool m_HasColours = true;
    float m_Least = 0.0f;
    bool m_Moving = false;
};

class TodoCard : public HomeCard
{
public:
    void Place(const FaceFrame& frame) override;
    // `note` when there are none
    void Tell(const std::vector<Row>& rows, const std::string& note);
    // The rows changed with the last Tell, or are to be written anew
    void Forget() { m_Told.reset(); }

private:
    static constexpr int kRows = 4;
    struct Line
    {
        Deki2D::ShapeComponent* box = nullptr;
        Deki2D::ShapeComponent* on = nullptr;
        Deki2D::SpriteComponent* check = nullptr;
        Deki2D::TextComponent* text = nullptr;
        Deki2D::ShapeComponent* strike = nullptr;
        // Takes a done one off the list
        Deki2D::ShapeComponent* remove = nullptr;
        // Of the rows
        int row = -1;
    };
    void Wire(const Parts& parts) override;
    void Write();

    std::array<Line, kRows> m_Lines{};
    Deki2D::TextComponent* m_Note = nullptr;
    FaceFrame m_Frame;
    std::optional<std::vector<Row>> m_Told;
    std::string m_Empty;
};

class ScenesCard : public HomeCard
{
public:
    void Place(const FaceFrame& frame) override;
    void Load(const std::vector<std::string>& names);
    void Mark(std::optional<int> button);

private:
    static constexpr int kScenes = 4;
    struct Scene
    {
        Deki2D::ShapeComponent* shape = nullptr;
        Deki2D::SpriteComponent* icon = nullptr;
        Deki2D::TextComponent* name = nullptr;
    };
    void Wire(const Parts& parts) override;

    std::array<Scene, kScenes> m_Scenes{};
    std::vector<std::string> m_Names;
    std::optional<int> m_Lit;
    FaceFrame m_Frame;
};

class LockCard : public HomeCard
{
public:
    void Place(const FaceFrame& frame) override;
    // `asks`: it waits for the second tap that opens the house
    void Tell(const Entity* lock, bool asks);

private:
    void Wire(const Parts& parts) override;

    Deki2D::ShapeComponent* m_Button = nullptr;
    Deki2D::SpriteComponent* m_Icon = nullptr;
    Deki2D::TextComponent* m_Ask = nullptr;
};

}  // namespace Home
