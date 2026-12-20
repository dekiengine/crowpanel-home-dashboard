#pragma once

// The power the house draws now, and a line of it over the last minutes.

#include "common/Parts.h"
#include "common/Style.h"

#include <optional>

namespace Deki2D
{
class ChartComponent;
}

namespace Home
{

class PowerCard
{
public:
    void Wire(const Parts& parts);
    // The number and the line only as they are measured. Nothing when the
    // meter does not say.
    void Update(float seconds, std::optional<float> watts);

private:
    Deki2D::TextComponent* m_Text = nullptr;
    Deki2D::ChartComponent* m_Chart = nullptr;
    Deki2D::TextComponent* m_Label = nullptr;
    // On the line
    int m_Points = 0;
    float m_ChartTimer = 0.0f;
    std::optional<int> m_ShownWatts;
};

}
