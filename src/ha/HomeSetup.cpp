#include "ha/HomeSetup.h"

#include "ha/Places.h"
#include "net/Socket.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// In bytes; longer ones would not fit a tile anyway
constexpr size_t kMaxName = 48;

// `text` cut to `most` bytes, never through the middle of a character.
std::string Cut(std::string text, size_t most)
{
    if (text.size() > most)
    {
        while (most > 0 && (static_cast<unsigned char>(text[most]) & 0xC0) == 0x80)
        {
            --most;
        }
        text.resize(most);
    }
    return text;
}

std::string ReadEntity(const JsonView& value)
{
    std::string id = value.Text();
    return IsEntityId(id) ? id : std::string();
}

void ReadNamed(const JsonView& list, size_t most, std::vector<NamedEntity>& out)
{
    list.ForEachItem(
        [&](const JsonView& item)
        {
            NamedEntity e{ .name = Cut(item["name"].Text(), kMaxName), .entity = ReadEntity(item["entity"]) };
            if (!e.entity.empty() && out.size() < most)
            {
                out.push_back(std::move(e));
            }
        });
}

std::string Field(std::string_view name, std::string_view value)
{
    return JsonQuote(name) + ":" + JsonQuote(value);
}

std::string NamedList(const std::vector<NamedEntity>& list)
{
    std::string out = "[";
    for (const NamedEntity& e : list)
    {
        out += (out.size() > 1 ? ",{" : "{") + Field("name", e.name) + "," + Field("entity", e.entity) + "}";
    }
    return out + "]";
}

// Only what a scene may set: never a lock.
bool CanKeep(std::string_view id)
{
    static constexpr std::array<std::string_view, 8> kDomains{ "light", "climate",       "cover",      "switch",
                                                               "fan",   "input_boolean", "humidifier", "water_heater" };
    return std::ranges::contains(kDomains, DomainOf(id));
}

void ReadScenes(const JsonView& list, std::vector<ScenePlan>& out)
{
    list.ForEachItem(
        [&out](const JsonView& item)
        {
            ScenePlan scene{ .name = Cut(item["name"].Text(), kMaxName), .entity = ReadEntity(item["entity"]) };
            item["kept"].ForEachItem(
                [&scene](const JsonView& one)
                {
                    KeptState kept{ .entity = ReadEntity(one["id"]), .on = one["on"].Bool() };
                    if (!CanKeep(kept.entity) || scene.kept.size() >= kMaxKept)
                    {
                        return;
                    }
                    const auto whole = [&one](std::string_view key, double least, double most) -> std::optional<int>
                    {
                        const std::optional<double> value = one[key].Number();
                        return value ? std::optional(static_cast<int>(std::clamp(*value, least, most))) : std::nullopt;
                    };
                    kept.percent = whole("percent", 1.0, 100.0);
                    kept.kelvin = whole("kelvin", 1000.0, 12000.0);
                    kept.hue = whole("hue", 0.0, 360.0);
                    kept.saturation = whole("saturation", 0.0, 100.0);
                    kept.position = whole("position", 0.0, 100.0);
                    kept.mode = Cut(one["mode"].Text(), kMaxName);
                    if (const std::optional<double> target = one["target"].Number())
                    {
                        kept.target = static_cast<float>(*target);
                    }
                    scene.kept.push_back(std::move(kept));
                });
            if ((!scene.entity.empty() || !scene.kept.empty()) && out.size() < kMaxScenes)
            {
                out.push_back(std::move(scene));
            }
        });
}

std::string SceneList(const std::vector<ScenePlan>& scenes)
{
    std::string out = "[";
    for (const ScenePlan& scene : scenes)
    {
        out += (out.size() > 1 ? ",{" : "{") + Field("name", scene.name) + "," + Field("entity", scene.entity) +
               ",\"kept\":[";
        for (size_t i = 0; i < scene.kept.size(); ++i)
        {
            const KeptState& k = scene.kept[i];
            out += (i > 0 ? ",{" : "{") + Field("id", k.entity) + ",\"on\":" + (k.on ? "true" : "false");
            for (const auto& [key, value] :
                 { std::pair("percent", k.percent), std::pair("kelvin", k.kelvin), std::pair("hue", k.hue),
                   std::pair("saturation", k.saturation), std::pair("position", k.position) })
            {
                if (value)
                {
                    out += std::format(",\"{}\":{}", key, *value);
                }
            }
            if (!k.mode.empty())
            {
                out += "," + Field("mode", k.mode);
            }
            if (k.target)
            {
                out += std::format(",\"target\":{:.1f}", *k.target);
            }
            out += "}";
        }
        out += "]}";
    }
    return out + "]";
}

