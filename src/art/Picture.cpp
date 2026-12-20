#include "art/Picture.h"

#include <deki/Engine.h>
#include <deki/SceneMessagePack.h>
#include <deki/assets/AssetManager.h>

#include <array>
#include <memory>
#include <string_view>

namespace Home
{

namespace
{
constexpr std::array<int8_t, 256> MakeValues()
{
    constexpr std::string_view kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::array<int8_t, 256> values{};
    values.fill(-1);
    for (size_t i = 0; i < kDigits.size(); ++i)
    {
        values[static_cast<uint8_t>(kDigits[i])] = static_cast<int8_t>(i);
    }
    return values;
}
constexpr std::array<int8_t, 256> kValues = MakeValues();

// Base64, piece after piece of one long text, into a buffer with room for it.
class Bytes
{
public:
    explicit Bytes(Deki::Buffer<uint8_t>& out) : m_Out(out) {}

    void Add(std::string_view text)
    {
        for (const char c : text)
        {
            const int value = kValues[static_cast<uint8_t>(c)];
            if (value < 0)
            {
                continue;
            }
            m_Held = (m_Held << 6) | static_cast<uint32_t>(value);
            m_Bits += 6;
            if (m_Bits >= 8 && m_At < m_Out.Count())
            {
                m_Bits -= 8;
                m_Out[m_At++] = static_cast<uint8_t>(m_Held >> m_Bits);
            }
        }
    }

private:
    Deki::Buffer<uint8_t>& m_Out;
    size_t m_At = 0;
    uint32_t m_Held = 0;
    int m_Bits = 0;
};

void Free(void* asset)
{
    delete static_cast<Picture*>(asset);
}

// Not kept by Deki: each is read, made into a sprite and let go
struct Registration
{
    Registration()
    {
        Deki::AssetManager::RegisterLoader(
            Picture::kAssetTypeName, [](const char* path) -> void* { return Picture::Load(path); }, Free,
            [](const uint8_t* data, size_t size) -> void* { return Picture::LoadFromMemory(data, size); }, false);
    }
};
const Registration s_Registration;
}

std::unique_ptr<Picture> Picture::Open(const char* guid)
{
    Deki::AssetManager* const assets = Deki::AssetManager::Get();
    std::unique_ptr<Picture> picture(static_cast<Picture*>(assets->LoadByGuidAndType(guid, kAssetTypeName)));
    if (picture)
    {
        assets->ReleaseAssetTracking(kAssetTypeName, picture.get());
    }
    return picture;
}

Picture* Picture::Load(const char* path)
{
    Deki::Buffer<uint8_t> file;
    return Deki::AssetManager::ReadWholeFile(path, file, Deki::Memory::External)
               ? LoadFromMemory(file.Data(), file.Bytes())
               : nullptr;
}

Picture* Picture::LoadFromMemory(const uint8_t* data, size_t size)
{
    Deki::SceneFormat::SceneMsgPackParser reader(data, size);
    auto picture = std::make_unique<Picture>();
    uint32_t members = 0;
    if (!reader.ReadMapSize(members))
    {
        return nullptr;
    }
    const char* text = nullptr;
    uint16_t length = 0;
    for (uint32_t m = 0; m < members; ++m)
    {
        if (!reader.ReadString(text, length))
        {
            return nullptr;
        }
        const std::string_view key(text, length);
        uint32_t pieces = 0;
        if (key != "png")
        {
            if (!reader.SkipValue())
            {
                return nullptr;
            }
            continue;
        }
        if (!reader.ReadArraySize(pieces) || !picture->png.Allocate(size * 3 / 4 + 1, Deki::Memory::External))
        {
            return nullptr;
        }
        Bytes bytes(picture->png);
        for (uint32_t p = 0; p < pieces; ++p)
        {
            if (!reader.ReadString(text, length))
            {
                return nullptr;
            }
            bytes.Add({ text, length });
        }
    }
    return picture->png ? picture.release() : nullptr;
}

}
