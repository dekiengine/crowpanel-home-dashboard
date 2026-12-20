#pragma once
// Names from Home Assistant can be in any writing; the panel's fonts hold the
// letters of western Europe.

#include <string>
#include <string_view>

namespace Home
{

// `text` (UTF-8) with what the fonts do not have put another way: curly
// quotes straight, long dashes short, accents off ("Łódź" is "Lódz"), and the
// rest, emoji too, left out.
std::string Drawable(std::string_view text);

}
