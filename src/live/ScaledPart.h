#pragma once

#include <optional>

namespace Home
{

// How the chip's scaler fits a picture to a place: `steps` sixteenths of its
// size, and this much of the picture's middle
struct ScaledPart
{
    int steps = 0;
    int blockWide = 0;
    int blockHigh = 0;

    // What `pixels` of the picture become, as the scaler counts them
    static int Scaled(int pixels, int steps);
    // How many times larger the picture is than it has to be to fill the place
    float Closer(int wantWide, int wantHigh, int hasWide, int hasHigh) const;
};

// The smallest that fills the place, but for a few pixels at its right and
// bottom, and that the scaler finishes. Nothing when there is none near.
//
// The scaler works in blocks of 16 pixels, four at a time, and never ends
// when the last of them come out smaller than its way to memory holds (1536
// bits) while the screen is being sent. ESP-IDF looks out for that, but
// counts them as though nothing were scaled.
std::optional<ScaledPart> FitForScaler(int wantWide, int wantHigh, int hasWide, int hasHigh);

}  // namespace Home
