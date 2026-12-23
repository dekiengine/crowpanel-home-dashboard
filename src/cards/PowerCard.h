#pragma once

// What a large tile shows of the power the house draws now: the number, and a
// line of it over the last minutes (LiveFaces).

#include "cards/FaceFrame.h"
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
    void Place(const FaceFrame& frame);
    // The number and the line only as they are measured. Nothing when the
    // meter does not say.
    void Update(float seconds, std::optional<float> watts, bool rests);

private:
    Deki2D::TextComponent* m_Text = nullptr;
    Deki2D::ChartComponent* m_Chart = nullptr;
    Deki2D::TextComponent* m_Label = nullptr;
    FaceFrame m_Frame;
    // On the line
    int m_Points = 0;
    float m_ChartTimer = 0.0f;
    std::optional<int> m_ShownWatts;
};

}
