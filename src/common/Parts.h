#pragma once

// Finding the panel's objects by name in the scene, and giving its buttons
// their press feedback.

#include <deki/Engine.h>
#include <deki/Scene.h>

#include "ButtonComponent.h"
#include "ShapeComponent.h"

#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace Home
{

// The panel's objects, found by name, and the press feedback its buttons get.
class Parts
{
public:
    using AddPress = std::function<void(Deki2D::ButtonComponent*, Deki2D::ShapeComponent*)>;

    // `rests`: the buttons do nothing while that is true.
    Parts(Deki::Scene* scene, AddPress addPress, const bool* rests = nullptr)
        : m_Scene(scene), m_AddPress(std::move(addPress)), m_Rests(rests)
    {
    }

    // The object named `name`; logs when the scene has none.
    Deki::Object* Find(const std::string& name) const
    {
        Deki::Object* o = m_Scene ? m_Scene->FindDekiObject(name) : nullptr;
        if (!o)
        {
            DEKI_LOG_WARNING("SmartHome: no object named '%s' in the scene", name.c_str());
        }
        return o;
    }

    template <typename T>
    T* Get(const std::string& name) const
    {
        Deki::Object* o = Find(name);
        return o ? o->GetComponent<T>() : nullptr;
    }

    // The button named `name` runs `onClick`, and gives a little when pressed.
    Deki2D::ButtonComponent* Button(const std::string& name, std::function<void()> onClick) const
    {
        auto* button = Get<Deki2D::ButtonComponent>(name);
        if (button)
        {
            if (m_Rests)
            {
                button->AddOnClickCallback(
                    [rests = m_Rests, onClick = std::move(onClick)]
                    {
                        if (!*rests)
                        {
                            onClick();
                        }
                    });
            }
            else
            {
                button->AddOnClickCallback(std::move(onClick));
            }
            if (auto* shape = button->GetOwner()->GetComponent<Deki2D::ShapeComponent>(); shape && m_AddPress)
            {
                m_AddPress(button, shape);
            }
        }
        return button;
    }

private:
    Deki::Scene* m_Scene = nullptr;
    AddPress m_AddPress;
    const bool* m_Rests = nullptr;
};

// The component of the child of `parent` named `name`; nullptr for none. For
// what a scroll makes over and over, which the scene does not know by name.
template <typename T>
T* In(Deki::Object* parent, std::string_view name)
{
    Deki::Object* o = parent ? parent->FindChildByName(std::string(name)) : nullptr;
    return o ? o->GetComponent<T>() : nullptr;
}

}
