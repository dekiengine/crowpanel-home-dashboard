#pragma once

// The colours the panel is drawn in now, and taking what is on the screen from
// one palette to another. The scenes are written in the first one there is to
// pick (gen_scene.py).

#include "common/Theme.h"

#include <deki/Color.h>

#include <array>

namespace Deki
{
class Object;
class Scene;
}  // namespace Deki

namespace Home
{

inline Deki::Color ColourOf(const Rgb& c)
{
    return { c.r, c.g, c.b };
}

// By Palette::Use; Style.h has them by name.
inline std::array<Deki::Color, Palette::kUses> g_Look = []
{
    std::array<Deki::Color, Palette::kUses> look;
    for (size_t i = 0; i < look.size(); ++i)
    {
        look[i] = ColourOf(ScenePalette().colours[i]);
    }
    return look;
}();

const Palette& LookNow();
// All in the scene that has a colour of the palette now gets the one of
// `next`, which is the palette from then on.
void ChangeLook(Deki::Scene* scene, const Palette& next);
// The same for a scene that was just opened
void StartLook(Deki::Scene* scene, const Palette& next);
// The same for what comes from a scene later on: a scroll's rows.
void DressNew(Deki::Object* root);

}  // namespace Home