std::string IdList(const std::vector<std::string>& ids)
{
    std::string out = "[";
    for (const std::string& id : ids)
    {
        out += (out.size() > 1 ? "," : "") + JsonQuote(id);
    }
    return out + "]";
}

void ReadIds(const JsonView& json, size_t most, std::vector<std::string>& out)
{
    json.ForEachItem(
        [most, &out](const JsonView& item)
        {
            std::string id = ReadEntity(item);
            if (!id.empty() && out.size() < most)
            {
                out.push_back(std::move(id));
            }
        });
}

// The kinds of page: in the JSON, and as they come
struct PageKind
{
    MenuPage::Kind kind;
    std::string_view key;
    std::string_view name;
    std::string_view icon;
};
constexpr std::array<PageKind, 8> kPageKinds{ {
    { MenuPage::Kind::Home, "home", "Home", "house" },
    { MenuPage::Kind::Lights, "lights", "Lights", "bulb" },
    { MenuPage::Kind::Heating, "heating", "Climate", "thermo" },
    { MenuPage::Kind::Blinds, "blinds", "Blinds", "blinds" },
    { MenuPage::Kind::Security, "security", "Security", "shield" },
    { MenuPage::Kind::Media, "media", "Media", "speaker" },
    { MenuPage::Kind::Plugs, "plugs", "Switches", "plug" },
    { MenuPage::Kind::Own, "own", "Page", "star" },
} };

constexpr std::array<std::string_view, 3> kSizeKeys{ "small", "wide", "big" };

using Sizes = std::map<std::string, TileSize, std::less<>>;

// Those of `ids` that have one
std::string SizeList(const std::vector<std::string>& ids, const Sizes& sizes)
{
    std::string out;
    for (const std::string& id : ids)
    {
        if (const auto size = sizes.find(id); size != sizes.end())
        {
            out += (out.empty() ? "" : ",") + JsonQuote(id) + ":" +
                   JsonQuote(kSizeKeys[static_cast<size_t>(size->second)]);
        }
    }
    return out.empty() ? out : ",\"sizes\":{" + out + "}";
}

void ReadSizes(const JsonView& json, const std::vector<std::string>& ids, Sizes& sizes)
{
    for (const std::string& id : ids)
    {
        const auto size = std::ranges::find(kSizeKeys, json[id].Text());
        if (size != kSizeKeys.end())
        {
            sizes[id] = static_cast<TileSize>(size - kSizeKeys.begin());
        }
    }
}

// `more`: where the page of cards was, that older setups have.
void ReadMenu(const JsonView& list, std::vector<MenuPage>& out, std::optional<size_t>& more)
{
    list.ForEachItem(
        [&out, &more](const JsonView& item)
        {
            if (item["kind"].Text() == "more")
            {
                more = out.size();
                return;
            }
            const auto kind = std::ranges::find(kPageKinds, item["kind"].Text(), &PageKind::key);
            if (kind == kPageKinds.end() || out.size() >= kMaxPages ||
                (kind->kind != MenuPage::Kind::Own && std::ranges::contains(out, kind->kind, &MenuPage::kind)))
            {
                return;
            }
            MenuPage page{ .kind = kind->kind,
                           .name = Cut(item["name"].Text(), kMaxName),
                           .icon = Cut(item["icon"].Text(), kMaxName) };
            if (page.kind == MenuPage::Kind::Own)
            {
                ReadIds(item["devices"], kMaxPageDevices, page.devices);
                const std::string of = item["of"].Text();
                // Kept before there was "of": by the name and icon of a kind
                const auto was = std::ranges::find_if(
                    kPageKinds, [&](const PageKind& k)
                    { return of.empty() ? k.name == page.name && k.icon == page.icon : k.key == of; });
                page.of = was != kPageKinds.end() ? was->kind : MenuPage::Kind::Own;
                ReadSizes(item["sizes"], page.devices, page.sizes);
            }
            out.push_back(std::move(page));
        });
    // The way back to the rooms is always there
    if (!out.empty() && !std::ranges::contains(out, MenuPage::Kind::Home, &MenuPage::kind))
    {
        out.insert(out.begin(), { .kind = MenuPage::Kind::Home });
        out.resize(std::min(out.size(), kMaxPages));
    }
}

