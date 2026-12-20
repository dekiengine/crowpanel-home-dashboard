#pragma once

// A camera's moving picture made ready to draw by the chip itself: its JPEG
// decoder reads each picture and its scaler fits it to the place it shows
// in, so the processor only touches the few pixels at the edges. On a board
// without those (and in the editor) there is nothing here, and the pictures
// are read as any other (HomePictures::Picture).

#include "art/Photo.h"
#include "live/HomePictures.h"

#include <memory>
#include <string_view>

namespace Home
{

class VideoFrames
{
public:
    // `file`, a JPEG, as `want` has it. Nothing when the chip cannot: not on
    // this board, or not this kind of picture.
    std::unique_ptr<Deki2D::Sprite> Picture(std::string_view file, const HomePictures::Want& want);

private:
    ChipPicture m_Read;
    // The chip's scaler, once it is had
    void* m_Scaler = nullptr;
    bool m_NoScaler = false;
};

}
