#include "common/Look.h"

#include "CameraComponent.h"
#include "ShapeComponent.h"
#include "SpriteComponent.h"
#include "SwitchComponent.h"
#include "TextComponent.h"

#include <deki/Engine.h>
#include <deki/Scene.h>

#include <algorithm>

namespace Home
{

namespace
{
Palette s_Now = ScenePalette();

struct Change
{
    const Palette& from;
    const Palette& to;

    Deki::Color operator()(const Deki::Color& c) const
    {
        const auto found = std::ranges::find(from.colours, Rgb{ c.r, c.g, c.b });
        if (found == from.colours.end())
        {
            return c;
        }
        const Rgb& next = to.colours[static_cast<size_t>(found - from.colours.begin())];
        return { next.r, next.g, next.b, c.a };
    }
};

void Recolour(Deki::Object* o, const Change& change)
{
    if (!o)
    {
        return;
    }
    if (auto* shape = o->GetComponent<Deki2D::ShapeComponent>())
    {
        shape->color = change(shape->color);
    }
    if (auto* text = o->GetComponent<Deki2D::TextComponent>())
    {
        text->SetColor(change(text->GetColor()));
    }
    if (auto* sprite = o->GetComponent<Deki2D::SpriteComponent>())
    {
        sprite->tintColor = change(sprite->tintColor);
    }
    if (auto* sw = o->GetComponent<Deki2D::SwitchComponent>())
    {
        sw->onColor = change(sw->onColor);
        sw->offColor = change(sw->offColor);
    }
    if (auto* camera = o->GetComponent<DekiRendering::CameraComponent>())
    {
        camera->clearColor = change(camera->clearColor);
    }
    for (Deki::Object* child : o->GetChildren())
    {
        Recolour(child, change);
    }
}
}  // namespace

const Palette& LookNow()
{
    return s_Now;
}

void ChangeLook(Deki::Scene* scene, const Palette& next)
{
    const Palette before = s_Now;
    if (scene && next != before)
    {
        for (Deki::Object* o : scene->GetObjects())
        {
            Recolour(o, { before, next });
        }
    }
    s_Now = next;
    for (size_t i = 0; i < g_Look.size(); ++i)
    {
        g_Look[i] = ColourOf(next.colours[i]);
    }
}

void StartLook(Deki::Scene* scene, const Palette& next)
{
    s_Now = ScenePalette();
    ChangeLook(scene, next);
}

void DressNew(Deki::Object* root)
{
    if (s_Now != ScenePalette())
    {
        Recolour(root, { ScenePalette(), s_Now });
    }
}

}  // namespace Home
