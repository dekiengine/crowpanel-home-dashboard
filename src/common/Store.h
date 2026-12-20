#pragma once

// What the panel keeps between two starts, as small texts: on the board in the
// part of its memory that holds what people saved, which is not in a build; on
// a computer in the user's own application data, not in the project. To be
// used from the main thread only.

#include <string>
#include <string_view>
#include <vector>

namespace Home::Store
{

// Empty when there is none.
std::string Read(std::string_view name);
bool Write(std::string_view name, const std::string& text);

// Where somebody puts pictures of their own: on the board's SD card, on a
// computer beside what is kept. Ends in a slash; empty when there is no such
// place.
std::string PictureFolder();
// The names of the PNG files in it, in order, `most` at most.
std::vector<std::string> PictureFiles(size_t most);

}
