#pragma once

// The colours of a light in the inspector, to pick one with a finger: a ring
// is on the one it shows, and goes with the finger.

#include "common/Parts.h"
#include "ha/Entity.h"

#include <functional>
#include <memory>
#include <optional>

namespace Deki2D
{
class Sprite;
class SpriteComponent;
}
namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class ColourField
{
public:
    static constexpr int kMostTall = 222;

    // `picked`: at every colour the finger comes over
    void Wire(const Parts& parts, std::function<void(const Swatch&)> picked);
    // The colour the light shows; none for one that is off or white.
    void Show(const std::optional<Swatch>& colour);
    // None can be picked now.
    void Dim(bool dim);
    // In pixels of the scene
    void SetTall(int tall);
    Deki::Object* Part() const { return m_Part; }

private:
    void Take(float x, float y);
    void PutRing();
    void Paint();

    std::function<void(const Swatch&)> m_Picked;
    Deki::Object* m_Part = nullptr;
    Deki2D::SpriteComponent* m_Field = nullptr;
    DekiInput::InputCollider* m_Hit = nullptr;
    Deki2D::ShapeComponent* m_Ring = nullptr;
    Deki2D::ShapeComponent* m_Dot = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_Sprite;
    int m_Tall = 0;
    // A finger is on it: the ring is where that is, not where the light is
    bool m_Held = false;
    // What the ring is on
    std::optional<Swatch> m_Colour;
};

}
