#pragma once

// Rows of short strokes in Deki: round a dial, lit as far as it is set, or side
// by side as the sound of what plays, lit as far as it is. In the panel's
// colours, whichever somebody picks.

#include "deki-rendering/RendererComponent.h"

#include <deki/Color.h>
#include <deki/providers/Buffer.h>
#include <deki/reflection/Property.h>

#include <cstdint>

DEKI_CATEGORY("App")
DEKI_DESCRIPTION("Short strokes in the panel's colours, round a dial or side by side like a sound, lit as far as Share "
                 "says.")
class TicksComponent : public DekiRendering::RendererComponent
{
public:
    DEKI_TOOLTIP("How wide it is, in meters.")
    DEKI_EXPORT
    float width = 10.0f;

    DEKI_TOOLTIP("How tall it is, in meters. A dial is as wide as it is tall.")
    DEKI_EXPORT
    float height = 10.0f;

    DEKI_TOOLTIP("Round a dial, open below, with a longer stroke where it is set. Side by side when this is off.")
    DEKI_EXPORT
    bool dial = true;

    DEKI_TOOLTIP("How much of it is lit.")
    DEKI_RANGE(0, 1)
    DEKI_EXPORT
    float share = 0.5f;

    DEKI_TOOLTIP("Lit strokes are blue: a dial that cools.")
    DEKI_EXPORT
    bool cool = false;

    // Nobody can set it now: what is lit is pale
    bool away = false;

    // Which sound it is, side by side: another number, other heights
    uint32_t seed = 1;

    ~TicksComponent() override;

    bool GetContentExtents(float& outWidth, float& outHeight) const override;
    bool RenderContent(const Deki::Object* owner, QuadBlit::Source& outSource, float& outPivotX, float& outPivotY,
                       uint8_t& outTintR, uint8_t& outTintG, uint8_t& outTintB, uint8_t& outTintA) override;
    bool GetContentVersion(uint32_t& outVersion) const override;
    bool GetDrawKey(uint64_t& outKey) const override;

private:
    struct Stroke
    {
        float x0 = 0.0f;
        float y0 = 0.0f;
        float x1 = 0.0f;
        float y1 = 0.0f;
        float thick = 0.0f;
    };
    void Paint();
    void Draw(const Stroke& stroke, const Deki::Color& colour);
    // How many strokes there are, and how many of them are lit
    int Count() const;
    int Lit() const;

    Deki::Buffer<uint8_t> m_Pixels;
    int m_Wide = 0;
    int m_Tall = 0;
    uint64_t m_Painted = 0;
    uint32_t m_Revision = 0;
};