std::string MenuList(const std::vector<MenuPage>& menu)
{
    std::string out = "[";
    for (const MenuPage& page : menu)
    {
        out += (out.size() > 1 ? ",{" : "{") +
               Field("kind", std::ranges::find(kPageKinds, page.kind, &PageKind::kind)->key) + "," +
               Field("name", page.name) + "," + Field("icon", page.icon) + ",\"devices\":" + IdList(page.devices) +
               SizeList(page.devices, page.sizes);
        if (page.of != MenuPage::Kind::Own)
        {
            out += "," + Field("of", std::ranges::find(kPageKinds, page.of, &PageKind::kind)->key);
        }
        out += "}";
    }
    return out + "]";
}

// The single devices, by the name they have in the JSON
template <typename Setup, typename Fn>
void EachSingle(Setup& setup, Fn&& fn)
{
    fn("media", setup.media);
    fn("weather", setup.weather);
    fn("vacuum", setup.vacuum);
    fn("lock", setup.lock);
    fn("doorbell", setup.doorbell);
    fn("camera", setup.camera);
    fn("power", setup.power);
    fn("grid", setup.grid);
    fn("solar", setup.solar);
    fn("returned", setup.returned);
}
}

bool IsEntityId(std::string_view id)
{
    const size_t dot = id.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 == id.size() || id.size() > 255)
    {
        return false;
    }
    return std::ranges::all_of(id, [](char c)
                               { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.'; }) &&
           id.find('.', dot + 1) == std::string_view::npos;
}

bool IsMeterId(std::string_view id)
{
    std::string plain(id);
    if (const size_t colon = plain.find(':'); colon != std::string::npos)
    {
        plain[colon] = '.';
    }
    return IsEntityId(plain);
}

std::vector<std::string> MetersOf(std::string_view meters)
{
    constexpr size_t kMost = 8;
    std::vector<std::string> out;
    while (!meters.empty() && out.size() < kMost)
    {
        const size_t end = std::min(meters.find(' '), meters.size());
        if (const std::string_view one = meters.substr(0, end); IsMeterId(one))
        {
            out.emplace_back(one);
        }
        meters.remove_prefix(std::min(end + 1, meters.size()));
    }
    return out;
}

std::string_view DomainOf(std::string_view id)
{
    return id.substr(0, id.find('.'));
}

TileSize SizeOn(const MenuPage& page, std::string_view device)
{
    const auto size = page.sizes.find(device);
    return size != page.sizes.end() ? size->second : DomainOf(device) == "camera" ? TileSize::Big : TileSize::Small;
}

std::vector<std::string> HomeSetup::Entities() const
{
    std::vector<std::string> out;
    const auto add = [&out](const std::string& id)
    {
        // No device: what it says is put together from the meters
        if (!id.empty() && id != kEnergyToday)
        {
            out.push_back(id);
        }
    };
    for (const RoomPlan& room : rooms)
    {
        std::ranges::for_each(room.lights, add);
        add(room.climate);
        add(room.temperature);
        add(room.humidity);
        std::ranges::for_each(room.devices, add);
    }
    for (const NamedEntity& blind : blinds)
    {
        add(blind.entity);
    }
    std::ranges::for_each(loose, add);
    for (const NamedEntity& alarm : alarms)
    {
        add(alarm.entity);
    }
    for (const MenuPage& page : menu)
    {
        std::ranges::for_each(page.devices, add);
    }
    // Not the scenes: they have no state to show. Nor the camera, whose picture
    // is asked for, nor the energy meters: their hours come from Home
    // Assistant's statistics.
    for (const std::string* id : { &media, &weather, &vacuum, &lock, &doorbell, &power })
    {
        add(*id);
    }
    std::ranges::sort(out);
    const auto twice = std::ranges::unique(out);
    out.erase(twice.begin(), twice.end());
    return out;
}

std::string ToJson(const HomeSetup& setup)
{
    std::string out = "{" + Field("server", setup.server) + "," + Field("token", setup.token) + ",\"rooms\":[";
    for (size_t i = 0; i < setup.rooms.size(); ++i)
    {
        const RoomPlan& room = setup.rooms[i];
        out += (i > 0 ? ",{" : "{") + Field("area", room.area) + "," + Field("name", room.name) + "," +
               Field("floor", room.floor) + ",\"lights\":" + IdList(room.lights) +
               ",\"devices\":" + IdList(room.devices) + "," + Field("climate", room.climate) + "," +
               Field("temperature", room.temperature) + "," + Field("humidity", room.humidity) + "," +
               Field("picture", room.picture);
        if (room.size != TileSize::Small)
        {
            out += "," + Field("size", kSizeKeys[static_cast<size_t>(room.size)]);
        }
        if (!room.order.empty())
        {
            out += ",\"order\":" + IdList(room.order) + SizeList(room.order, room.sizes);
        }
        out += "}";
    }
    out += "],\"blinds\":" + NamedList(setup.blinds) + ",\"scenes\":" + SceneList(setup.scenes) +
           ",\"menu\":" + MenuList(setup.menu) + ",\"widgets\":true";
    EachSingle(setup, [&out](std::string_view name, const std::string& id) { out += "," + Field(name, id); });
    out += std::string(",\"follows\":") + (setup.follows ? "true" : "false") + ",\"hidden\":" + IdList(setup.hidden) +
           ",\"loose\":" + IdList(setup.loose) + ",\"parked\":" + IdList(setup.parked) +
           ",\"alarms\":" + NamedList(setup.alarms) + ",\"muted\":" + IdList(setup.muted);
    return out + "}";
}

HomeSetup FromJson(const JsonView& json)
{
    HomeSetup setup;
    setup.server = json["server"].Text();
    setup.token = json["token"].Text();
    json["rooms"].ForEachItem(
        [&setup](const JsonView& item)
        {
            RoomPlan room;
            room.area = Cut(item["area"].Text(), kMaxName);
            room.name = Cut(item["name"].Text(), kMaxName);
            room.floor = Cut(item["floor"].Text(), kMaxName);
            ReadIds(item["lights"], kMaxRoomLights, room.lights);
            ReadIds(item["devices"], kMaxRoomDevices, room.devices);
            room.climate = ReadEntity(item["climate"]);
            room.temperature = ReadEntity(item["temperature"]);
            room.humidity = ReadEntity(item["humidity"]);
            room.picture = Cut(item["picture"].Text(), kMaxName);
            const auto size = std::ranges::find(kSizeKeys, item["size"].Text());
            room.size = size != kSizeKeys.end() ? static_cast<TileSize>(size - kSizeKeys.begin()) : TileSize::Small;
            ReadIds(item["order"], kMaxRoomTiles, room.order);
            ReadSizes(item["sizes"], room.order, room.sizes);
            if (!room.name.empty() && setup.rooms.size() < kMaxRooms)
            {
                setup.rooms.push_back(std::move(room));
            }
        });
    ReadNamed(json["blinds"], kMaxBlinds, setup.blinds);
    ReadScenes(json["scenes"], setup.scenes);
    std::optional<size_t> more;
    ReadMenu(json["menu"], setup.menu, more);
    EachSingle(setup,
               [&json](std::string_view name, std::string& id)
               {
                   const bool meters = name == "grid" || name == "solar" || name == "returned";
                   id = !meters                               ? ReadEntity(json[name])
                        : MetersOf(json[name].Text()).empty() ? std::string()
                                                              : json[name].Text();
               });
    setup.follows = json["follows"].Bool();
    ReadIds(json["hidden"], kMaxHidden, setup.hidden);
    ReadIds(json["loose"], kMaxLoose, setup.loose);
    ReadIds(json["parked"], kMaxHidden, setup.parked);
    ReadNamed(json["alarms"], kMaxAlarms, setup.alarms);
    ReadIds(json["muted"], kMaxAlarms, setup.muted);
    // Kept when the panel had a page of cards: what was on it is on a page like
    // any other now. One somebody had hidden stays away
    if (!json["widgets"].Valid() && setup.Configured() && (more || setup.menu.empty()))
    {
        AddOverview(setup, more.value_or(kMaxPages));
    }
    return setup;
}

std::vector<MenuPage> MenuOf(const std::vector<MenuPage>& menu, const std::function<bool(MenuPage::Kind)>& has)
{
    std::vector<MenuPage> out = menu;
    if (out.empty())
    {
        for (const PageKind& kind : kPageKinds)
        {
            if (kind.kind != MenuPage::Kind::Own)
            {
                out.push_back({ .kind = kind.kind });
            }
        }
    }
    std::erase_if(out, [&has](const MenuPage& page)
                  { return page.kind != MenuPage::Kind::Own && page.kind != MenuPage::Kind::Home && !has(page.kind); });
    std::ranges::transform(out, out.begin(), Dressed);
    return out;
}

std::string_view IconFor(std::string_view name)
{
    using Pair = std::pair<std::string_view, std::string_view>;
    static constexpr std::array<Pair, 30> kWords{ {
        { "camera", "camera" }, { "garden", "leaf" },    { "plant", "leaf" },     { "outside", "leaf" },
        { "light", "bulb" },    { "lamp", "bulb" },      { "heat", "flame" },     { "climate", "thermo" },
        { "blind", "blinds" },  { "curtain", "blinds" }, { "laundry", "washer" }, { "wash", "washer" },
        { "garage", "car" },    { "car", "car" },        { "music", "play" },     { "media", "play" },
        { "movie", "film" },    { "cinema", "film" },    { "tv", "tv" },          { "door", "door" },
        { "window", "window" }, { "secur", "shield" },   { "safe", "shield" },    { "alarm", "shield" },
        { "energy", "bolt" },   { "power", "bolt" },     { "solar", "solar" },    { "water", "drop" },
        { "night", "moon" },    { "sleep", "moon" },
    } };
    std::string small(name);
    for (char& c : small)
    {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    }
    // At the start of a word: no car in "Oscar"
    const auto fits = [&small](const Pair& pair)
    { return small.starts_with(pair.first) || small.contains(" " + std::string(pair.first)); };
    const auto found = std::ranges::find_if(kWords, fits);
    return found != kWords.end() ? found->second : std::string_view("star");
}

MenuPage Dressed(MenuPage page)
{
    const PageKind& kind = *std::ranges::find(kPageKinds, page.kind, &PageKind::kind);
    page.name = page.name.empty() ? std::string(kind.name) : page.name;
    page.icon = page.icon.empty() ? std::string(kind.icon) : page.icon;
    return page;
}

std::vector<MenuPage> PlainMenu()
{
    return { MenuPage{ .kind = MenuPage::Kind::Home } };
}

std::vector<MenuPage> KindPages(const HomeSetup& setup)
{
    using Kind = MenuPage::Kind;
    std::vector<MenuPage> out = MenuOf({}, [&setup](Kind kind) { return CountOf(setup, kind) >= 1; });
    std::erase_if(out, [](const MenuPage& page) { return page.kind == Kind::Home; });
    for (MenuPage& page : out)
    {
        page.name.clear();
        page.icon.clear();
    }
    return out;
}

std::string NoAnswer(const ServerAddress& server)
{
    std::string out = "No answer from " + server.Url() + ". Is Home Assistant on?";
    if (server.secure)
    {
        out += " A certificate Home Assistant made itself cannot be checked: then use the http address for "
               "inside your home.";
    }
    return out;
}

std::string ServerAddress::Url() const
{
    return (secure ? "https://" : "http://") + host + (secure && port == 443 ? std::string() : ":" + std::to_string(port));
}

std::optional<ServerAddress> ReadAddress(std::string_view typed, std::string& why)
{
    while (!typed.empty() && typed.front() == ' ')
    {
        typed.remove_prefix(1);
    }
    ServerAddress address;
    if (typed.starts_with("https://"))
    {
        if (!Socket::CanSecure())
        {
            why = "This computer cannot use https addresses; the panel can. Use the one for inside your home, "
                  "such as http://192.168.1.20:8123";
            return std::nullopt;
        }
        typed.remove_prefix(8);
        address.secure = true;
        // As a browser has it
        address.port = 443;
    }
    else if (typed.starts_with("http://"))
    {
        typed.remove_prefix(7);
    }
    typed = typed.substr(0, typed.find_first_of("/?# "));
    const size_t colon = typed.find(':');
    address.host = std::string(typed.substr(0, colon));
    const bool hostOk = !address.host.empty() && address.host.size() < 128 &&
                        std::ranges::all_of(
                            address.host,
                            [](char c)
                            {
                                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                                       c == '.' || c == '-' || c == '_';
                            });
    bool portOk = true;
    if (colon != std::string_view::npos)
    {
        const std::string_view port = typed.substr(colon + 1);
        const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), address.port);
        portOk = error == std::errc() && end == port.data() + port.size() && address.port != 0;
    }
    if (!hostOk || !portOk)
    {
        why = "That does not look like an address. It should look like http://192.168.1.20:8123";
        return std::nullopt;
    }
    return address;
}

}
