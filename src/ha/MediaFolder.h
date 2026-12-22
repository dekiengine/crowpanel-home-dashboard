#pragma once

// The pictures in Home Assistant's Media: what is in a folder of it, and where
// a picture there is fetched from. Text in, text out, so tests/ can check
// them.

#include "net/Http.h"
#include "net/Json.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// "My media": what somebody puts there in Home Assistant itself
inline constexpr std::string_view kMyMedia = "media-source://media_source";

struct MediaAsk
{
    int serial = 0;
    // Its media_content_id; empty for the list of all the places there are
    std::string id{};
    // Where to fetch that picture, not what is in it
    bool where = false;
};

struct MediaItem
{
    std::string id{};
    std::string title{};
    // It holds more
    bool opens = false;
    // A picture the panel can read, and one it cannot (HEIC, WebP...)
    bool photo = false;
    bool strange = false;

    bool operator==(const MediaItem&) const = default;
};

struct MediaAnswer
{
    int serial = 0;
    // Home Assistant would not: there is no such folder
    bool refused = false;
    // The link went before it said anything
    bool lost = false;
    std::string title{};
    std::vector<MediaItem> items{};
    // Where: a path on the server, or a whole address
    std::string url{};
};

std::string MediaMessage(int id, const MediaAsk& ask);
// Out of the result of either.
MediaAnswer ReadMedia(const JsonView& result);

// Of the folders there, the one that is called what a folder of photos is
// called; nothing when there is none.
const MediaItem* PhotoFolder(const std::vector<MediaItem>& items);

// `url` as Home Assistant at `server` gave it. The key goes to that server
// only. Nothing when it makes no sense.
std::optional<HttpPlace> PlaceOf(const std::string& url, const std::string& server, const std::string& token);

}
