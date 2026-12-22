#include "common/Store.h"

#include <algorithm>
#include <cctype>

#ifdef ESP_PLATFORM
#include "screen/RoomLight.h"
#include <deki/providers/FileSystem.h>
#include <dirent.h>
#else
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#endif

namespace Home::Store
{

namespace
{
bool IsPng(std::string_view file)
{
    constexpr std::string_view kEnd = ".png";
    // Those starting with a dot are a Mac's own notes about a file
    return file.size() > kEnd.size() && file.front() != '.' &&
           std::ranges::equal(file.substr(file.size() - kEnd.size()), kEnd,
                              [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
}

#ifdef ESP_PLATFORM
std::string PathOf(std::string_view name)
{
    return "F:/" + std::string(name);
}

Deki::IFileSystem* FilesFor(const char* path)
{
    return Deki::FileSystem::IsInitialized() ? Deki::FileSystem::GetFileSystemForPath(path) : nullptr;
}
#else
std::filesystem::path Folder()
{
#ifdef _WIN32
    const char* base = std::getenv("LOCALAPPDATA");
    const std::filesystem::path folder = base ? std::filesystem::path(base) : std::filesystem::path();
#else
    const char* data = std::getenv("XDG_DATA_HOME");
    const char* user = std::getenv("HOME");
    const std::filesystem::path folder = data   ? std::filesystem::path(data)
                                         : user ? std::filesystem::path(user) / ".local" / "share"
                                                : std::filesystem::path();
#endif
    return folder.empty() ? folder : folder / "CrowPanelHomeDashboard";
}
#endif
}

#ifdef ESP_PLATFORM
std::string Read(std::string_view name)
{
    const CameraRest rest;
    const std::string path = PathOf(name);
    Deki::IFileSystem* fs = FilesFor(path.c_str());
    if (!fs || !fs->FileExists(path.c_str()))
    {
        return {};
    }
    const auto file = fs->OpenFile(path.c_str(), Deki::IFileSystem::OpenMode::ReadBinary);
    if (!file)
    {
        return {};
    }
    std::string text(static_cast<size_t>(std::max(0L, fs->GetFileSize(file))), '\0');
    text.resize(fs->ReadFile(file, text.data(), text.size()));
    fs->CloseFile(file);
    return text;
}

bool Write(std::string_view name, const std::string& text)
{
    const CameraRest rest;
    const std::string path = PathOf(name);
    Deki::IFileSystem* fs = FilesFor(path.c_str());
    const auto file = fs ? fs->OpenFile(path.c_str(), Deki::IFileSystem::OpenMode::WriteBinary) : nullptr;
    if (!file)
    {
        return false;
    }
    const bool ok = text.empty() || fs->WriteFile(file, text.data(), text.size()) == text.size();
    fs->CloseFile(file);
    return ok;
}

std::string PictureFolder()
{
    return "S:/pictures/";
}

std::vector<std::string> PictureFiles(size_t most)
{
    std::vector<std::string> files;
    const std::string folder = PictureFolder();
    Deki::IFileSystem* fs = FilesFor(folder.c_str());
    char real[128];
    // Without a card its letter goes to another file system, where there is
    // no such folder
    if (!fs || !fs->ConvertPath("S:/pictures", real, sizeof(real)))
    {
        return files;
    }
    if (DIR* dir = opendir(real))
    {
        while (const dirent* entry = readdir(dir))
        {
            if (IsPng(entry->d_name) && files.size() < most)
            {
                files.emplace_back(entry->d_name);
            }
        }
        closedir(dir);
    }
    std::ranges::sort(files);
    return files;
}
#else
std::string Read(std::string_view name)
{
    std::ifstream in(Folder() / name, std::ios::binary);
    return in ? std::string(std::istreambuf_iterator<char>(in), {}) : std::string();
}

bool Write(std::string_view name, const std::string& text)
{
    const std::filesystem::path folder = Folder();
    // Nowhere of the user's own: not in the project instead
    if (folder.empty())
    {
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::ofstream out(folder / name, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    return !out.fail();
}

std::string PictureFolder()
{
    const std::filesystem::path folder = Folder();
    return folder.empty() ? std::string() : (folder / "pictures").generic_string() + "/";
}

std::vector<std::string> PictureFiles(size_t most)
{
    std::vector<std::string> files;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(PictureFolder(), error))
    {
        std::string name = entry.path().filename().string();
        if (IsPng(name) && files.size() < most)
        {
            files.push_back(std::move(name));
        }
    }
    std::ranges::sort(files);
    return files;
}
#endif

}
