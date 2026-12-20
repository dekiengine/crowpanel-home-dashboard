#pragma once

// The little picture on a room's tile: of those there are, the one somebody
// picked, or the one its name asks for.

#include <array>
#include <string_view>

namespace Home
{

// The same as ROOM_ART in gen_scene.py
inline constexpr std::array<std::string_view, 18> kRoomPictures{ "sofa",   "tv",     "bed",    "kids", "kitchen",
                                                                 "dining", "bath",   "toilet", "desk", "hall",
                                                                 "stairs", "washer", "car",    "tree", "terrace",
                                                                 "boxes",  "gym",    "corner" };
// What a room has for one when somebody wants none there
inline constexpr std::string_view kNoPicture = "none";

// By what the room is called, in the larger languages of western Europe; an
// armchair when that says nothing.
std::string_view PictureFor(std::string_view room);

// `picked` is what the setup has: empty for the one by its name. Empty for
// none.
std::string_view PictureOf(std::string_view picked, std::string_view room);

// What the setup calls it.
std::string_view PictureName(std::string_view picked);

}
