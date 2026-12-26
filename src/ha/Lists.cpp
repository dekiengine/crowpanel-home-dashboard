#include "ha/Lists.h"

#include <algorithm>
#include <chrono>
#include <format>

namespace Home
{

namespace
{
// Of a list with hundreds, the first: the panel shows a few at a time
constexpr size_t kMostItems = 200;

// "2026-12-19T10:00:00+01:00", or {"dateTime": ...} / {"date": ...} as other
// answers have it
std::string TimeOf(const JsonView& value, bool& day)
{
    if (value.IsString())
    {
        const std::string text = value.Text();
        day = text.size() == 10;
        return text;
    }
    if (const JsonView date = value["date"]; date.IsString())
    {
        day = true;
        return date.Text();
    }
    day = false;
    return value["dateTime"].Text();
}
}

bool Subscribes(ListKind kind)
{
    return kind == ListKind::Events || kind == ListKind::Items;
}

std::string ListMessage(int id, const ListAsk& ask)
{
    const std::string start = std::format("{{\"id\":{},\"type\":", id);
    switch (ask.kind)
    {
        case ListKind::Events:
            return start + "\"calendar/event/subscribe\",\"entity_id\":" + JsonQuote(ask.entity) +
                   ",\"start\":" + JsonQuote(ask.from) + ",\"end\":" + JsonQuote(ask.to) + "}";
        case ListKind::Items: return start + "\"todo/item/subscribe\",\"entity_id\":" + JsonQuote(ask.entity) + "}";
        case ListKind::Music:
        {
            std::string out = start + "\"media_player/browse_media\",\"entity_id\":" + JsonQuote(ask.entity);
            if (!ask.contentId.empty())
            {
                out += ",\"media_content_id\":" + JsonQuote(ask.contentId) +
                       ",\"media_content_type\":" + JsonQuote(ask.contentType);
            }
            return out + "}";
        }
        default: return {};
    }
}

std::vector<ListItem> ReadItems(const JsonView& event)
{
    std::vector<ListItem> out;
    event["items"].ForEachItem(
        [&out](const JsonView& item)
        {
            if (out.size() >= kMostItems)
            {
                return;
            }
            bool day = false;
            out.push_back({ .id = item["uid"].Text(),
                            .text = item["summary"].Text(),
                            .when = TimeOf(item["due"], day),
                            .allDay = day,
                            .done = item["status"].Text() == "completed" });
        });
    // What is still to do first, as Home Assistant's own page has it
    std::ranges::stable_partition(out, [](const ListItem& item) { return !item.done; });
    return out;
}

std::vector<ListItem> ReadEvents(const JsonView& event)
{
    std::vector<ListItem> out;
    event["events"].ForEachItem(
        [&out](const JsonView& one)
        {
            if (out.size() >= kMostItems)
            {
                return;
            }
            bool day = false;
            ListItem item{ .id = one["uid"].Text(), .text = one["summary"].Text() };
            item.when = TimeOf(one["start"], day);
            item.allDay = one["all_day"].Bool(day);
            out.push_back(std::move(item));
        });
    return out;
}

std::vector<ListItem> ReadMusic(const JsonView& result, std::string& title)
{
    title = result["title"].Text();
    std::vector<ListItem> out;
    result["children"].ForEachItem(
        [&out](const JsonView& child)
        {
            if (out.size() >= kMostItems)
            {
                return;
            }
            out.push_back({ .id = child["media_content_id"].Text(),
                            .type = child["media_content_type"].Text(),
                            .text = child["title"].Text(),
                            .opens = child["can_expand"].Bool(),
                            .plays = child["can_play"].Bool() });
        });
    return out;
}

ServiceCall TickItem(const std::string& list, const ListItem& item, bool done)
{
    ServiceCall call = Plain(list, "update_item");
    call.data = "\"item\":" + JsonQuote(item.id.empty() ? item.text : item.id) +
                ",\"status\":" + JsonQuote(done ? "completed" : "needs_action");
    return call;
}

ServiceCall AddItem(const std::string& list, const std::string& text)
{
    ServiceCall call = Plain(list, "add_item");
    call.data = "\"item\":" + JsonQuote(text);
    return call;
}

ServiceCall RemoveItem(const std::string& list, const ListItem& item)
{
    ServiceCall call = Plain(list, "remove_item");
    call.data = "\"item\":" + JsonQuote(item.id.empty() ? item.text : item.id);
    return call;
}

ServiceCall PlayMusic(const std::string& player, const ListItem& item)
{
    ServiceCall call = Plain(player, "play_media");
    call.data = "\"media_content_id\":" + JsonQuote(item.id) + ",\"media_content_type\":" + JsonQuote(item.type);
    return call;
}

std::string IsoTime(int64_t seconds)
{
    const std::chrono::sys_seconds at{ std::chrono::seconds(seconds) };
    return std::format("{:%Y-%m-%dT%H:%M:%S}+00:00", at);
}

}
