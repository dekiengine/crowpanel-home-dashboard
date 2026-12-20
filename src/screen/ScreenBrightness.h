#pragma once

// The screen's backlight, eased to where it is wanted: down slowly, as a
// room's lights go, and up at once, for whoever touched it.

namespace Home
{

class ScreenBrightness
{
public:
    // `target`: 0 to 1.
    void Update(float seconds, float target);

private:
    float m_Shown = 1.0f;
    float m_Sent = 1.0f;
};

}
