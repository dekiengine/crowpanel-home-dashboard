#pragma once

// A picture that comes with the panel (assets/pictures): a PNG, which takes a
// quarter of what a sprite does. tools/make_pictures.py writes them.

#include <deki/providers/Buffer.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace Home
{

struct Picture
{
    static constexpr const char* kAssetTypeName = "HomePicture";

    // Can have a few bytes to spare at its end
    Deki::Buffer<uint8_t> png;

    // The one with this guid, or nullptr. Asked for here and not at the
    // AssetManager: it brings Picture.cpp, which says how to load one, into
    // the program. A board's linker leaves out a file nothing calls.
    static std::unique_ptr<Picture> Open(const char* guid);

    // Both give nullptr when it cannot be read.
    static Picture* Load(const char* path);
    static Picture* LoadFromMemory(const uint8_t* data, size_t size);
};

}
