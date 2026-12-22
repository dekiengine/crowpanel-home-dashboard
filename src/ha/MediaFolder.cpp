#include "ha/MediaFolder.h"

#include "ha/HomeSetup.h"
#include "ha/Words.h"

#include <algorithm>
#include <array>
#include <format>

namespace Home
{

namespace
{
constexpr size_t kMostItems = 1000;

bool SameWord(std::string_view a, std::string_view b)
{
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
    return std::ranges::equal(a, b, {}, low, low);
}
}

std::string MediaMessage(int id, const MediaAsk& ask)
{
    return std::format(R"({{"id":{},"type":"media_source/{}","media_content_id":{}}})", id,
                       ask.where ? "resolve_media" : "browse_media", JsonQuote(ask.id));
}

MediaAnswer ReadMedia(const JsonView& result)
{
    MediaAnswer out{ .title = result["title"].Text(), .url = result["url"].Text() };
    result["children"].ForEachItem(
        [&out](const JsonView& child)
        {
            if (out.items.size() >= kMostItems)
            {
                return;
            }
            MediaItem item{ .id = child["media_content_id"].Text(),
                            .title = child["title"].Text(),
                            .opens = child["can_expand"].Bool() };
            const std::string type = child["media_content_type"].Text();
            const bool picture = !item.opens && (type.starts_with("image/") || child["media_class"].Text() == "image");
            // Some places do not say of what kind it is: then it is tried
            item.photo = picture && (type == "image/jpeg" || type == "image/jpg" || type == "image/png" ||
                                     !type.starts_with("image/"));
            item.strange = picture && !item.photo;
            // Places with nothing but sound
            const bool sounds = item.id == "media-source://radio_browser" || item.id == "media-source://tts";
            if (!item.id.empty() && !sounds && (item.opens || picture))
            {
                out.items.push_back(std::move(item));
            }
        });
    return out;
}

const MediaItem* PhotoFolder(const std::vector<MediaItem>& items)
{
    constexpr std::array<std::string_view, 10> kNames{ "photos",   "photo",  "pictures", "images",  "fotos",
                                                       "imagenes", "bilder", "immagini", "imagens", "afbeeldingen" };
    for (const std::string_view name : kNames)
    {
        const auto found = std::ranges::find_if(items, [name](const MediaItem& item)
                                                { return item.opens && SameWord(item.title, name); });
        if (found != items.end())
        {
            return &*found;
        }
    }
    return nullptr;
}

std::optional<HttpPlace> PlaceOf(const std::string& url, const std::string& server, const std::string& token)
{
    // Nothing that could end the line it goes in
    if (url.empty() || std::ranges::any_of(url, [](char c) { return static_cast<unsigned char>(c) < 32 || c == 127; }))
    {
        return std::nullopt;
    }
    std::string why;
    const std::optional<ServerAddress> home = ReadAddress(server, why);
    if (!home)
    {
        return std::nullopt;
    }
    HttpPlace out;
    std::string path;
    if (url.front() == '/')
    {
        out = { .host = home->host, .port = home->port, .secure = home->secure, .bearer = token };
        path = url;
    }
    else
    {
        const size_t start = url.find("://");
        const size_t slash = start == std::string::npos ? start : url.find('/', start + 3);
        if (slash == std::string::npos || (!url.starts_with("http://") && !url.starts_with("https://")))
        {
            return std::nullopt;
        }
        out.secure = url.starts_with("https://");
        out.port = out.secure ? 443 : 80;
        out.host = url.substr(start + 3, slash - start - 3);
        if (const size_t colon = out.host.find(':'); colon != std::string::npos)
        {
            const std::optional<double> port = JsonView::Parse(std::string_view(out.host).substr(colon + 1)).Number();
            if (!port || *port < 1.0 || *port > 65535.0)
            {
                return std::nullopt;
            }
            out.port = static_cast<uint16_t>(*port);
            out.host.resize(colon);
        }
        // A name in front of the address is somebody else's business
        if (out.host.empty() || out.host.find('@') != std::string::npos)
        {
            return std::nullopt;
        }
        if (out.host == home->host && out.port == home->port && out.secure == home->secure)
        {
            out.bearer = token;
        }
        path = url.substr(slash);
    }
    for (const char c : path)
    {
        c == ' ' ? out.path += "%20" : out.path += c;
    }
    return out;
}

}
