#pragma once

// Lists Home Assistant keeps apart from a device's state, which the inspector
// shows while the device is picked: a calendar's next events, a to-do list's
// items, and what a player can play. Text in, text out, so tests/ can check
// them.

#include "ha/Messages.h"
#include "net/Json.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Home
{

enum class ListKind : uint8_t
{
    None,
    // A calendar's next events
    Events,
    // A to-do list's items
    Items,
    // What a player can play: its favourites, playlists, radio...
    Music,
};

// What is asked for: Home Assistant answers once, or again each time the list
// changes.
struct ListAsk
{
    ListKind kind = ListKind::None;
    std::string entity{};
    // Music: where in the player's library; empty for the top
    std::string contentId{};
    std::string contentType{};
    // A calendar's: from and to, ISO 8601
    std::string from{};
    std::string to{};
    // Comes back with the answer
    int serial = 0;

    bool operator==(const ListAsk&) const = default;
};

struct ListItem
{
    // A to-do item's uid; a piece of music's media_content_id
    std::string id{};
    // A piece of music's media_content_type
    std::string type{};
    std::string text{};
    // When: a calendar event's start, a to-do item's due
    std::string when{};
    bool allDay = false;
    // A to-do item that is done
    bool done = false;
    // Music that holds more, and music that can be played
    bool opens = false;
    bool plays = false;

    bool operator==(const ListItem&) const = default;
};

// What came back.
struct ListAnswer
{
    int serial = 0;
    std::vector<ListItem> items{};
    // Of music: the name of where it is
    std::string title{};
    // Home Assistant would not
    bool failed = false;

    bool operator==(const ListAnswer&) const = default;
};

// The message that asks; Events and Items are subscriptions, kept until
// unsubscribed.
std::string ListMessage(int id, const ListAsk& ask);
bool Subscribes(ListKind kind);

// From an event of a subscription, or the result of a browse.
std::vector<ListItem> ReadItems(const JsonView& event);
std::vector<ListItem> ReadEvents(const JsonView& event);
std::vector<ListItem> ReadMusic(const JsonView& result, std::string& title);

// A to-do item done, or to do again.
ServiceCall TickItem(const std::string& list, const ListItem& item, bool done);
// Something more to do.
ServiceCall AddItem(const std::string& list, const std::string& text);
// It off the list.
ServiceCall RemoveItem(const std::string& list, const ListItem& item);
ServiceCall PlayMusic(const std::string& player, const ListItem& item);

// "2026-12-18T09:00:00+00:00" of seconds since 1970.
std::string IsoTime(int64_t seconds);

}
