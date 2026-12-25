#pragma once

// The scene buttons along the bottom: the one that ran stays lit, with a
// glow under it.

#include "common/Parts.h"
#include "common/Style.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Home
{

// The icon (IconArt) that suits a scene by a word in its name
std::string_view SceneIcon(std::string_view name);

class SceneBar
{
public:
    static constexpr int kScenes = 4;

    void Wire(const Parts& parts, std::function<void(int button)> run);
    void Update(float seconds);

    // The scenes on the buttons, up to kScenes, each with the icon that suits
    // its name.
    void Load(const std::vector<std::string>& names);
    // `edit`: one held down, or the empty button tapped, which is the one
    // after the last.
    void OnEdit(std::function<void(int button)> edit) { m_Edit = std::move(edit); }

    // A pencil on each, and a tap changes it.
    void ShowEdit(bool edit);
    // The home cannot be reached: their names are dim.
    void Rest(bool rests);

    // The button whose scene ran, or none: a light set by hand since.
    void Mark(std::optional<int> button) { m_Current = button; }

private:
    void Hold(int button, float seconds);
    void ShowIcons();

    std::array<Deki2D::ButtonComponent*, kScenes> m_Buttons{};
    std::array<Deki2D::ShapeComponent*, kScenes> m_Shapes{};
    static constexpr int kIcons = 8;
    std::array<std::array<Deki::Object*, kIcons>, kScenes> m_Icons{};
    std::array<Deki2D::TextComponent*, kScenes> m_Names{};
    // The icon that suits each
    std::array<int, kScenes> m_Suits{};
    bool m_Editing = false;
    bool m_Rests = false;
    // How many are in use, and how long each has been held
    int m_Used = 0;
    std::function<void(int)> m_Edit;
    std::array<float, kScenes> m_Held{};
    std::array<bool, kScenes> m_Down{};
    Deki2D::SpriteComponent* m_Glow = nullptr;
    float m_GlowX = 0.0f;
    float m_GlowA = 0.0f;
    std::optional<int> m_Current;
};

}
