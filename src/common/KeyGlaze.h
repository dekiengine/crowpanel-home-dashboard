#pragma once

// The light and the shade of a keyboard's keys, so that they stand out of the
// page as the ceramic buttons do. Deki paints all keys as one flat shape each
// for the letters and the others: this lies over both, on two shapes beside
// them ("Light" and "Shade").

#include <cstdint>

namespace Deki
{
class Object;
}
namespace Deki2D
{
class ShapeComponent;
}

namespace Home
{

class KeyGlaze
{
public:
    void Wire(Deki::Object* keys);
    // While the keys show. `symbols`: the letters, small or large, are the same
    // keys, and only the others are cut otherwise.
    void Update(bool symbols);

private:
    void Paint();

    Deki2D::ShapeComponent* m_Caps = nullptr;
    Deki2D::ShapeComponent* m_Specials = nullptr;
    Deki2D::ShapeComponent* m_Light = nullptr;
    Deki2D::ShapeComponent* m_Shade = nullptr;
    // The keys' shape last looked at, and whether what is painted is for the symbols
    uint32_t m_Seen = 0;
    bool m_Painted = false;
    bool m_Symbols = false;
};

}  // namespace Home
