// Checks how the panel reads Home Assistant's messages and what it sends
// back, and the link itself against a small stand-in server in this file.
#include "art/ArtSettings.h"
#include "screen/ScreenSettings.h"
#include "art/Blend.h"
#include "art/ColourPaint.h"
#include "art/OpeningArt.h"
#include "art/Photo.h"
#include "cards/TileFill.h"
#include "cards/TileGrid.h"
#include "common/Glaze.h"
#include "common/HomeClock.h"
#include "common/Theme.h"
#include "common/TextEdit.h"
#include "ha/Can.h"
#include "ha/Details.h"
#include "ha/Entity.h"
#include "ha/FindHome.h"
#include "ha/Forecast.h"
#include "ha/Glides.h"
#include "ha/Travels.h"
#include "ha/HomeLink.h"
#include "ha/HomeList.h"
#include "ha/HomeSetup.h"
#include "ha/Kept.h"
#include "ha/MediaFolder.h"
#include "ha/Messages.h"
#include "ha/HomeRename.h"
#include "ha/HomeSync.h"
#include "ha/NewDevices.h"
#include "ha/PanelMenu.h"
#include "ha/Reach.h"
#include "ha/Thing.h"
#include "ha/Warnings.h"
#include "ha/Words.h"
#include "net/Http.h"
#include "net/Json.h"
#include "net/LinkWatch.h"
#include "net/WebSocket.h"
#include "live/LiveThings.h"
#include "live/ScaledPart.h"

#include <fstream>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <vector>

using namespace Home;
using namespace std::chrono_literals;

namespace
{
int s_Failed = 0;
int s_Checked = 0;

void Check(bool ok, const char* what, int line)
{
    ++s_Checked;
    if (!ok)
    {
        ++s_Failed;
        std::printf("FAILED line %d: %s\n", line, what);
    }
}
#define CHECK(...) Check(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

bool Near(std::optional<float> a, float b)
{
    return a && std::fabs(*a - b) < 0.01f;
}

void TestJson()
{
    const JsonView v =
        JsonView::Parse(R"( {"a": [1, -2.5e1, "x\"y\u00e9\ud83d\ude00"], "b": null, "c": {"d": true}} )");
    CHECK(v.IsObject());
    CHECK(v["b"].IsNull());
    CHECK(v["c"]["d"].Bool());
    CHECK(!v["nothing"].Valid());
    CHECK(!v["nothing"]["deeper"].Valid());
    std::vector<JsonView> items;
    v["a"].ForEachItem([&](const JsonView& i) { items.push_back(i); });
    CHECK(items.size() == 3);
    CHECK(items[0].Number() == 1.0 && items[1].Number() == -25.0);
    CHECK(items[2].Text() == "x\"y\xC3\xA9\xF0\x9F\x98\x80");
    CHECK(!items[2].Number());
    for (const char* bad : { "", "{", "[1,]", "{\"a\":}", "{\"a\" 1}", "tru", "1 2", "\"open", "{a:1}", "[1", "]" })
    {
        CHECK(!JsonView::Parse(bad).Valid());
    }
    CHECK(!JsonView::Parse(std::string(5000, '[') + std::string(5000, ']')).Valid());
    const std::string odd = "tab\t \"quote\" back\\slash\n\x01";
    CHECK(JsonView::Parse(JsonQuote(odd)).Text() == odd);
}

// As a server sends it: no mask
std::string ServerFrame(uint8_t first, std::string_view data)
{
    std::string out(1, static_cast<char>(first));
    if (data.size() < 126)
    {
        out += static_cast<char>(data.size());
    }
    else if (data.size() < 65536)
    {
        out += static_cast<char>(126);
        out += static_cast<char>(data.size() >> 8);
        out += static_cast<char>(data.size() & 255);
    }
    else
    {
        out += static_cast<char>(127);
        for (int shift = 56; shift >= 0; shift -= 8)
        {
            out += static_cast<char>((static_cast<uint64_t>(data.size()) >> shift) & 255);
        }
    }
    return out + std::string(data);
}

// Cuts one client frame off `in`; nothing while it is not whole
std::optional<std::pair<int, std::string>> ClientFrame(std::string& in)
{
    const auto byte = [&in](size_t i) { return static_cast<uint8_t>(in[i]); };
    if (in.size() < 6)
    {
        return std::nullopt;
    }
    size_t size = byte(1) & 127;
    size_t head = 2;
    const size_t extra = size == 126 ? 2 : size == 127 ? 8 : 0;
    if (in.size() < head + extra + 4)
    {
        return std::nullopt;
    }
    for (size_t i = 0; i < extra; ++i)
    {
        size = (i == 0 ? 0 : size << 8) | byte(head + i);
    }
    head += extra + 4;
    if (in.size() < head + size)
    {
        return std::nullopt;
    }
    std::string data = in.substr(head, size);
    for (size_t i = 0; i < size; ++i)
    {
        data[i] = static_cast<char>(data[i] ^ in[head - 4 + i % 4]);
    }
    const int opcode = byte(0) & 15;
    CHECK((byte(1) & 128) != 0);
    in.erase(0, head + size);
    return std::pair(opcode, data);
}

void TestFrames()
{
    const std::string large(70000, 'a');
    const std::string middle(300, 'b');
    const std::string bytes = ServerFrame(0x81, "hello") + ServerFrame(0x01, "two ") + ServerFrame(0x89, "p") +
                              ServerFrame(0x80, "parts") + ServerFrame(0x81, middle) + ServerFrame(0x81, large) +
                              ServerFrame(0x88, "");
    // However the network cuts the bytes up, the same comes out
    for (const size_t step : { size_t(1), size_t(7), size_t(1000), bytes.size() })
    {
        FrameReader reader;
        std::vector<FrameReader::Message> got;
        for (size_t at = 0; at < bytes.size(); at += step)
        {
            reader.Add(std::string_view(bytes).substr(at, step));
            while (auto message = reader.Next())
            {
                got.push_back(*message);
            }
        }
        CHECK(!reader.Broken());
        CHECK(got.size() == 6);
        if (got.size() == 6)
        {
            CHECK(got[0].data == "hello");
            CHECK(got[1].kind == FrameReader::Kind::Ping && got[1].data == "p");
            CHECK(got[2].data == "two parts");
            CHECK(got[3].data == middle && got[4].data == large);
            CHECK(got[5].kind == FrameReader::Kind::Close);
        }
    }
    FrameReader endless;
    endless.Add(std::string("\x81\x7F\x00\x00\x00\xFF\x00\x00\x00\x00", 10));
    CHECK(!endless.Next() && endless.Broken());
    for (const std::string& text : { std::string("hi"), middle, large })
    {
        std::string frame = EncodeFrame(1, text, 0x12345678);
        const auto back = ClientFrame(frame);
        CHECK(back && back->first == 1 && back->second == text && frame.empty());
    }
}

void TestAddress()
{
    std::string why;
    const auto url = [&why](std::string_view typed)
    {
        const auto a = ReadAddress(typed, why);
        return a ? a->Url() : std::string();
    };
    CHECK(url("192.168.1.20") == "http://192.168.1.20:8123");
    CHECK(url("  http://homeassistant.local:8123/lovelace/0 ") == "http://homeassistant.local:8123");
    CHECK(url("http://ha:80/") == "http://ha:80");
    // Secure, on 443 unless it says another
    CHECK(url("https://me.ui.nabu.casa") == "https://me.ui.nabu.casa" &&
          ReadAddress("https://me.ui.nabu.casa/", why)->secure);
    CHECK(ReadAddress("https://me.ui.nabu.casa", why)->port == 443 &&
          url("https://ha.home:8123") == "https://ha.home:8123");
    CHECK(!ReadAddress("http://ha.home", why)->secure);
    CHECK(HostHeader("ha", 443, true) == "ha" && HostHeader("ha", 8123, true) == "ha:8123" &&
          HostHeader("ha", 80, false) == "ha");
    CHECK(url("").empty() && url("http://").empty() && url("ha:99999").empty() && url("ha:").empty());
    CHECK(url("evil\r\nX: 1").empty());
}

HomeSetup Sample()
{
    HomeSetup setup;
    setup.server = "http://127.0.0.1:18123";
    setup.token = "SECRET-TOKEN";
    setup.rooms = { { .name = "Kitchen \"big\"",
                      .floor = "Down",
                      .lights = { "light.a", "light.b" },
                      .climate = "climate.k",
                      .temperature = "sensor.t",
                      .humidity = "",
                      .devices = { "switch.tv", "climate.old" } },
                    { .name = "Sal\xC3\xB3n",
                      .floor = "Up",
                      .lights = { "light.a" },
                      .climate = "",
                      .temperature = "",
                      .humidity = "" } };
    setup.blinds = { { "Left", "cover.left" } };
    setup.scenes = { { .name = "Night", .entity = "script.night" },
                     { .name = "Mine",
                       .entity = "",
                       .kept = { { .entity = "light.a", .on = true, .percent = 40, .kelvin = 2700 },
                                 { .entity = "climate.k", .on = true, .mode = "heat", .target = 21.5f },
                                 { .entity = "cover.left", .on = true, .position = 35 },
                                 { .entity = "switch.tv" } } } };
    setup.media = "media_player.tv";
    setup.grid = "sensor.grid";
    setup.solar = "sensor.solar";
    return setup;
}

void TestSetup()
{
    const HomeSetup setup = Sample();
    CHECK(FromJson(JsonView::Parse(ToJson(setup))) == setup);
    CHECK(setup.Entities() == std::vector<std::string>({ "climate.k", "climate.old", "cover.left", "light.a", "light.b",
                                                         "media_player.tv", "sensor.t", "switch.tv" }));
    const HomeSetup odd = FromJson(JsonView::Parse(
        R"({"rooms":[{"name":"","lights":["light.x"]},{"name":"R","lights":["light.x","x","light.y z",5],"climate":"a.b.c"}],
            "media":"\"}","scenes":"no"})"));
    CHECK(odd.rooms.size() == 1 && odd.rooms[0].lights == std::vector<std::string>{ "light.x" });
    CHECK(odd.rooms[0].climate.empty() && odd.media.empty() && odd.scenes.empty());
    CHECK(FromJson(JsonView::Parse("not json")) == HomeSetup{});
    // A scene sets no lock, and nothing out of its range
    const HomeSetup bad = FromJson(JsonView::Parse(
        R"({"scenes":[{"name":"A","kept":[{"id":"lock.front","on":false},{"id":"light.a","on":true,"percent":900}]},{"name":"B","kept":[]}]})"));
    CHECK(bad.scenes.size() == 1 && bad.scenes[0].kept.size() == 1 && bad.scenes[0].kept[0].percent == 100);
}

void TestKept()
{
    Entities home;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "light.a":{"s":"on","a":{"brightness":102,"color_temp_kelvin":2700}},
        "light.b":{"s":"off","a":{}},
        "climate.k":{"s":"heat","a":{"temperature":21.5,"hvac_modes":["off","heat"]}},
        "climate.old":{"s":"off","a":{"temperature":18,"hvac_modes":["off","heat"]}},
        "cover.left":{"s":"open","a":{"current_position":35}},
        "switch.tv":{"s":"unavailable","a":{}}}})"),
               home);
    const HomeSetup setup = Sample();
    const std::vector<KeptState> lights = KeepNow(setup, home, Part::Lights);
    // light.a is in two rooms, and kept once
    CHECK(lights.size() == 2 && lights[0].percent == 40 && lights[0].kelvin == 2700 && !lights[1].on);
    const std::vector<KeptState> heating = KeepNow(setup, home, Part::Heating);
    CHECK(heating.size() == 2 && heating[0].mode == "heat" && Near(heating[0].target, 21.5f) && !heating[1].on);
    const std::vector<KeptState> blinds = KeepNow(setup, home, Part::Blinds);
    CHECK(blinds.size() == 1 && blinds[0].position == 35 && PartOf(blinds[0]) == Part::Blinds);
    // One that does not answer is left out: nobody knows how it is
    CHECK(KeepNow(setup, home, Part::Others).empty());

    std::vector<KeptState> all = lights;
    all.insert(all.end(), heating.begin(), heating.end());
    all.insert(all.end(), blinds.begin(), blinds.end());
    all.push_back({ .entity = "light.c" });
    all.push_back({ .entity = "cover.right", .position = 0 });
    all.push_back({ .entity = "fan.f", .on = true });
    const std::vector<ServiceCall> calls = CallsFor(all, home);
    const auto has = [&calls](const ServiceCall& call) { return std::ranges::contains(calls, call); };
    CHECK(calls.size() == 8);
    CHECK(has(LightsOn({ "light.a" }, 40, 2700)) && has(LightsOff({ "light.b", "light.c" })));
    CHECK(has(SetMode("climate.k", "heat")) && has(SetTemperature("climate.k", 21.5f)) &&
          has(SetMode("climate.old", "off")));
    CHECK(has({ .domain = "cover",
                .service = "set_cover_position",
                .entities = { "cover.left" },
                .data = "\"position\":35" }));
    CHECK(has(Plain("cover.right", "close_cover")) && has(Plain("fan.f", "turn_on")));
}

void TestCan()
{
    Entities home;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "cover.roof":{"s":"open","a":{"current_tilt_position":60,"supported_features":240}},
        "cover.blind":{"s":"open","a":{"current_position":30,"current_tilt_position":80,"supported_features":255}},
        "cover.simple":{"s":"open","a":{"supported_features":3}},
        "cover.fixed":{"s":"open","a":{"supported_features":0}},
        "media_player.radio":{"s":"playing","a":{"supported_features":20480}},
        "media_player.tv":{"s":"playing","a":{"supported_features":16433}},
        "vacuum.plain":{"s":"cleaning","a":{"supported_features":8200}},
        "vacuum.full":{"s":"cleaning","a":{"supported_features":8220}}}})"),
               home);
    const auto moves = [&home](const std::string& id, Move move)
    {
        const std::optional<ServiceCall> call = MoveCover(id, home[id], move);
        return call ? call->service : std::string();
    };
    const auto sets = [&home](const std::string& id, int percent)
    {
        const std::optional<ServiceCall> call = SetCover(id, home[id], percent);
        return call ? call->service + " " + call->data : std::string();
    };
    // One that only tilts is as open as its slats
    CHECK(Near(OpenOf(home["cover.roof"]), 60.0f) && Near(OpenOf(home["cover.blind"]), 30.0f));
    CHECK(!OpenOf(home["cover.simple"]));
    CHECK(moves("cover.roof", Move::Open) == "open_cover_tilt" && moves("cover.roof", Move::Stop) == "stop_cover_tilt");
    CHECK(moves("cover.blind", Move::Close) == "close_cover" && moves("cover.simple", Move::Stop).empty());
    CHECK(moves("cover.fixed", Move::Open).empty());
    CHECK(sets("cover.roof", 40) == "set_cover_tilt_position \"tilt_position\":40");
    CHECK(sets("cover.blind", 40) == "set_cover_position \"position\":40");
    CHECK(sets("cover.simple", 40) == "open_cover " && sets("cover.simple", 0) == "close_cover ");
    const std::optional<ServiceCall> tap = TapOn("cover.roof", home);
    CHECK(tap && tap->service == "close_cover_tilt");

    CHECK(PlayerCall("media_player.radio", home["media_player.radio"], "media_pause").service == "media_stop");
    CHECK(PlayerCall("media_player.tv", home["media_player.tv"], "media_pause").service == "media_pause");
    CHECK(!Can(home["media_player.radio"], kCanSkip) && Can(home["media_player.tv"], kCanSkip));
    CHECK(Can(home["media_player.tv"], kCanGoBack) && Can(Entity{}, kCanGoBack));
    CHECK(Can(home["media_player.radio"], kCanPlayMusic) && Can(home["media_player.tv"], kCanPlayMusic));
    Entity browser;
    browser.features = 131072;
    CHECK(!Can(browser, kCanPlayMusic));

    CHECK(TapVacuum("vacuum.plain", home["vacuum.plain"]).service == "stop");
    CHECK(TapVacuum("vacuum.full", home["vacuum.full"]).service == "return_to_base");
}

void TestStates()
{
    Entities home;
    const auto touched = ApplyEvent(JsonView::Parse(R"({"a":{
        "light.a":{"s":"on","a":{"brightness":51,"color_temp_kelvin":2700,"supported_color_modes":["color_temp","hs"],"friendly_name":"A"},"c":"x","lc":1.5},
        "light.b":{"s":"on","a":{"brightness":153,"supported_color_modes":["brightness"]},"c":"x","lc":1},
        "climate.k":{"s":"heat","a":{"temperature":21.5,"current_temperature":19.8,"min_temp":5,"max_temp":30,"target_temp_step":0.5,"hvac_action":"heating","current_humidity":44}},
        "sensor.t":{"s":"20.4","a":{"unit_of_measurement":"\u00b0C"}}}})"),
                                    home);
    CHECK(touched.size() == 4);
    const HomeSetup setup = Sample();
    RoomState room = StateOf(setup.rooms[0], home);
    CHECK(room.hasLight && room.lightKnown && room.on && room.dims && room.colours && room.tone == 0);
    CHECK(Near(room.brightness, 40.0f));
    CHECK(room.hasClimate && room.climateKnown && Near(room.target, 21.5f) && room.air == Air::Heating);
    CHECK(Near(room.now, 20.4f) && Near(room.humidity, 44.0f) && room.minTarget == 5.0f && room.maxTarget == 30.0f);
    RoomState other = StateOf(setup.rooms[1], home);
    CHECK(!other.hasClimate && other.hasLight && Near(other.brightness, 20.0f) && !other.now);

    // Only what changed comes, and what is gone is named under "-"
    ApplyEvent(JsonView::Parse(
                   R"({"c":{"light.a":{"+":{"s":"off","lc":2,"a":{"brightness":null}},"-":{"a":["color_temp_kelvin"]}},
        "climate.k":{"+":{"s":"off","a":{"temperature":null,"hvac_action":"off"}}},"light.unknown":{"+":{"s":"on"}}}})"),
               home);
    room = StateOf(setup.rooms[0], home);
    CHECK(room.on && Near(room.brightness, 60.0f) && room.tone == 1 && room.colours);
    CHECK(room.air == Air::Off && !room.target && home["light.a"].name == "A");
    CHECK(!StateOf(setup.rooms[1], home).on && !home.contains("light.unknown"));

    ApplyEvent(
        JsonView::Parse(
            R"({"c":{"light.b":{"+":{"s":"unavailable"}},"sensor.t":{"+":{"s":"unknown"}}},"r":["climate.k","light.a"]})"),
        home);
    room = StateOf(setup.rooms[0], home);
    CHECK(room.hasLight && !room.lightKnown && !room.on);
    CHECK(room.hasClimate && !room.climateKnown && !room.now);

    // What else is on in a room: what is switched, and no heater
    Entities more;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "light.a":{"s":"on","a":{"brightness":51}},
        "switch.tv":{"s":"on","a":{"friendly_name":"TV"}},
        "climate.old":{"s":"heat","a":{"temperature":20,"hvac_modes":["off","heat"]}},
        "climate.k":{"s":"off","a":{"hvac_modes":["off","cool","heat"]}}}})"),
               more);
    room = StateOf(setup.rooms[0], more);
    CHECK(room.others == 1 && room.running == 1 && room.climateSwitches && room.air == Air::Off);
    CHECK(StateOf(setup.rooms[1], more).others == 0);
    CHECK(ShortName("Kitchen table lamp", "kitchen") == "Table lamp" && ShortName("Kitchen", "Kitchen") == "Kitchen");
    CHECK(ShortName("Kitchenette lamp", "Kitchen") == "Kitchenette lamp");
    CHECK(Mentions("Lamp of the kitchen", "Kitchen") && !Mentions("Aquarium", "Kitchen") && Mentions("Aquarium", ""));
    CHECK(ModeToStart(more["climate.k"], "cool") == "cool" && ModeToStart(more["climate.k"], "") == "heat");
    CHECK(ModeToStart(more["climate.k"], "dry") == "heat" && ModeToStart(more["light.a"], "heat").empty());
    CHECK(SetMode("climate.k", "off").data == R"("hvac_mode":"off")" &&
          SetMode("climate.k", "off").domain == "climate");

    CHECK(ToneOf(2200) == 0 && ToneOf(4000) == 1 && ToneOf(6500) == 2);
    for (int i = 0; i < 3; ++i)
    {
        CHECK(ToneOf(static_cast<float>(kToneKelvin[i])) == i);
    }
    CHECK(ReadTime("1970-01-02T00:00:00+00:00") == 86400.0);
    CHECK(ReadTime("2026-12-15T10:20:30.123456+01:00") == ReadTime("2026-12-15T09:20:30+00:00"));
    CHECK(!ReadTime("soon") && !ReadTime("2026-13-40T00:00:00"));
}

void TestColours()
{
    // In colour: a lamp that shows red now, one in white, one with no colours
    Entities e;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "light.red":{"s":"on","a":{"brightness":255,"color_mode":"hs","hs_color":[358.5,92.0],"color_temp_kelvin":null,"supported_color_modes":["color_temp","hs"]}},
        "light.white":{"s":"on","a":{"brightness":255,"color_mode":"color_temp","hs_color":[27.0,57.0],"color_temp_kelvin":2700,"supported_color_modes":["color_temp","xy"]}},
        "light.plain":{"s":"on","a":{"brightness":255,"color_mode":"color_temp","color_temp_kelvin":4000,"supported_color_modes":["color_temp"]}}
    }})"),
               e);
    CHECK(e["light.red"].tints && Near(e["light.red"].hue, 358.5f) && Near(e["light.red"].saturation, 92.0f));
    CHECK(e["light.white"].tints && !e["light.plain"].tints && e["light.plain"].colours);
    const auto of = [&](std::vector<std::string> ids) { return DetailsOf({ .ids = std::move(ids) }, e); };
    // The red one: its colour, and no white picked
    CHECK(of({ "light.red" }).tint == Swatch{ .hue = 359, .saturation = 92 } && of({ "light.red" }).tone == -1);
    // A white shows the white, though Home Assistant gives its hue too
    CHECK(of({ "light.white" }).tints && !of({ "light.white" }).tint && of({ "light.white" }).tone == 0);
    CHECK(!of({ "light.plain" }).tints && of({ "light.plain" }).tone == 1);

    CHECK(SwatchOf({ 5, 100 }) == 0 && SwatchOf({ 355, 100 }) == 0 && SwatchOf({ 360, 92 }) == 0);
    CHECK(SwatchOf({ 120, 100 }) == 3 && !SwatchOf({ 30, 10 }) && !SwatchOf({ 80, 100 }));
    for (int i = 0; i < kSwatchCount; ++i)
    {
        CHECK(SwatchOf(kSwatches[i]) == i);
    }
    // All colours to pick one from: the place under a finger and back
    CHECK(ColourAt(0.5f, 0.0f) == Swatch{ .hue = 180, .saturation = 100 });
    CHECK(ColourAt(-1.0f, 2.0f) == Swatch{ .hue = 0, .saturation = 0 });
    for (const Swatch& colour : { Swatch{ 0, 100 }, Swatch{ 217, 40 }, Swatch{ 360, 0 } })
    {
        const ColourPlace place = PlaceOf(colour);
        CHECK(ColourAt(place.across, place.down) == colour);
    }
    std::vector<uint8_t> field(324 * 158 * 3);
    PaintColours(field.data(), 324, 158, 18.0f, 0.0f);
    const auto pixel = [&field](int x, int y)
    {
        const uint8_t* at = field.data() + (y * 324 + x) * 3;
        return std::pair{ at[0] | at[1] << 8, static_cast<int>(at[2]) };
    };
    // Green a third of the way, white at the bottom, nothing in the corner
    CHECK((pixel(108, 0).first >> 5 & 63) == 63 && pixel(108, 0).first >> 11 <= 1 && pixel(108, 0).second == 255);
    CHECK(pixel(108, 157).first == 0xFFFF && pixel(0, 0).second == 0);
    CHECK(IsTintMode("rgbww") && !IsTintMode("color_temp") && !IsTintMode(""));

    // Asked for: hs_color and not a white
    const std::string green =
        CallMessage(3, LightsOn({ "light.red" }, {}, 2700, Swatch{ .hue = 120, .saturation = 100 }));
    const JsonView v = JsonView::Parse(green);
    CHECK(v["service_data"]["hs_color"].Raw() == "[120,100]");
    CHECK(!v["service_data"]["color_temp_kelvin"].Valid());

    // The attribute gone: no colour
    ApplyEvent(JsonView::Parse(R"({"c":{"light.red":{"-":{"a":["hs_color"]}}}})"), e);
    CHECK(!e["light.red"].hue && !e["light.red"].saturation);

    // A scene made on the panel keeps a colour, and asks for it again
    Entities home;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "light.a":{"s":"on","a":{"brightness":255,"color_mode":"hs","hs_color":[230,100],"supported_color_modes":["hs"]}}}})"),
               home);
    const std::vector<KeptState> kept = KeepNow(Sample(), home, Part::Lights);
    CHECK(!kept.empty() && kept[0].hue == 230 && kept[0].saturation == 100 && !kept[0].kelvin);
    const std::vector<ServiceCall> calls = CallsFor(kept, home);
    CHECK(!calls.empty() && calls[0].data.find("\"hs_color\":[230,100]") != std::string::npos);
}

void TestMoreDevices()
{
    // As the test Home Assistant's own pretend devices give them
    Entities e;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "alarm_control_panel.security":{"s":"disarmed","a":{"code_format":"number","changed_by":null,"code_arm_required":true,"supported_features":63,"friendly_name":"Security"}},
        "alarm_control_panel.small":{"s":"armed_away","a":{"code_format":null,"supported_features":3}},
        "number.volume":{"s":"42.0","a":{"min":0.0,"max":100.0,"step":1.0,"mode":"slider"}},
        "number.pwm":{"s":"0.42","a":{"min":0.0,"max":1.0,"step":0.01,"mode":"box"}},
        "select.speed":{"s":"ridiculous_speed","a":{"options":["light_speed","ridiculous_speed","ludicrous_speed"]}},
        "water_heater.demo":{"s":"eco","a":{"min_temp":43.3,"max_temp":60.0,"operation_list":["eco","electric","performance","high_demand","heat_pump","gas","off"],"current_temperature":null,"temperature":45,"operation_mode":"eco","away_mode":"on","supported_features":15}},
        "humidifier.hygrostat":{"s":"on","a":{"min_humidity":0,"max_humidity":100,"available_modes":["home","eco"],"humidity":50,"mode":"home","supported_features":1}},
        "humidifier.humidifier":{"s":"on","a":{"min_humidity":0,"max_humidity":100,"target_humidity_step":5,"current_humidity":45,"humidity":65,"action":"humidifying","device_class":"humidifier"}},
        "update.core":{"s":"on","a":{"auto_update":false,"installed_version":"1.0.0","in_progress":false,"latest_version":"1.0.1","skipped_version":null,"update_percentage":null,"supported_features":23}},
        "update.busy":{"s":"on","a":{"installed_version":"1.0.0","in_progress":true,"latest_version":"1.0.1","update_percentage":40,"supported_features":5}},
        "automation.lights":{"s":"on","a":{"id":"1","last_triggered":"2026-12-18T09:00:00+00:00","mode":"single","current":0}},
        "calendar.one":{"s":"off","a":{"message":"Future Event","all_day":false,"start_time":"2026-12-19 10:00:00","end_time":"2026-12-19 11:00:00"}},
        "calendar.day":{"s":"on","a":{"message":"Holiday","all_day":true,"start_time":"2026-12-18 00:00:00","end_time":"2026-12-19 00:00:00"}},
        "todo.shopping":{"s":"2","a":{"supported_features":15}},
        "todo.done":{"s":"0","a":{}},
        "todo.fixed":{"s":"1","a":{"supported_features":4}},
        "siren.a":{"s":"on","a":{}},
        "media_player.picks":{"s":"playing","a":{"supported_features":131584}},
        "media_player.shows":{"s":"playing","a":{"supported_features":131072}}
    }})"),
               e);
    const auto of = [&](const std::string& id) { return DetailsOf({ .ids = { id } }, e); };
    const auto says = [&](const std::string& id) { return ThingOf(id, e, ReadTime("2026-12-18T12:00:00+00:00")).says; };

    const Details alarm = of("alarm_control_panel.security");
    CHECK(alarm.choice && alarm.choice->options.size() == 6 && alarm.choice->names[0] == "Off" &&
          alarm.choice->picked == 0 && alarm.value == "Disarmed");
    CHECK(e["alarm_control_panel.security"].codeToArm && e["alarm_control_panel.security"].codeFormat == "number");
    // Only what it can: off, home and away
    const Details small = of("alarm_control_panel.small");
    CHECK(small.choice->options == std::vector<std::string>({ "disarm", "arm_home", "arm_away" }) &&
          small.choice->picked == 2 && small.on);
    CHECK(ChooseCall("alarm_control_panel.security", "arm_away")->service == "alarm_arm_away");
    CHECK(says("alarm_control_panel.security") == "Off" && says("alarm_control_panel.small") == "Armed away");

    const Details volume = of("number.volume");
    CHECK(volume.bars.size() == 1 && volume.bars[0].level == Level::Number && Near(volume.bars[0].value, 42.0f) &&
          volume.bars[0].says == "42");
    CHECK(of("number.pwm").bars[0].says == "0.42" && Near(of("number.pwm").bars[0].value, 42.0f));
    CHECK(NumberAt(e["number.pwm"], 50.0f) == 0.5f && NumberAt(e["number.volume"], 42.4f) == 42.0f);
    CHECK(NumberAt(e["number.pwm"], 33.333f) == 0.33f && NumberAt(e["number.pwm"], 140.0f) == 1.0f);

    const Details speed = of("select.speed");
    CHECK(speed.choice && speed.choice->options.size() == 3 && speed.choice->picked == 1 &&
          speed.choice->names[1] == "Ridiculous speed" && speed.value.empty());
    const std::optional<ServiceCall> pick = ChooseCall("select.speed", "ludicrous_speed");
    CHECK(pick && pick->service == "select_option" && pick->data == R"("option":"ludicrous_speed")");

    const Details heater = of("water_heater.demo");
    CHECK(heater.heat && Near(heater.heat->target, 45.0f) && heater.heat->least == 43.3f && heater.switches);
    CHECK(heater.choice && heater.choice->options.size() == 6 && heater.choice->picked == 0 &&
          heater.choice->names[3] == "High demand");
    CHECK(ChooseCall("water_heater.demo", "gas")->data == R"("operation_mode":"gas")");
    CHECK(SetTemperature("water_heater.demo", 50.0f).domain == "water_heater");

    const Details hygrostat = of("humidifier.hygrostat");
    CHECK(hygrostat.switches && hygrostat.bars.size() == 1 && hygrostat.bars[0].level == Level::Humidity &&
          Near(hygrostat.bars[0].value, 50.0f));
    CHECK(hygrostat.choice && hygrostat.choice->names == std::vector<std::string>({ "Home", "Eco" }) &&
          hygrostat.choice->picked == 0);
    CHECK(ChooseCall("humidifier.hygrostat", "eco")->data == R"("mode":"eco")");
    CHECK(HumidityAt(e["humidifier.humidifier"], 63.0f) == 65 && HumidityAt(e["humidifier.hygrostat"], 63.4f) == 63);
    CHECK(of("humidifier.humidifier").value == "45%" && !of("humidifier.humidifier").choice);
    CHECK(says("humidifier.hygrostat") == "On · 50%");

    const Details update = of("update.core");
    CHECK(update.on && update.value == "1.0.1" && update.under == "Now on 1.0.0" &&
          update.acts == std::vector<Act>({ Act::Install, Act::Skip }));
    CHECK(of("update.busy").value == "Installing · 40%" && of("update.busy").acts.empty());
    CHECK(says("update.core") == "New: 1.0.1" && says("update.busy") == "Installing");

    CHECK(of("automation.lights").switches && of("automation.lights").acts == std::vector<Act>({ Act::Run }));
    CHECK(says("automation.lights") == "On · ran 3 h ago");

    CHECK(of("calendar.one").list == ListKind::Events && says("calendar.one") == "Future Event · 19 Dec 10:00");
    CHECK(says("calendar.day") == "Now: Holiday" && ShortWhen("2026-12-18", false) == "18 Dec");
    CHECK(ShortWhen("2026-01-02T07:05:00+01:00", false) == "2 Jan 07:05" && ShortWhen("soon", false) == "soon");
    CHECK(of("todo.shopping").list == ListKind::Items && says("todo.shopping") == "2 to do" &&
          says("todo.done") == "All done");
    // Not every list takes new items
    CHECK(of("todo.shopping").adds && !of("todo.fixed").adds);
    CHECK(of("todo.shopping").removes && !of("todo.fixed").removes);
    CHECK(of("siren.a").acts == std::vector<Act>({ Act::Silence }));
    // Only a player that can be told what to play gets the list
    CHECK(of("media_player.picks").list == ListKind::Music && of("media_player.shows").list == ListKind::None);

    // What is gone is gone
    ApplyEvent(JsonView::Parse(R"({"c":{"select.speed":{"-":{"a":["options"]}}}})"), e);
    CHECK(e["select.speed"].options.empty() && !of("select.speed").choice &&
          of("select.speed").value == "Ridiculous speed");
}

void TestLists()
{
    const std::string todo = ListMessage(9, { .kind = ListKind::Items, .entity = "todo.shopping" });
    CHECK(JsonView::Parse(todo)["type"].Text() == "todo/item/subscribe" && JsonView::Parse(todo)["id"].Number() == 9.0);
    const std::string cal = ListMessage(
        3, { .kind = ListKind::Events, .entity = "calendar.one", .from = IsoTime(86400), .to = IsoTime(90000) });
    const JsonView calendar = JsonView::Parse(cal);
    CHECK(calendar["type"].Text() == "calendar/event/subscribe" &&
          calendar["start"].Text() == "1970-01-02T00:00:00+00:00");
    CHECK(calendar["end"].Text() == "1970-01-02T01:00:00+00:00" && calendar["entity_id"].Text() == "calendar.one");
    const std::string top = ListMessage(4, { .kind = ListKind::Music, .entity = "media_player.browse" });
    CHECK(JsonView::Parse(top)["type"].Text() == "media_player/browse_media" &&
          !JsonView::Parse(top)["media_content_id"].Valid());
    const std::string deeper = ListMessage(5, { .kind = ListKind::Music,
                                                .entity = "media_player.browse",
                                                .contentId = "media-source://radio",
                                                .contentType = "app" });
    CHECK(JsonView::Parse(deeper)["media_content_id"].Text() == "media-source://radio" &&
          JsonView::Parse(deeper)["media_content_type"].Text() == "app");
    CHECK(Subscribes(ListKind::Items) && Subscribes(ListKind::Events) && !Subscribes(ListKind::Music));

    // As Home Assistant sends them
    const std::vector<ListItem> items = ReadItems(JsonView::Parse(R"({"items":[
        {"uid":"a","summary":"Milk","status":"completed","due":null,"description":null,"completed":"2026-12-18T09:00:00+00:00"},
        {"uid":"b","summary":"Bread","status":"needs_action","due":"2026-12-19"},
        {"uid":"c","summary":"Eggs","status":"needs_action","due":"2026-12-19T18:30:00+01:00"}]})"));
    CHECK(items.size() == 3 && items[0].text == "Bread" && items[0].allDay && !items[0].done);
    CHECK(items[1].text == "Eggs" && !items[1].allDay && items[2].text == "Milk" && items[2].done &&
          items[2].when.empty());
    const ServiceCall more = AddItem("todo.shopping", "Tea \"Earl Grey\"");
    CHECK(more.domain == "todo" && more.service == "add_item" &&
          more.entities == std::vector<std::string>({ "todo.shopping" }) &&
          more.data == R"("item":"Tea \"Earl Grey\"")");
    const ServiceCall less = RemoveItem("todo.shopping", items[1]);
    CHECK(less.domain == "todo" && less.service == "remove_item" && less.data == R"("item":"c")");
    const ServiceCall tick = TickItem("todo.shopping", items[0], true);
    CHECK(tick.domain == "todo" && tick.service == "update_item" && tick.data == R"("item":"b","status":"completed")");

    const std::vector<ListItem> events = ReadEvents(JsonView::Parse(R"({"events":[
        {"start":"2026-12-19T10:00:00+01:00","end":"2026-12-19T11:00:00+01:00","summary":"Future Event","description":"x","location":"","uid":null,"recurrence_id":null,"rrule":null,"all_day":false},
        {"start":"2026-12-20","end":"2026-12-21","summary":"Holiday","all_day":true}]})"));
    CHECK(events.size() == 2 && events[0].text == "Future Event" && !events[0].allDay &&
          ShortWhen(events[0].when, events[0].allDay) == "19 Dec 10:00");
    CHECK(events[1].allDay && ShortWhen(events[1].when, events[1].allDay) == "20 Dec");
    CHECK(ReadEvents(JsonView::Parse(R"({"events":null})")).empty());

    std::string title;
    const std::vector<ListItem> music =
        ReadMusic(JsonView::Parse(R"({"title":"Media sources","media_class":"directory",
        "media_content_type":"","media_content_id":"media-source://","can_play":false,"can_expand":true,"children":[
        {"title":"Radio Browser","media_class":"directory","media_content_type":"app","media_content_id":"media-source://radio_browser","can_play":false,"can_expand":true,"thumbnail":null},
        {"title":"Song","media_class":"music","media_content_type":"audio/mpeg","media_content_id":"media-source://media_source/local/song.mp3","can_play":true,"can_expand":false}]})"),
                  title);
    CHECK(title == "Media sources" && music.size() == 2 && music[0].opens && !music[0].plays && music[1].plays);
    const ServiceCall play = PlayMusic("media_player.browse", music[1]);
    CHECK(play.service == "play_media" &&
          play.data ==
              R"("media_content_id":"media-source://media_source/local/song.mp3","media_content_type":"audio/mpeg")");
}

// Seconds of `now`, a tenth at a time; how often it said `step`
int Watched(LinkWatch& watch, float seconds, const LinkWatch::Now& now, LinkWatch::Step step)
{
    int times = 0;
    for (int i = 0; i < std::lround(seconds * 10.0f); ++i)
    {
        times += watch.Update(0.1f, now) == step ? 1 : 0;
    }
    return times;
}

void TestLinkWatch()
{
    using enum LinkWatch::Step;
    constexpr LinkWatch::Now kHome{ .joined = true, .home = true };
    constexpr LinkWatch::Now kRouter{ .joined = true, .router = true };
    constexpr LinkWatch::Now kSilent{ .joined = true };
    {
        // The home answers: the router is left alone
        LinkWatch watch;
        CHECK(Watched(watch, 600.0f, kHome, None) == 6000 && !watch.Dead());
        // The home is off, the router is there: still a network that works
        CHECK(Watched(watch, 600.0f, kRouter, Rejoin) == 0 && !watch.Dead());
        CHECK(Watched(watch, 30.0f, kRouter, Ask) >= 9);
        // Nothing gets through any more. One lost answer is not that.
        CHECK(Watched(watch, 9.0f, kSilent, Rejoin) == 0 && !watch.Dead());
        CHECK(Watched(watch, 1.5f, kSilent, Rejoin) == 1 && watch.Dead());
        // Joining, and in it again: not said to work before something answers
        CHECK(Watched(watch, 3.0f, {}, None) == 30 && watch.Dead());
        CHECK(Watched(watch, 1.0f, kSilent, Rejoin) == 0 && watch.Dead());
        watch.Update(0.1f, kRouter);
        CHECK(!watch.Dead());
    }
    {
        // It does not help: tried again, each time later, and never given up
        LinkWatch watch;
        watch.Update(0.1f, kRouter);
        CHECK(Watched(watch, 75.0f, kSilent, Rejoin) == 3);
        CHECK(Watched(watch, 1200.0f, kSilent, Rejoin) >= 9);
        // The home is back by itself
        watch.Update(0.1f, kHome);
        CHECK(!watch.Dead());
        CHECK(Watched(watch, 10.5f, kSilent, Rejoin) == 1);
    }
    {
        // Not while somebody picks a network; right after
        LinkWatch watch;
        watch.Update(0.1f, kRouter);
        CHECK(Watched(watch, 60.0f, { .joined = true, .busy = true }, Rejoin) == 0 && watch.Dead());
        CHECK(watch.Update(0.1f, kSilent) == Rejoin);
    }
    {
        // A router that never answers says nothing about the network
        LinkWatch watch;
        CHECK(Watched(watch, 119.0f, kSilent, Rejoin) == 0);
        CHECK(Watched(watch, 2.0f, kSilent, Rejoin) == 1 && !watch.Dead());
        CHECK(Watched(watch, 230.0f, kSilent, Rejoin) == 0 && !watch.Dead());
    }
}

void TestReach()
{
    Reach reach;
    // Starting: there is nothing to keep showing
    reach.Update(0.1f, LinkState::Connecting, false, "");
    CHECK(reach.Rests() && !reach.Here() && reach.Says() == "Looking for your Wi-Fi");
    reach.Update(0.1f, LinkState::Connecting, true, "");
    CHECK(reach.Says() == "Connecting to your home");
    reach.Update(0.1f, LinkState::Online, true, "18:42");
    CHECK(reach.Here() && !reach.Rests() && reach.Says().empty());
    // A short gap shows nothing, but a touch is answered
    reach.Update(Reach::kGapSeconds - 1.0f, LinkState::Unreachable, true, "18:42");
    CHECK(!reach.Here() && !reach.Rests() && reach.Says().empty());
    reach.Tell();
    CHECK(reach.Says() == "Can't reach your home right now");
    reach.Update(2.0f, LinkState::Unreachable, true, "18:43");
    CHECK(reach.Rests() && reach.Telling());
    reach.Update(Reach::kToldSeconds, LinkState::Unreachable, true, "18:43");
    CHECK(!reach.Telling() && reach.Says() == "Reconnecting");
    reach.Update(0.1f, LinkState::Unreachable, false, "18:43");
    CHECK(reach.Says() == "Looking for your Wi-Fi");
    reach.Update(Reach::kAgeSeconds, LinkState::Unreachable, true, "19:00");
    CHECK(reach.Says() == "As it was at 18:42");
    reach.Update(0.1f, LinkState::Online, true, "19:01");
    CHECK(reach.Here() && !reach.Rests() && reach.Says().empty());
    // The next gap counts from nought
    reach.Update(1.0f, LinkState::Unreachable, true, "19:01");
    CHECK(!reach.Rests());
    // The clock was never set
    Reach dark;
    dark.Update(0.1f, LinkState::Online, true, "");
    dark.Update(Reach::kAgeSeconds, LinkState::Unreachable, true, "");
    CHECK(dark.Says() == "Reconnecting");
}

void TestForecast()
{
    const std::string asked = ForecastMessage(9, "weather.home", true);
    const JsonView ask = JsonView::Parse(asked);
    CHECK(ask["id"].Number() == 9.0 && ask["type"].Text() == "weather/subscribe_forecast");
    CHECK(ask["entity_id"].Text() == "weather.home" && ask["forecast_type"].Text() == "daily");
    const std::string days = R"({"type":"daily","forecast":[
        {"datetime":"2026-12-24T11:00:00+00:00","condition":"rainy","temperature":7.4,"templow":2.1,"precipitation":3.2},
        {"datetime":"nonsense","condition":"sunny"},
        {"datetime":"2026-12-25T11:00:00+00:00","condition":"sunny","temperature":9,"templow":null,"precipitation_probability":42}]})";
    const ForecastNews news = ReadForecast(JsonView::Parse(days), true);
    CHECK(news.daily && !news.none && news.steps.size() == 2);
    CHECK(news.steps[0].at == 1798110000 && news.steps[0].condition == "rainy" && Near(*news.steps[0].low, 2.1f));
    CHECK(RainText(news.steps[0], "mm") == "3.2 mm" && RainText(news.steps[1], "mm") == "40%");
    CHECK(!news.steps[1].low && RainText({ .rain = 0.04f }, "mm").empty() && RainText({ .chance = 1.0f }, "").empty());
    CHECK(ReadForecast(JsonView::Parse(R"({"type":"daily","forecast":null})"), true).steps.empty());
    CHECK(SkyWords("partlycloudy") == "Partly cloudy" && SkyWords("new one").empty());
    CHECK(SkyIcon("sunny") == "sun" && SkyIcon("new one") == "cloud");
}

void TestCalls()
{
    const std::string on = CallMessage(7, LightsOn({ "light.a", "light.b" }, 40, 2700));
    const JsonView v = JsonView::Parse(on);
    CHECK(v["id"].Number() == 7.0 && v["type"].Text() == "call_service");
    CHECK(v["domain"].Text() == "light" && v["service"].Text() == "turn_on");
    CHECK(v["target"]["entity_id"].Raw() == R"(["light.a","light.b"])");
    CHECK(v["service_data"]["brightness_pct"].Number() == 40.0);
    CHECK(v["service_data"]["color_temp_kelvin"].Number() == 2700.0);
    CHECK(JsonView::Parse(CallMessage(1, LightsOn({ "light.a" }, {}, {})))["service_data"].Raw() == "{}");
    // Nought would turn it off
    CHECK(LightsOn({ "light.a" }, 0, {}).data == "\"brightness_pct\":1");
    CHECK(JsonView::Parse(CallMessage(1, LightsOff({ "light.a" })))["service"].Text() == "turn_off");
    const std::string warm = CallMessage(2, SetTemperature("climate.k", 21.5f));
    CHECK(JsonView::Parse(warm)["service_data"]["temperature"].Number() == 21.5);
    CHECK(RunScene("script.night").domain == "script" && RunScene("scene.x").service == "turn_on");
    CHECK(Plain("cover.left", "open_cover") == ServiceCall{ "cover", "open_cover", { "cover.left" }, "" });
    CHECK(JsonView::Parse(AuthMessage("a\"b"))["access_token"].Text() == "a\"b");
    for (const std::string& text : { SubscribeMessage(1, { "light.a" }), UnsubscribeMessage(2, 1),
                                     TemplateMessage(3, kListTemplate), TemplateMessage(3, kDayTemplate),
                                     StatisticsMessage(4, { "sensor.g" }, "2026-12-15T00:00:00+01:00", "hour") })
    {
        CHECK(JsonView::Parse(text).IsObject());
    }
}

void TestEnergy()
{
    constexpr double kHour = 3600000.0;
    const double day = 1000.0 * kHour;
    const auto row = [](double start, double length, double change)
    {
        return "{\"start\":" + std::to_string(start) + ",\"end\":" + std::to_string(start + length) +
               ",\"change\":" + std::to_string(change) + "}";
    };
    const std::string hours = "{\"sensor.grid\":[" + row(day, kHour, 0.5) + "," + row(day + kHour, kHour, 1.0) + "]}";
    // The small steps repeat the first two hours: those count once
    const std::string steps = "{\"sensor.grid\":[" + row(day, kHour / 12, 0.1) + "," +
                              row(day + 2 * kHour, kHour / 12, 0.2) + "," +
                              row(day + 2 * kHour + kHour / 12, kHour / 12, 0.3) + "],\"sensor.solar\":[" +
                              row(day + kHour, kHour / 12, -4.0) + "]}";
    const EnergyDay e = ReadEnergy(Sample(), JsonView::Parse(hours), JsonView::Parse(steps), day, 2);
    CHECK(Near(e.grid[0], 0.5f) && Near(e.grid[1], 1.0f) && Near(e.grid[2], 0.5f));
    CHECK(e.solar[1] == 0.0f && e.hour == 2);
}

void TestArt()
{
    ArtSettings set{ .on = true,
                     .afterMinutes = 10,
                     .everyMinutes = 1440,
                     .mat = ArtSettings::Mat::Dark,
                     .light = ArtSettings::Light::Full,
                     .clock = true,
                     .from = "media-source://media_source/local/Trips",
                     .fromName = "Trips" };
    set.Flip("dunes");
    set.Flip("own:My \"best\" day.png");
    CHECK(!set.Shows("dunes") && set.Shows("ridges"));
    const std::string text = ToJson(set);
    CHECK(ArtFromJson(JsonView::Parse(text), {}) == set);
    set.Flip("dunes");
    CHECK(set.Shows("dunes") && set.hidden.size() == 1);

    // Nothing kept yet, and nonsense
    const ArtSettings usual{ .on = true };
    CHECK(ArtFromJson(JsonView::Parse(""), usual) == usual);
    const std::string_view odd = R"({"on":"yes","after":3,"every":-5,"mat":7,"light":-1,"night":"x","hidden":[4,""]})";
    CHECK(ArtFromJson(JsonView::Parse(odd), usual) == usual);

    CHECK(InWords(1) == "1 minute" && InWords(30) == "30 minutes" && InWords(60) == "1 hour" &&
          InWords(1440) == "1 day");
}

void TestScreen()
{
    using Home::ScreenSettings;
    const ScreenSettings set{
        .light = ScreenSettings::Light::Room, .night = ScreenSettings::Night::Off, .from = 0, .until = 9
    };
    CHECK(Home::ScreenFromJson(JsonView::Parse(ToJson(set)), {}) == set);
    CHECK(Home::ScreenFromJson(JsonView::Parse(""), set) == set);
    CHECK(Home::ScreenFromJson(JsonView::Parse(R"({"light":4,"night":-1,"from":12,"until":"x"})"), set) == set);
    CHECK(set.IsNight(0) && set.IsNight(8) && !set.IsNight(9) && !set.IsNight(23));
    const ScreenSettings usual;
    CHECK(usual.IsNight(22) && usual.IsNight(23) && usual.IsNight(0) && usual.IsNight(5));
    CHECK(!usual.IsNight(6) && !usual.IsNight(21));
    CHECK(Home::HourInWords(7) == "7:00");

    // Twice the light is one stop more, however the sensor was set for it
    const float lamp = Home::RoomStops(0.4f, 900.0f, 4.0f);
    CHECK(std::fabs(Home::RoomStops(0.4f, 900.0f, 2.0f) - lamp - 1.0f) < 0.01f);
    CHECK(std::fabs(Home::RoomStops(0.2f, 900.0f, 2.0f) - lamp) < 0.01f);
    CHECK(Home::RoomStops(0.0f, 900.0f, 48.0f) == 0.0f);
    // Never off, brighter with the light, and no more than there is
    CHECK(Home::ScreenInRoom(0.0f) > 0.05f && Home::ScreenInRoom(0.0f) < 0.3f);
    CHECK(Home::ScreenInRoom(5.0f) < Home::ScreenInRoom(6.0f));
    CHECK(Home::ScreenInRoom(30.0f) == 1.0f);
}

void TestBlend()
{
    const auto reads = [](const Blend& blend, const Tint& on)
    {
        const float t = blend.hazeStrength;
        const Tint under{ on.r + (blend.haze.r - on.r) * t, on.g + (blend.haze.g - on.g) * t,
                          on.b + (blend.haze.b - on.b) * t };
        return Contrast(blend.ink, under) >= 4.4f;
    };
    CHECK(Near(Contrast({ 0, 0, 0 }, { 255, 255, 255 }), 21.0f));

    // A plain night sky, and a plain pale one: no haze, light and dark letters
    const Tint night{ 14, 22, 40 };
    const Tint pale{ 180, 215, 235 };
    const Blend onNight = BlendInto(std::vector<Tint>(100, night), night);
    const Blend onPale = BlendInto(std::vector<Tint>(100, pale), pale);
    CHECK(onNight.hazeStrength == 0.0f && onNight.ink.g > night.g && reads(onNight, night));
    CHECK(onPale.hazeStrength == 0.0f && onPale.ink.g < pale.g && reads(onPale, pale));
    // With something of the photo's own blue
    CHECK(onNight.ink.b > onNight.ink.r + 30.0f && onPale.ink.b > onPale.ink.r + 15.0f);

    // Half dark, half light: only the haze makes it readable on both
    std::vector<Tint> busy(50, night);
    busy.insert(busy.end(), 50, pale);
    const Blend onBusy = BlendInto(busy, night);
    CHECK(onBusy.hazeStrength > 0.0f && reads(onBusy, night) && reads(onBusy, pale));

    // The trees under a green sky: nearly black, whatever its colour
    const Blend onTrees = BlendInto(std::vector<Tint>(10, Tint{ 8, 3, 3 }), { 40, 90, 70 });
    CHECK(onTrees.ink.g > onTrees.ink.r && reads(onTrees, { 8, 3, 3 }));

    // Whatever grey it is
    for (int v = 0; v <= 255; v += 5)
    {
        const auto grey = static_cast<float>(v);
        const Tint tint{ grey, grey, grey };
        CHECK(reads(BlendInto(std::vector<Tint>(10, tint), tint), tint));
    }
}

void TestAnswers()
{
    const std::string whole = "HTTP/1.1 200 OK\r\nHost: x\r\nCONTENT-length:  5\r\n\r\nhello";
    for (size_t n = 0; n < whole.size(); ++n)
    {
        CHECK(!ReadAnswer(std::string_view(whole).substr(0, n), false));
    }
    const auto a = ReadAnswer(whole, false);
    CHECK(a && a->status == 200 && a->body == "hello");
    // No length: until the other end hangs up
    CHECK(!ReadAnswer("HTTP/1.0 403 No\r\n\r\nab", false));
    const auto b = ReadAnswer("HTTP/1.0 403 No\r\n\r\nab", true);
    CHECK(b && b->status == 403 && b->body == "ab");
    CHECK(!ReadAnswer("nonsense\r\n\r\n", true));
    CHECK(FormValue("a b&c=\xC3\xA9/9") == "a%20b%26c%3D%C3%A9%2F9");
}

void TestSteps()
{
    using Kind = SignInStep::Kind;
    const auto read = [](std::string_view text) { return ReadStep(JsonView::Parse(text)); };
    const SignInStep first =
        read(R"({"type":"form","flow_id":"f1","step_id":"init","errors":{},"data_schema":[{"name":"username"}]})");
    CHECK(first.flow == "f1");
    CHECK(read(R"({"type":"form","flow_id":"f","step_id":"init","errors":{"base":"invalid_auth"}})").kind ==
          Kind::Wrong);
    CHECK(read(R"({"type":"form","flow_id":"f","step_id":"mfa","errors":{}})").kind == Kind::Code);
    CHECK(read(R"({"type":"form","flow_id":"f","step_id":"mfa","errors":{"base":"invalid_code"}})").kind ==
          Kind::Wrong);
    const SignInStep in = read(R"({"type":"create_entry","flow_id":"f","result":"abc"})");
    CHECK(in.kind == Kind::In && in.value == "abc");
    const SignInStep choose = read(
        R"({"type":"form","step_id":"select_mfa_module","errors":{},"data_schema":[{"type":"select","options":[["notify","Message"],["totp","App"]]}]})");
    CHECK(choose.kind == Kind::Choose && choose.value == "totp");
    CHECK(read(R"({"type":"abort","reason":"login_expired"})").kind == Kind::Failed && read("no").kind == Kind::Failed);
}

// What python-zeroconf sends for a Home Assistant called "My home".
void TestFind()
{
    CHECK(FindQuestion().size() == 12 + 28 + 4);
    const std::string type("\x0F_home-assistant\x04_tcp\x05local\0", 28);
    const auto record = [](std::string name, int kind, const std::string& data)
    {
        return name + '\0' + static_cast<char>(kind) + std::string("\0\1\0\0\0\x78\0", 7) +
               static_cast<char>(data.size()) + data;
    };
    const std::string own = "\x04Home\xC0\x0C";
    const std::string text = "\x15location_name=My home\x0Eversion=2026.1";
    const std::string packet = std::string("\0\0\x84\0\0\0\0\1\0\0\0\2", 12) + record(type, 12, own) +
                               record(own, 33, std::string("\0\0\0\0\x1F\x90\x01h\0", 9)) + record(own, 16, text);
    FoundHome home;
    CHECK(ReadFound(packet, "192.168.1.9", home));
    CHECK(home == FoundHome{ "My home", "http://192.168.1.9:8080" });
    // Cut short or broken anywhere: no harm
    for (size_t n = 0; n < packet.size(); ++n)
    {
        ReadFound(std::string_view(packet).substr(0, n), "1.2.3.4", home);
        std::string odd = packet;
        odd[n] = static_cast<char>(0xC0);
        ReadFound(odd, "1.2.3.4", home);
    }
    CHECK(!ReadFound(FindQuestion(), "1.2.3.4", home));
    CHECK(!ReadFound("", "1.2.3.4", home));
}

void TestList()
{
    const HomeList list(
        "deki\nF\tg\tGround\nL\tk\tg\nF\tu\tUpstairs\nL\tb\tu\nL\te\tu\nA\tk\tKitchen\nA\tb\tBed\nA\te\tEmpty"
        "\nE\tlight.z\tZed lamp\tk\t\t\nE\tlight.a\tAble lamp\tk\t\t\nE\tclimate.k\tStat\tk\t\t"
        "\nE\tclimate.x\tHeater\tk\t\t\nE\tswitch.tv\tTV\tb\t\t\nE\tsensor.t\tWarm\tb\ttemperature\tC"
        "\nE\tcover.g\tGarage\t\tgarage\t\nE\tcover.b\tBlind\t\tblind\t\nE\tscript.s\tBye\t\t\t"
        "\nE\tscene.n\tNight\t\t\t\nE\tsensor.p\tHouse power\t\tpower\tW\nE\tevent.d\tDoorbell\t\tdoorbell\t"
        "\nE\tbad id\tBad\t\t\t");
    CHECK(list.Rooms().size() == 3 && list.Devices().size() == 12);
    CHECK(list.Find("light.a") && list.RoomOf(*list.Find("light.a")) == "Kitchen");
    CHECK(list.Pick(Use::Light, "").size() == 2 && list.Pick(Use::Any, "KITCHEN lamp able").size() == 1);
    CHECK(list.Pick(Use::Any, "nothing").empty());
    // The kind somebody looks for a device under
    const auto groupOf = [&list](std::string_view id) { return GroupOf(*list.Find(id)); };
    CHECK(groupOf("light.a") == Group::Lights && groupOf("cover.g") == Group::Blinds);
    CHECK(groupOf("switch.tv") == Group::Switches && groupOf("climate.k") == Group::Climate);
    CHECK(groupOf("script.s") == Group::Scenes && groupOf("scene.n") == Group::Scenes);
    CHECK(groupOf("sensor.t") == Group::Rooms && groupOf("sensor.p") == Group::Energy);
    CHECK(groupOf("event.d") == Group::Openings);
    CHECK(GroupOf({ .id = "sensor.x" }) == Group::Rest && GroupOf({ .id = "thing.new" }) == Group::Rest);
    CHECK(GroupName(Group::Lights) == "Lights" && GroupIcon(Group::Blinds) == "blinds");
    CHECK(GroupName(Group::Rest) == "Everything else" && GroupIcon(Group::Rest) == "dots");
    const HomeSetup setup = Suggest(list);
    CHECK(setup.rooms.size() == 2 && setup.rooms[0].floor == "Ground" && setup.rooms[1].name == "Bed");
    CHECK(setup.rooms[0].lights == std::vector<std::string>({ "light.a", "light.z" }));
    CHECK(setup.rooms[0].climate == "climate.x" && setup.rooms[0].devices == std::vector<std::string>{ "climate.k" });
    CHECK(setup.rooms[1].temperature == "sensor.t" &&
          setup.rooms[1].devices == std::vector<std::string>{ "switch.tv" });
    // Opening all the blinds must leave the garage shut
    CHECK(setup.blinds.size() == 1 && setup.blinds[0].entity == "cover.b");
    CHECK(setup.scenes.size() == 2 && setup.scenes[0].entity == "scene.n");
    CHECK(setup.power == "sensor.p" && setup.doorbell == "event.d" && setup.grid.empty());
    // The menu stays the panel's own: the rooms, and the pages people add
    CHECK(setup.menu.empty());
    const HomeSetup plain = Suggest(HomeList("deki\nE\tlight.a\tA\t\t\t"));
    CHECK(plain.rooms.size() == 1 && plain.rooms[0].name == "Home" && plain.rooms[0].floor.empty());
    CHECK(Suggest(HomeList("deki")).rooms.empty());
    CHECK(Suggest(HomeList("deki\nE\tlock.a\tBarn\t\t\t\nE\tlock.b\tFront door\t\t\t")).lock == "lock.b");
    CHECK(Suggest(HomeList("deki\nE\tlock.a\tBarn\t\t\t\nE\tlock.b\tCasa\t\t\t")).lock == "lock.a");
    // The music card gets a player that can be paused, if there is one
    const std::string browser = "deki\nE\tmedia_player.a\tBrowse\t\t\t";
    CHECK(Suggest(HomeList(browser)).media == "media_player.a");
    CHECK(Suggest(HomeList(browser + "\nE\tmedia_player.b\tKitchen\t\tspeaker\tpauses")).media == "media_player.b");
    // Their own weather, and a made-up one only when there is no other
    const std::string demo = "deki\nE\tweather.demo_weather_north\tDemo weather north\t\t\t";
    CHECK(Suggest(HomeList(demo)).weather == "weather.demo_weather_north");
    CHECK(Suggest(HomeList(demo + "\nE\tweather.oslo\tOslo\t\t\t")).weather == "weather.oslo");
    CHECK(Suggest(HomeList(demo + "\nE\tweather.casa\tEl tiempo\t\t\t\nE\tweather.a\tAlps\t\t\t")).weather ==
          "weather.casa");
}

// The meters somebody picked for Home Assistant's energy page.
void TestMeters()
{
    const auto suggest = [](const char* sources)
    {
        const std::string prefs = std::string("{\"energy_sources\":[") + sources + "],\"device_consumption\":[]}";
        return Suggest(HomeList("deki\nE\tsensor.x\tSolar total house\t\tenergy\tkWh\nE\tsensor.y\tHouse\t\tpower\tW" +
                                EnergyChoice(JsonView::Parse(prefs))));
    };
    // Nothing there: by the names
    const HomeSetup none = suggest("");
    CHECK(none.grid == "sensor.x" && none.solar == "sensor.x" && none.power == "sensor.y");
    const HomeSetup plain =
        suggest(R"({"type":"grid","stat_energy_from":"sensor.red","stat_energy_to":null,"stat_rate":"sensor.now"})");
    CHECK(plain.grid == "sensor.red" && plain.solar.empty() && plain.returned.empty() && plain.power == "sensor.now");
    // Two tariffs, as it was kept before, and panels: the grid is not the house then
    const HomeSetup two =
        suggest(R"({"type":"grid","flow_from":[{"stat_energy_from":"sensor.t1"},{"stat_energy_from":"power_co:t2"}],)"
                R"("flow_to":[{"stat_energy_to":"sensor.back"}],"stat_rate":"sensor.now"},)"
                R"({"type":"solar","stat_energy_from":"sensor.roof"},{"type":"gas","stat_energy_from":"sensor.gas"})");
    CHECK(two.grid == "sensor.t1 power_co:t2" && two.solar == "sensor.roof" && two.returned == "sensor.back");
    CHECK(two.power == "sensor.y");
    CHECK(suggest(R"({"type":"solar","stat_energy_from":"sensor.roof"},{"type":"home","stat_energy_to":"sensor.h",)"
                  R"("stat_rate":"sensor.casa"})")
              .power == "sensor.casa");
    CHECK(MetersOf("sensor.t1 power_co:t2") == std::vector<std::string>({ "sensor.t1", "power_co:t2" }));
    CHECK(MetersOf("").empty() && MetersOf("  bad id! sensor.a ") == std::vector<std::string>{ "sensor.a" });

    // Kept and read again, and both added up
    HomeSetup kept = Sample();
    kept.grid = "sensor.t1 power_co:t2";
    CHECK(FromJson(JsonView::Parse(ToJson(kept))).grid == kept.grid);
    const EnergyDay day = ReadEnergy(
        kept,
        JsonView::Parse(
            R"({"sensor.t1":[{"start":0,"end":3600000,"change":0.5}],"power_co:t2":[{"start":0,"end":3600000,"change":0.25}]})"),
        JsonView::Parse("{}"), 0.0, 1);
    CHECK(Near(day.grid[0], 0.75f));
}

// A stand-in for Home Assistant: one light, and a token it takes.
class FakeHome
{
public:
    explicit FakeHome(uint16_t port,
                      std::string list = "deki\nF\tup\tUpstairs\nL\tk\tup\nA\tk\tKitchen\nE\tlight.a\tLamp\tk\t\t")
        : m_Listener(Socket::Listen(port, true)),
          m_List(std::move(list))
    {
        CHECK(m_Listener.IsOpen());
        m_Thread = std::thread([this] { Run(); });
    }
    ~FakeHome()
    {
        m_Stop = true;
        m_Thread.join();
    }
    // Someone uses the wall switch
    std::atomic<bool> flip{ false };
    // The network takes the sign-in, but not what all the devices say
    std::atomic<bool> holdsDevices{ false };
    std::atomic<bool> starting{ false };
    // It is there, but nothing gets through any more, either way
    std::atomic<bool> silent{ false };
    std::atomic<int> calls{ 0 };
    std::atomic<int> signIns{ 0 };
    // How often it was asked what the devices say
    std::atomic<int> asks{ 0 };
    std::atomic<int> forecasts{ 0 };
    std::atomic<int> refusals{ 0 };
    std::atomic<bool> revoked{ false };

private:
    void Run()
    {
        while (!m_Stop)
        {
            Socket peer = m_Listener.Accept();
            if (peer.IsOpen())
            {
                Serve(peer);
            }
            std::this_thread::sleep_for(2ms);
        }
    }
    std::string Login(const std::string& in)
    {
        const auto has = [&in](std::string_view part) { return in.find(part) != std::string::npos; };
        if (has("/auth/login_flow "))
        {
            CHECK(has("\"redirect_uri\":\"http://127.0.0.1:18123/\"") && has("[\"homeassistant\",null]"));
            return R"({"type":"form","flow_id":"f7","step_id":"init","errors":{}})";
        }
        if (has("/auth/login_flow/f7"))
        {
            const bool known = has("\"username\":\"sam\"") && has("\"password\":\"p\\\"w\"");
            return has("\"code\":\"123456\"") ? R"({"type":"create_entry","result":"c/1"})"
                   : has("\"code\"")
                       ? R"({"type":"form","flow_id":"f7","step_id":"mfa","errors":{"base":"invalid_code"}})"
                   : known ? R"({"type":"form","flow_id":"f7","step_id":"mfa","errors":{}})"
                           : R"({"type":"form","flow_id":"f7","step_id":"init","errors":{"base":"invalid_auth"}})";
        }
        if (has("/auth/token"))
        {
            // As its own page, or as the panel's that a phone opened
            CHECK(has("code=c%2F1&client_id=http%3A%2F%2F127%2E0%2E0%2E1%3A18123%2F") ||
                  has("code=p%2F1&client_id=http%3A%2F%2F127%2E0%2E0%2E1%"));
            return R"({"access_token":"SECRET-TOKEN","refresh_token":"R","token_type":"Bearer"})";
        }
        revoked = revoked || (has("/auth/revoke") && has("token=R"));
        return "";
    }
    void Serve(Socket& peer)
    {
        std::string in;
        const auto more = [&]
        {
            char chunk[1024];
            const int got = peer.Read(chunk, sizeof(chunk));
            in.append(chunk, static_cast<size_t>(std::max(got, 0)));
            std::this_thread::sleep_for(1ms);
            return got >= 0 && !m_Stop;
        };
        const auto say = [&](const std::string& text) { peer.Write(ServerFrame(0x81, text), 1000); };
        while (in.find("\r\n\r\n") == std::string::npos)
        {
            if (!more())
            {
                return;
            }
        }
        if (in.starts_with("GET /api/picture"))
        {
            const bool known = in.find("Authorization: Bearer SECRET-TOKEN\r\n") != std::string::npos;
            const std::string body(known ? 100'000 : 0, 'x');
            peer.Write(std::string("HTTP/1.0 ") + (known ? "200 OK" : "401 No") +
                           "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body,
                       1000);
            return;
        }
        if (in.starts_with("POST "))
        {
            while (!ReadAnswer("HTTP/1.1 200 " + in.substr(5), false) && more())
            {
            }
            const std::string answer = Login(in);
            peer.Write("HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(answer.size()) + "\r\n\r\n" + answer,
                       1000);
            return;
        }
        in.clear();
        // The first message right behind the answer, as Home Assistant does
        peer.Write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: WebSocket\r\n\r\n" +
                       ServerFrame(0x81, "{\"type\":\"auth_required\"}"),
                   1000);
        int subscription = 0;
        const auto change = [&](const std::string& state)
        {
            m_State = state;
            say("[{\"id\":" + std::to_string(subscription) +
                ",\"type\":\"event\",\"event\":{\"c\":{\"light.a\":{\"+\":{\"s\":\"" + state + "\"}}}}}]");
        };
        while (more())
        {
            if (silent)
            {
                while (silent && !m_Stop)
                {
                    std::this_thread::sleep_for(2ms);
                }
                return;
            }
            if (flip.exchange(false))
            {
                change(m_State == "on" ? "off" : "on");
            }
            while (const auto frame = ClientFrame(in))
            {
                const JsonView m = JsonView::Parse(frame->second);
                const std::string id = std::to_string(static_cast<int>(m["id"].Number().value_or(0)));
                const std::string type = m["type"].Text();
                if (type == "auth")
                {
                    const bool ok = m["access_token"].Text() == "SECRET-TOKEN";
                    say(ok ? "{\"type\":\"auth_ok\"}" : "{\"type\":\"auth_invalid\"}");
                    ++(ok ? signIns : refusals);
                    if (!ok)
                    {
                        return;
                    }
                }
                else if (type == "subscribe_entities")
                {
                    subscription = std::stoi(id);
                    ++asks;
                    say("{\"id\":" + id + ",\"type\":\"result\",\"success\":true,\"result\":null}");
                    while (holdsDevices && more())
                    {
                    }
                    say("{\"id\":" + id + ",\"type\":\"event\",\"event\":{\"a\":{\"light.a\":{\"s\":\"" + m_State +
                        "\",\"a\":{}}}}}");
                }
                else if (type == "auth/long_lived_access_token")
                {
                    CHECK(m["client_name"].Text().starts_with("Home panel "));
                    say("{\"id\":" + id + ",\"type\":\"result\",\"success\":true,\"result\":\"SECRET-TOKEN\"}");
                }
                else if (type == "render_template")
                {
                    const std::string asked = m["template"].Text();
                    say("{\"id\":" + id + ",\"type\":\"event\",\"event\":{\"result\":" +
                        JsonQuote(asked == kListTemplate   ? m_List
                                  : asked == kTimeTemplate ? std::string("deki 3600 1765843200")
                                                           : std::string("deki 2026-12-15T00:00:00+01:00 "
                                                                         "2026-12-15T10:00:00+01:00 10")) +
                        ",\"listeners\":{}}}");
                }
                else if (type == "weather/subscribe_forecast")
                {
                    // It has none by the hour
                    const bool daily = m["forecast_type"].Text() == "daily";
                    ++forecasts;
                    say("{\"id\":" + id + ",\"type\":\"result\",\"success\":" + (daily ? "true" : "false") + "}");
                    if (daily)
                    {
                        say("{\"id\":" + id +
                            ",\"type\":\"event\",\"event\":{\"type\":\"daily\",\"forecast\":[{\"datetime\":"
                            "\"2026-12-24T11:00:00+00:00\",\"condition\":\"rainy\",\"temperature\":7}]}}");
                    }
                }
                else if (type == "get_config")
                {
                    say("{\"id\":" + id + ",\"type\":\"result\",\"success\":true,\"result\":{\"state\":\"" +
                        (starting ? "STARTING" : "RUNNING") + "\"}}");
                }
                else if (type == "config/entity_registry/list_for_display")
                {
                    say("{\"id\":" + id + ",\"type\":\"result\",\"success\":true,\"result\":{\"entities\":[]}}");
                }
                else if (type == "energy/get_prefs")
                {
                    say("{\"id\":" + id +
                        ",\"type\":\"result\",\"success\":true,\"result\":{\"energy_sources\":["
                        "{\"type\":\"grid\",\"stat_energy_from\":\"sensor.grid\"}]}}");
                }
                else if (type == "recorder/statistics_during_period")
                {
                    const double at = ReadTime("2026-12-15T00:00:00+01:00").value() * 1000.0;
                    const bool hours = m["period"].Text() == "hour";
                    say("{\"id\":" + id +
                        ",\"type\":\"result\",\"success\":true,\"result\":{\"sensor.grid\":[{\"start\":" +
                        std::to_string(at + (hours ? 0.0 : 36000000.0)) +
                        ",\"end\":" + std::to_string(at + (hours ? 3600000.0 : 36300000.0)) + ",\"change\":0.25}]}}");
                }
                else if (type == "call_service")
                {
                    ++calls;
                    const bool lock = m["domain"].Text() == "lock";
                    const bool code = m["service_data"]["code"].Text() == "1234";
                    const bool known = m["target"]["entity_id"].Raw() == "[\"light.a\"]";
                    if (lock)
                    {
                        say("{\"id\":" + id +
                            (code ? ",\"type\":\"result\",\"success\":true}"
                                  : ",\"type\":\"result\",\"success\":false,\"error\":{\"code\":"
                                    "\"service_validation_error\",\"translation_key\":"
                                    "\"add_default_code\"}}"));
                        continue;
                    }
                    if (known)
                    {
                        change(m["service"].Text() == "turn_on" ? "on" : "off");
                    }
                    say("{\"id\":" + id + ",\"type\":\"result\",\"success\":" + (known ? "true" : "false") + "}");
                }
            }
        }
    }

    Socket m_Listener;
    std::string m_List;
    std::string m_State = "off";
    std::atomic<bool> m_Stop{ false };
    std::thread m_Thread;
};

// Takes the news until `done` says so, for a few seconds at most.
bool Wait(const std::function<bool()>& done, std::chrono::milliseconds most = 6000ms)
{
    const auto until = std::chrono::steady_clock::now() + most;
    while (std::chrono::steady_clock::now() < until)
    {
        if (done())
        {
            return true;
        }
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

void TestPictures()
{
    FakeHome home(18124);
    const std::atomic<bool> stop{ false };
    const auto get = [&](const std::string& key, size_t most)
    { return HttpGet("127.0.0.1", 18124, false, "/api/picture", key, most, 3000, stop); };
    const HttpAnswer got = get("SECRET-TOKEN", 200'000);
    CHECK(got.status == 200 && got.body == std::string(100'000, 'x'));
    CHECK(get("other", 200'000).status == 401);
    // Longer than wanted
    CHECK(get("SECRET-TOKEN", 50'000).status == 0);
}

// The time, from what Home Assistant says it is where the home is.
void TestClock()
{
    CHECK(ReadServerTime("deki 3600 1765843200") == (ServerTime{ .offset = 3600, .now = 1765843200 }));
    CHECK(ReadServerTime("deki -16200 1765843200") == (ServerTime{ .offset = -16200, .now = 1765843200 }));
    for (const char* wrong : { "", "deki", "deki ", "deki x 5", "deki 3600", "deki 3600 ", "deki 360000 1765843200",
                               "3600 1765843200", "deki 2026-12-15T00:00:00+01:00 x 10" })
    {
        CHECK(!ReadServerTime(wrong));
    }
    using Time = HomeClock::Time;
    // A Tuesday midnight, and the evening before in Newfoundland
    CHECK(HomeClock::At(1765843200) == (Time{ .year = 2025, .month = 12, .day = 16, .weekday = 2 }));
    CHECK(HomeClock::At(1765843200 - 12600) ==
          (Time{ .year = 2025, .month = 12, .day = 15, .weekday = 1, .hour = 20, .minute = 30 }));
    CHECK(HomeClock::At(1835395199) ==
          (Time{ .year = 2028, .month = 2, .day = 28, .weekday = 1, .hour = 23, .minute = 59, .second = 59 }));
    CHECK(HomeClock::Date(HomeClock::At(1835395200)) == "Tuesday, 29 February");
}

// A phone signs in: what its browser does, up to Home Assistant's own page.
void TestPhone(HomeLink& link, FakeHome& home)
{
    const std::string server = Sample().server;
    const auto next = [&link]
    {
        std::optional<SetupAnswer> answer;
        Wait(
            [&]
            {
                if (std::optional<HomeLink::News> news = link.TakeNews(); news && news->setup)
                {
                    answer = std::move(news->setup);
                }
                return answer.has_value();
            });
        CHECK(answer && answer->id == 77);
        return answer.value_or(SetupAnswer{});
    };
    link.Ask({ .kind = SetupJob::Kind::Phone, .id = 77, .server = server });
    const std::string page = next().page;
    // With a port only when something here has the browsers' own
    CHECK(page == "http://127.0.0.1/" || page.starts_with("http://127.0.0.1:812"));
    const auto port = static_cast<uint16_t>(page == "http://127.0.0.1/" ? 80 : std::stoi(page.substr(17)));
    const auto open = [port](const std::string& path)
    {
        Socket phone = Socket::Connect("127.0.0.1", port, 1000);
        phone.Write("GET " + path + " HTTP/1.1\r\nHost: x\r\n\r\n", 1000);
        std::string in;
        Wait(
            [&]
            {
                char chunk[1024];
                const int got = phone.Read(chunk, sizeof(chunk));
                in.append(chunk, static_cast<size_t>(std::max(got, 0)));
                return got < 0;
            });
        return in;
    };
    // A browser also opens one it says nothing on
    const Socket silent = Socket::Connect("127.0.0.1", port, 1000);
    CHECK(open("/favicon.ico").starts_with("HTTP/1.1 404"));
    const std::string sent = open("/");
    CHECK(sent.starts_with("HTTP/1.1 302"));
    CHECK(sent.find("Location: " + server + "/auth/authorize?response_type=code&client_id=" + FormValue(page) +
                    "&redirect_uri=" + FormValue(page + "back") + "&state=") != std::string::npos);
    const size_t at = sent.find("&state=") + 7;
    const std::string state = sent.substr(at, sent.find("\r\n", at) - at);
    CHECK(state.size() == 24);
    // Somebody else's code, or none
    CHECK(open("/back?code=p%2F1&state=x").starts_with("HTTP/1.1 400"));
    CHECK(open("/back?code=p%2F1").starts_with("HTTP/1.1 400"));
    CHECK(open("/back?error=no&state=" + state).starts_with("HTTP/1.1 400"));
    home.revoked = false;
    CHECK(open("/back?code=p%2F1&state=" + state).starts_with("HTTP/1.1 200"));
    SetupAnswer in = next();
    if (in.phoneBack)
    {
        in = next();
    }
    CHECK(in.signIn.token == "SECRET-TOKEN" && in.list.find("light.a") != std::string::npos && home.revoked);
    // It is gone with that, and with whatever is asked next
    CHECK(!Socket::Connect("127.0.0.1", port, 300).IsOpen());
    link.Ask({ .kind = SetupJob::Kind::Phone, .id = 77, .server = server });
    CHECK(next().page == page);
    CHECK(open("/").find("&state=" + state) == std::string::npos);
    link.Ask({ .kind = SetupJob::Kind::EndPhone });
    CHECK(Wait([&] { return !Socket::Connect("127.0.0.1", port, 100).IsOpen(); }));
    link.Ask({ .kind = SetupJob::Kind::Phone, .id = 77, .server = "http://127.0.0.1:18124" });
    CHECK(next().signIn.error.find("No answer") != std::string::npos);
}

void TestAsked()
{
    const std::optional<PageAsked> asked = ReadAsked("GET /back?code=a%2Fb+c&state=1 HTTP/1.1\r\nHost: x\r\n\r\n");
    CHECK(asked && asked->path == "/back" && QueryValue(asked->query, "code") == "a/b c");
    CHECK(asked && QueryValue(asked->query, "state") == "1" && QueryValue(asked->query, "stat").empty());
    CHECK(QueryValue("code=%", "code") == "%" && QueryValue("code=%zz", "code") == "%zz");
    CHECK(QueryValue("&&", "a").empty() && QueryValue("", "a").empty());
    CHECK(!ReadAsked("POST / HTTP/1.1\r\n") && !ReadAsked("GET http://x/ HTTP/1.1\r\n") && !ReadAsked(""));
    CHECK(ReadAsked("GET /\r\n").value_or(PageAsked{}).path == "/");
}

void TestLink()
{
    HomeLink link;
    std::string light;
    bool refused = false;
    std::vector<CallAnswer> answers;
    std::optional<EnergyDay> energy;
    std::optional<ServerTime> time;
    std::optional<SetupAnswer> answer;
    const auto light_is = [&](const char* state)
    {
        return [&, state]
        {
            if (auto news = link.TakeNews())
            {
                if (news->entities.contains("light.a"))
                {
                    light = news->entities["light.a"].state;
                }
                refused = refused || news->refused;
                answers.insert(answers.end(), news->answers.begin(), news->answers.end());
                energy = news->energy ? news->energy : energy;
                time = news->time ? news->time : time;
                answer = news->setup ? std::move(news->setup) : std::move(answer);
            }
            return light == state;
        };
    };
    link.Start(Sample());
    std::this_thread::sleep_for(50ms);
    // No network yet: nothing is tried
    CHECK(link.State() == LinkState::Connecting);
    {
        FakeHome home(18123);
        link.SetNetwork(true);
        CHECK(Wait(light_is("off")));
        CHECK(link.State() == LinkState::Online);
        link.Call(LightsOn({ "light.a" }, 50, {}));
        CHECK(Wait(light_is("on")));
        // Each answer finds its way back to who asked
        ServiceCall unlock = Plain("lock.a", "unlock");
        unlock.tag = 7;
        CHECK(link.Call(unlock));
        unlock.tag = 8;
        unlock.data = "\"code\":\"1234\"";
        CHECK(link.Call(unlock));
        CHECK(Wait(
            [&]
            {
                light_is("")();
                return answers.size() == 2;
            }));
        CHECK(answers.size() == 2 && answers[0].tag == 7 && !answers[0].done && answers[0].why == "add_default_code");
        CHECK(answers.size() == 2 && answers[1].tag == 8 && answers[1].done && !refused);
        home.flip = true;
        CHECK(Wait(light_is("off")));
        link.Call(Plain("light.gone", "turn_on"));
        CHECK(Wait(
            [&]
            {
                light_is("")();
                return refused && energy;
            }));
        CHECK(energy && Near(energy->grid[0], 0.25f) && Near(energy->grid[10], 0.25f) && energy->hour == 10);
        CHECK(time == (ServerTime{ .offset = 3600, .now = 1765843200 }));
        CHECK(home.signIns == 1);

        // The weather to come, while it is wanted
        std::vector<ForecastNews> weather;
        link.Watch("weather.home");
        link.Watch("weather.home");
        CHECK(Wait(
            [&]
            {
                if (auto news = link.TakeNews())
                {
                    weather.insert(weather.end(), news->forecasts.begin(), news->forecasts.end());
                }
                return weather.size() == 2;
            }));
        CHECK(weather.size() == 2 && weather[0].none && !weather[0].daily);
        CHECK(weather.size() == 2 && weather[1].daily && weather[1].steps.size() == 1);
        CHECK(home.forecasts == 2);
        link.Watch({});

        // The same home set up another way: the link stays up, and tells anew
        // what the devices say and the time
        HomeSetup other = Sample();
        other.loose = { "light.other" };
        light.clear();
        time.reset();
        HomeSetup same = Sample();
        same.hidden = { "light.gone" };
        const int asks = home.asks;
        link.Change(same);
        CHECK(Wait(light_is("off")) && link.State() == LinkState::Online);
        CHECK(Wait(
            [&]
            {
                light_is("")();
                return time.has_value();
            }));
        CHECK(home.signIns == 1 && home.asks == asks + 1);
        // Under a screen that stays, the same devices are not asked for again
        link.Refresh(Sample());
        link.Call(LightsOn({ "light.a" }, 50, {}));
        CHECK(Wait(light_is("on")) && link.State() == LinkState::Online);
        CHECK(home.signIns == 1 && home.asks == asks + 1);
        home.flip = true;
        CHECK(Wait(light_is("off")));
        // Others are, on the same link, which stays online
        light.clear();
        link.Refresh(other);
        CHECK(Wait(light_is("off")) && link.State() == LinkState::Online);
        CHECK(home.signIns == 1 && home.asks == asks + 2);
        // It still does what it is asked
        link.Call(LightsOn({ "light.a" }, 50, {}));
        CHECK(Wait(light_is("on")));
        home.flip = true;
        CHECK(Wait(light_is("off")));
    }
    CHECK(Wait([&] { return link.State() == LinkState::Unreachable; }));
    // Must not happen later, when it is back
    link.TakeDropped();
    CHECK(!link.Call(LightsOn({ "light.a" }, {}, {})));
    CHECK(link.TakeDropped() && !link.TakeDropped());
    {
        FakeHome home(18123);
        home.holdsDevices = true;
        CHECK(Wait([&] { return home.signIns == 1; }, 12000ms));
        std::this_thread::sleep_for(200ms);
        // Let in, but nothing is known of the devices yet
        CHECK(link.State() == LinkState::Unreachable);
        home.holdsDevices = false;
        CHECK(Wait([&] { return link.State() == LinkState::Online; }));
        light.clear();
        std::this_thread::sleep_for(200ms);
        CHECK(Wait(light_is("off")));

        HomeSetup wrong = Sample();
        wrong.token = "WRONG";
        link.Start(wrong);
        CHECK(Wait([&] { return link.State() == LinkState::BadToken; }));
        std::this_thread::sleep_for(1500ms);
        // Asked once, not again and again
        CHECK(home.refusals == 1);

        // Setting it up, from the first look to the list
        const auto ask = [&](SetupJob job)
        {
            static int s_Id = 0;
            job.id = ++s_Id;
            answer.reset();
            link.Ask(std::move(job));
            CHECK(Wait(
                [&]
                {
                    light_is("")();
                    return answer.has_value();
                },
                12000ms));
            CHECK(answer && answer->id == s_Id);
            return answer.value_or(SetupAnswer{});
        };
        using Kind = SetupJob::Kind;
        const std::string server = Sample().server;
        ask({ .kind = Kind::Find });
        CHECK(ask({ .kind = Kind::SignIn, .server = "http://127.0.0.1:18124", .name = "sam", .secret = "x" })
                  .signIn.error.find("No answer") != std::string::npos);
        const SetupAnswer wrongPassword = ask({ .kind = Kind::SignIn, .server = server, .name = "sam", .secret = "x" });
        CHECK(wrongPassword.signIn.wrong && wrongPassword.signIn.token.empty() && wrongPassword.list.empty());
        CHECK(ask({ .kind = Kind::SignIn, .server = server, .name = "sam", .secret = "p\"w" }).signIn.wantsCode);
        CHECK(ask({ .kind = Kind::Code, .server = server, .secret = "1" }).signIn.wrong);
        const SetupAnswer in = ask({ .kind = Kind::Code, .server = server, .secret = "123456" });
        CHECK(in.signIn.token == "SECRET-TOKEN" && home.revoked);
        CHECK(in.list.find("E\tlight.a\tLamp\tk") != std::string::npos && in.error.empty());
        CHECK(Suggest(HomeList(in.list)).grid == "sensor.grid");
        TestPhone(link, home);
        CHECK(!ask({ .kind = Kind::List, .server = server, .secret = "SECRET-TOKEN" }).list.empty());
        // Half a list would take from the panel what is not there yet
        home.starting = true;
        const SetupAnswer early = ask({ .kind = Kind::List, .server = server, .secret = "SECRET-TOKEN" });
        CHECK(early.list.empty() && early.error.find("still starting") != std::string::npos);
        home.starting = false;
        CHECK(ask({ .kind = Kind::List, .server = server, .secret = "WRONG" }).error.find("Sign in again") !=
              std::string::npos);
    }
    link.Stop();
}

}

// Names as the panel's fonts can draw them.
void TestWords()
{
    CHECK(Drawable("Living room") == "Living room");
    CHECK(Drawable("Ba\xC3\xB1o") == "Ba\xC3\xB1o");
    // Lodz with its Polish letters
    CHECK(Drawable("\xC5\x81\xC3\xB3\x64\xC5\xBA") == "L\xC3\xB3\x64z");
    CHECK(Drawable("Kid\xE2\x80\x99s room") == "Kid's room");
    // An emoji in front goes, and its space with it
    CHECK(Drawable("\xF0\x9F\x92\xA1 Lamp") == "Lamp");
    CHECK(Drawable("a\nb") == "ab");
    // Cut short in the middle of a letter
    CHECK(Drawable("ab\xE2\x80").substr(0, 2) == "ab");
    CHECK(Drawable("").empty());
    // What a device is, for somebody who does not read ids
    CHECK(KindWord("light.sofa", "") == "Light" && KindWord("climate.hall", "") == "Thermostat");
    CHECK(KindWord("binary_sensor.front", "door") == "Door sensor" && KindWord("binary_sensor.x", "") == "Sensor");
    CHECK(KindWord("cover.garage", "garage") == "Garage door" && KindWord("cover.living", "shutter") == "Blind");
    CHECK(KindWord("media_player.tv", "tv") == "TV" && KindWord("thing.new", "") == "Device");
    // The icon of its kind, as on its tile
    CHECK(KindIcon("light.sofa", "") == "bulb" && KindIcon("switch.tv", "") == "plug");
    CHECK(KindIcon("cover.living", "shutter") == "blinds" && KindIcon("cover.garage", "garage") == "door");
    CHECK(KindIcon("media_player.tv", "tv") == "tv" && KindIcon("media_player.hall", "speaker") == "play");
    CHECK(KindIcon("sensor.hall", "temperature") == "thermo" && KindIcon("sensor.meter", "power") == "bolt");
    CHECK(KindIcon("binary_sensor.front", "window") == "window" && KindIcon("binary_sensor.x", "") == "gauge");
    for (const auto& [id, cls] : { std::pair<std::string, std::string>{ "sensor.a", "humidity" },
                                   { "binary_sensor.a", "motion" },
                                   { "cover.a", "shutter" },
                                   { "climate.a", "" } })
    {
        Entity e;
        e.state = "on";
        e.cls = cls;
        CHECK(ThingOf(id, { { id, e } }, {}).icon == KindIcon(id, cls));
    }
    CHECK(Nice("bed_light") == "Bed light");
}

// The menu down the side, as it comes and as somebody arranged it.
void TestMenu()
{
    using Kind = MenuPage::Kind;
    const std::vector<MenuPage> plain = MenuOf({}, [](Kind kind) { return kind != Kind::Blinds; });
    CHECK(plain.size() == 7 && plain[0].name == "Home" && plain[0].icon == "house" && plain[1].name == "Rooms");
    CHECK(plain[3].name == "Climate" && plain[4].name == "Security" && plain[5].name == "Media" &&
          plain[6].name == "Switches");
    CHECK(!std::ranges::contains(plain, Kind::Blinds, &MenuPage::kind));

    const HomeSetup setup = FromJson(JsonView::Parse(R"({"menu":[
        {"kind":"own","name":"Garden","icon":"leaf","devices":["switch.pump","not an id","sensor.rain"]},
        {"kind":"lights","name":"Lamps"},{"kind":"lights"},{"kind":"nonsense"}]})"));
    // Home and the rooms cannot be lost, and no kind is there twice
    CHECK(setup.menu.size() == 4 && setup.menu[0].kind == Kind::Home && setup.menu[1].kind == Kind::Rooms);
    CHECK(setup.menu[2].devices == std::vector<std::string>{ "switch.pump", "sensor.rain" });
    CHECK(FromJson(JsonView::Parse(ToJson(setup))) == setup);
    CHECK(setup.Entities() == std::vector<std::string>{ "sensor.rain", "switch.pump" });
    const std::vector<MenuPage> shown = MenuOf(setup.menu, [](Kind) { return true; });
    CHECK(shown.size() == 4 && shown[2].name == "Garden" && shown[2].icon == "leaf");
    CHECK(shown[3].name == "Lamps" && shown[3].icon == "bulb");
    // What the home has no more is left out; somebody's own page stays
    CHECK(MenuOf(setup.menu, [](Kind) { return false; }).size() == 3);

    std::string many = R"({"menu":[)";
    for (int i = 0; i < 20; ++i)
    {
        many += std::string(i > 0 ? "," : "") + R"({"kind":"own","name":"A"})";
    }
    const HomeSetup full = FromJson(JsonView::Parse(many + "]}"));
    CHECK(full.menu.size() == kMaxPages && full.menu[0].kind == Kind::Home);
    // A setup from before there were menus
    CHECK(FromJson(JsonView::Parse(R"({"server":"a"})")).menu.empty());
}

// Any device on a tile: what it says, and what a tap does.
void TestThings()
{
    Entities e;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "light.a":{"s":"on","a":{"brightness":102,"friendly_name":"Lamp"}},
        "switch.a":{"s":"off","a":{}},
        "switch.gone":{"s":"unavailable","a":{"friendly_name":"Pump"}},
        "cover.blind":{"s":"open","a":{"current_position":60,"device_class":"blind"}},
        "cover.garage":{"s":"closed","a":{"device_class":"garage"}},
        "cover.moving":{"s":"opening","a":{"current_position":20}},
        "lock.a":{"s":"locked","a":{}},
        "scene.a":{"s":"unknown","a":{}},
        "button.a":{"s":"unknown","a":{}},
        "sensor.watts":{"s":"1480.2","a":{"unit_of_measurement":"W","device_class":"power"}},
        "sensor.warm":{"s":"21.40","a":{"unit_of_measurement":"°C","device_class":"temperature"}},
        "sensor.damp":{"s":"55","a":{"unit_of_measurement":"%","device_class":"humidity"}},
        "sensor.washer":{"s":"rinse_hold","a":{}},
        "sensor.done":{"s":"2026-12-15T11:00:00+00:00","a":{"device_class":"timestamp"}},
        "binary_sensor.leak":{"s":"on","a":{"device_class":"moisture"}},
        "binary_sensor.window":{"s":"off","a":{"device_class":"window"}},
        "person.a":{"s":"not_home","a":{}},
        "siren.a":{"s":"off","a":{}},
        "alarm_control_panel.a":{"s":"armed_away","a":{}},
        "climate.a":{"s":"heat","a":{"temperature":20.0}},
        "media_player.a":{"s":"playing","a":{"media_title":"Song"}}
    }})"),
               e);
    const std::optional<double> now = ReadTime("2026-12-15T10:35:00+00:00");
    const auto thing = [&](const char* id) { return ThingOf(id, e, now); };
    const auto says = [&](const char* id) { return ThingOf(id, e, now).says; };
    const auto tap = [&](const char* id)
    {
        const std::optional<ServiceCall> call = TapOn(id, e);
        return call ? call->domain + "." + call->service : std::string();
    };
    CHECK(says("light.a") == "40%" && thing("light.a").name == "Lamp" && tap("light.a") == "light.turn_off");
    CHECK(says("switch.a") == "Off" && thing("switch.a").name == "A" && tap("switch.a") == "switch.turn_on");
    CHECK(says("switch.gone") == "No answer" && thing("switch.gone").name == "Pump" && tap("switch.gone").empty());
    CHECK(says("switch.never") == "No answer" && tap("switch.never").empty());
    CHECK(says("cover.blind") == "60% open" && tap("cover.blind") == "cover.close_cover");
    CHECK(!thing("cover.blind").asks && !thing("cover.blind").warns);
    CHECK(says("cover.moving") == "Opening" && tap("cover.moving") == "cover.stop_cover");
    // What opens the house asks first
    CHECK(says("cover.garage") == "Closed" && tap("cover.garage") == "cover.open_cover" && thing("cover.garage").asks);
    CHECK(says("lock.a") == "Locked" && tap("lock.a") == "lock.unlock" && thing("lock.a").asks);
    CHECK(tap("scene.a") == "scene.turn_on" && tap("button.a") == "button.press");
    CHECK(says("sensor.watts") == "1480 W" && says("sensor.warm") == "21.4 °C" && says("sensor.damp") == "55%");
    CHECK(says("sensor.washer") == "Rinse hold" && says("sensor.done") == "In 25 min");
    CHECK(tap("sensor.watts").empty() && !thing("sensor.watts").taps);
    CHECK(says("binary_sensor.leak") == "Wet" && thing("binary_sensor.leak").warns);
    CHECK(says("binary_sensor.window") == "Closed" && !thing("binary_sensor.window").warns);
    CHECK(says("person.a") == "Away" && says("alarm_control_panel.a") == "Armed away");
    CHECK(tap("alarm_control_panel.a").empty());
    // It is loud: it asks first, as what opens the house does
    CHECK(thing("siren.a").asks == (says("siren.a") == "Off"));
    CHECK(tap("siren.a") == (says("siren.a") == "Off" ? "siren.turn_on" : "siren.turn_off"));
    CHECK(says("climate.a") == "On · 20.0°" && tap("climate.a").empty());
    CHECK(says("media_player.a") == "Song" && tap("media_player.a") == "media_player.media_pause");
}

// Which tiles a page has, and where they go.
void TestPlaces()
{
    using Kind = MenuPage::Kind;
    HomeSetup setup = Sample();
    setup.rooms[0].name = "Kitchen";
    setup.rooms[0].devices.push_back("lock.back");
    setup.blinds = { { "Kitchen blind", "cover.k" }, { "Left", "cover.left" } };
    const auto ids = [](const std::vector<Spot>& spots)
    {
        std::string out;
        for (const Spot& spot : spots)
        {
            out += (out.empty() ? "" : " ") + spot.ids.front() + (spot.ids.size() > 1 ? "+" : "");
        }
        return out;
    };
    // The lights as one first, and the blind called after the room
    CHECK(ids(InRoom(setup, 0)) == "light.a+ light.a light.b climate.k climate.old cover.k switch.tv lock.back");
    CHECK(ids(InRoom(setup, 1)) == "light.a" && InRoom(setup, 2).empty() && InRoom(setup, -1).empty());
    const std::vector<int> both{ 0, 1 };
    const std::vector<int> second{ 1 };
    CHECK(ids(OfKind(setup, Kind::Lights, both)) == "light.a light.b light.a");
    CHECK(ids(OfKind(setup, Kind::Heating, both)) == "climate.k climate.old");
    CHECK(ids(OfKind(setup, Kind::Plugs, both)) == "switch.tv" && OfKind(setup, Kind::Plugs, second).empty());
    CHECK(ids(OfKind(setup, Kind::Blinds, {})) == "cover.k cover.left");
    // A floor with nothing of a kind is not offered, whatever is in no room
    HomeSetup loose = setup;
    loose.loose = { "climate.attic" };
    CHECK(HasIn(loose, Kind::Heating, both) && !HasIn(loose, Kind::Heating, second));
    CHECK(IconFor("Cameras") == "camera" && IconFor("My garden") == "leaf" && IconFor("Oscar") == "star" &&
          IconFor("") == "star");
    CHECK(HasKind(setup, Kind::Plugs) && !HasKind(HomeSetup{}, Kind::Lights));

    // What keeps the home safe and what plays: of every room, then the cards'
    HomeSetup safe = setup;
    safe.rooms[1].devices = { "alarm_control_panel.home", "media_player.tv", "lock.back" };
    safe.lock = "lock.front";
    safe.doorbell = "binary_sensor.bell";
    safe.media = "media_player.tv";
    CHECK(ids(OfKind(safe, Kind::Security, second)) ==
          "lock.back alarm_control_panel.home lock.front binary_sensor.bell");
    CHECK(ids(OfKind(safe, Kind::Media, {})) == "media_player.tv");
    CHECK(OfKind(safe, Kind::Security, {}).front().tellsRoom && !OfKind(safe, Kind::Security, {}).back().tellsRoom);
    CHECK(CountOf(safe, Kind::Security) == 4 && CountOf(safe, Kind::Lights) == 3 &&
          CountOf(HomeSetup{}, Kind::Media) == 0);
    // The panel starts with the rooms; a page of each kind the home has can be
    // added ready made
    const auto kinds = [](const std::vector<MenuPage>& menu)
    {
        std::string out;
        for (const MenuPage& page : menu)
        {
            out += Dressed(page).name + " ";
        }
        return out;
    };
    CHECK(kinds(PlainMenu()) == "Home Rooms ");
    CHECK(kinds(KindPages(safe)) == "Lights Climate Blinds Security Media Switches ");
    CHECK(KindPages(HomeSetup{}).empty());
    // Arranged by somebody: the devices it has now, once each, its name and icon
    const MenuPage lights = Arranged(safe, { .kind = Kind::Lights });
    CHECK(lights.kind == Kind::Own && lights.name == "Lights" && lights.icon == "bulb" &&
          lights.devices == std::vector<std::string>({ "light.a", "light.b" }));
    CHECK(Arranged(safe, { .kind = Kind::Security, .name = "Safe" }).name == "Safe");

    MenuPage page{ .kind = Kind::Own,
                   .name = "Mine",
                   .icon = "star",
                   .devices = { "camera.a", "light.a", "light.b" },
                   .sizes = { { "light.b", TileSize::Wide } } };
    CHECK(SizeOn(page, "camera.a") == TileSize::Big && SizeOn(page, "light.a") == TileSize::Small);
    CHECK(OnPage(page)[2].size == TileSize::Wide);
    setup.menu = { { .kind = Kind::Home }, { .kind = Kind::Rooms }, page };
    CHECK(FromJson(JsonView::Parse(ToJson(setup))).menu == setup.menu);

    const std::vector<TileSize> sizes{ TileSize::Small, TileSize::Big, TileSize::Big, TileSize::Small, TileSize::Wide };
    const std::vector<Cell> cells = Pack(sizes, 4);
    CHECK((cells[0] == Cell{ 0, 0, 1, 1 }) && (cells[1] == Cell{ 0, 1, 2, 2 }));
    // The next big one has no room beside it; small ones go in the holes
    CHECK((cells[2] == Cell{ 2, 0, 2, 2 }) && (cells[3] == Cell{ 0, 3, 1, 1 }) && (cells[4] == Cell{ 2, 2, 2, 1 }));
    CHECK((Pack(sizes, 1)[1] == Cell{ 2, 0, 1, 2 }) && Pack({}, 4).empty());
    // No empty row over a large one: those before it stand on each other
    using enum TileSize;
    const auto pack = [](std::vector<TileSize> all, int across) { return Pack(all, across); };
    CHECK(pack({ Wide, Wide, Big, Small }, 4) ==
          (std::vector<Cell>{ { 0, 0, 2, 1 }, { 1, 0, 2, 1 }, { 0, 2, 2, 2 }, { 2, 0, 1, 1 } }));
    CHECK(pack({ Small, Small, Small, Big, Small }, 4) ==
          (std::vector<Cell>{ { 0, 0, 1, 1 }, { 0, 1, 1, 1 }, { 1, 0, 1, 1 }, { 0, 2, 2, 2 }, { 1, 1, 1, 1 } }));
    CHECK(pack({ Small, Small, Big }, 3) == (std::vector<Cell>{ { 0, 0, 1, 1 }, { 1, 0, 1, 1 }, { 0, 1, 2, 2 } }));
    CHECK((pack({ Big, Big, Wide, Wide, Big }, 4)[4] == Cell{ 2, 2, 2, 2 }));
    // One over the other: beside what is before it, and four of them in a row
    CHECK(pack({ Small, Small, Tall }, 2) == (std::vector<Cell>{ { 0, 0, 1, 1 }, { 1, 0, 1, 1 }, { 0, 1, 1, 2 } }));
    CHECK(pack({ Big, Wide, Wide, Tall, Tall }, 4) ==
          (std::vector<Cell>{ { 0, 0, 2, 2 }, { 0, 2, 2, 1 }, { 1, 2, 2, 1 }, { 2, 0, 1, 2 }, { 2, 1, 1, 2 } }));
    // Beside a wide one there is no room for it when only three are across
    CHECK((pack({ Wide, Small, Big }, 3)[2] == Cell{ 2, 0, 2, 2 }));
    // However they come, no two are in one place and none is outside
    unsigned seed = 7;
    for (int round = 0; round < 400; ++round)
    {
        std::vector<TileSize> all(static_cast<size_t>(1 + round % 11));
        for (TileSize& size : all)
        {
            seed = seed * 1103515245u + 12345u;
            size = static_cast<TileSize>((seed >> 16) % 4);
        }
        const int across = 1 + round % 4;
        std::map<std::pair<int, int>, int> uses;
        bool fits = true;
        for (const Cell& cell : Pack(all, across))
        {
            fits =
                fits && cell.column >= 0 && cell.column + cell.wide <= across && (cell.tall == 1 || cell.row % 2 == 0);
            for (int k = 0; k < cell.wide * cell.tall; ++k)
            {
                fits = ++uses[{ cell.row + k / cell.wide, cell.column + k % cell.wide }] == 1 && fits;
            }
        }
        CHECK(fits);
    }
}

// The menu as the panel shows it, and a page of a kind that somebody arranges
// there: it becomes their own, and is kept a moment later.
void TestPanelMenu()
{
    using Kind = MenuPage::Kind;
    HomeSetup setup = Sample();
    PanelMenu menu(setup);
    menu.Build();
    // It starts with Home and the rooms, and nothing of a kind
    CHECK(menu.Size() >= 1 && menu[0].kind == Kind::Home &&
          !std::ranges::contains(menu.Pages(), Kind::Lights, &MenuPage::kind));
    // A page of the lights, added ready made
    setup.menu = { MenuPage{ .kind = Kind::Rooms }, MenuPage{ .kind = Kind::Lights } };
    menu.Build();
    const auto lights =
        static_cast<size_t>(std::ranges::find(menu.Pages(), Kind::Lights, &MenuPage::kind) - menu.Pages().begin());
    CHECK(lights == 1 && lights < menu.Size() && !menu.Due(10.0f));
    // The rooms stay the panel's own
    menu.MakeOwn(0);
    CHECK(menu[0].kind == Kind::Rooms && !menu.Change(0, [](MenuPage&) {}));

    CHECK(menu.OwnPlace(lights, "light.b") == 1 && menu.OwnPlace(lights, "light.none") == -1);
    CHECK(menu[lights].kind == Kind::Own && menu[lights].name == "Lights");
    CHECK(std::ranges::count(setup.menu, Kind::Own, &MenuPage::kind) == 1);
    CHECK(menu.Change(lights, [](MenuPage& page) { page.sizes["light.a"] = TileSize::Wide; }));
    CHECK(SizeOn(menu[lights], "light.a") == TileSize::Wide &&
          SizeOn(*std::ranges::find(setup.menu, Kind::Own, &MenuPage::kind), "light.a") == TileSize::Wide);
    // Kept once, a moment later
    CHECK(!menu.Due(1.0f) && !menu.Due(1.0f, true) && !menu.Due(1.0f, true));
    CHECK(menu.Due(1.0f) && !menu.Due(1.0f));
    // Its place stays where it was
    menu.Build();
    CHECK(menu[lights].kind == Kind::Own && menu.Change(lights, [](MenuPage&) {}));

    // Home is filled by the panel until somebody changes it
    setup.menu.clear();
    menu.Build();
    const std::vector<std::string> filled = menu[0].devices;
    CHECK(menu[0].kind == Kind::Home && std::ranges::contains(filled, kClockTile) && setup.menu.empty());
    CHECK(menu.OwnPlace(0, filled.back()) == static_cast<int>(filled.size()) - 1);
    CHECK(menu.Change(0, [](MenuPage& page) { page.devices.pop_back(); }));
    CHECK(menu[0].kind == Kind::Home && menu[0].devices.size() == filled.size() - 1 &&
          setup.menu[0].devices == menu[0].devices);
}

// Where the board's tiles go: the rooms fill the page, other tiles keep one
// size, and more rows than fit scroll.
// What is on a tile fills it, and stays on it
void TestTileFill()
{
    for (const auto& [wide, tall] : { std::pair{ 188.0f, 62.0f }, { 188.0f, 122.0f }, { 265.0f, 122.0f },
                                      { 420.0f, 122.0f }, { 188.0f, 316.0f }, { 420.0f, 316.0f } })
    {
        for (int count = 1; count <= 9; ++count)
        {
            const PartGrid grid = PartGrid::Of(wide, tall, count);
            CHECK(grid.shown >= 1 && grid.shown <= std::min(count, PartGrid::kMost));
            for (int p = 0; p < grid.shown; ++p)
            {
                const PartGrid::Spot spot = grid.SpotOf(p);
                CHECK(spot.x - grid.side * 0.5f >= 0.0f && spot.x + grid.side * 0.5f <= wide);
                CHECK(spot.y - grid.side * 0.5f >= 0.0f && spot.y + grid.side * 0.5f <= tall);
                CHECK(spot.left >= 0.0f && spot.right <= wide && (!grid.names || spot.right - spot.left >= 74.0f));
                // A finger on one is on no other
                CHECK(grid.side + 8.0f <= grid.cellWide && grid.side + 8.0f <= grid.cellTall);
                CHECK(spot.name + 8.0f <= tall && (!grid.says || spot.under + 9.0f <= tall));
            }
        }
    }
    // A larger tile shows more, or shows it larger
    const PartGrid small = PartGrid::Of(188.0f, 122.0f, 8);
    const PartGrid big = PartGrid::Of(420.0f, 316.0f, 8);
    CHECK(small.shown == 6 && !small.names && small.side == 52.0f && big.shown == 6 && big.names && big.columns == 3 &&
          big.side > small.side && big.says);
    CHECK(PartGrid::Of(188.0f, 122.0f, 1).beside && PartGrid::Of(420.0f, 122.0f, 1).side == 72.0f &&
          PartGrid::Of(420.0f, 316.0f, 1).side == 112.0f);
    CHECK(PartGrid::Of(188.0f, 122.0f, 0).shown == 0);
    // Names as long as all of them fit
    CHECK(PartGrid::Of(188.0f, 122.0f, 2).names && !PartGrid::Of(188.0f, 122.0f, 3).names);
    // Rooms as large have buttons as large, however few are in them
    for (int count = 1; count <= 5; ++count)
    {
        CHECK(PartGrid::Of(420.0f, 122.0f, count).side == 72.0f);
    }

    for (const auto& [width, height] : { std::pair{ 220.0f, 133.0f }, { 452.0f, 122.0f }, { 220.0f, 278.0f },
                                         { 452.0f, 278.0f }, { 452.0f, 376.0f } })
    {
        for (const bool measures : { false, true })
        {
            for (const bool silent : { false, true })
            {
                const PlainFill fill = PlainFill::Of(width, height, measures && !silent, silent);
                CHECK(fill.badgeY - fill.badge * 0.5f >= 8.0f && fill.nameY + 10.0f <= height && fill.saysY + 6.0f <= height);
                CHECK(fill.left >= 12.0f && fill.right <= width - 10.0f && fill.right - fill.left > 150.0f);
                CHECK(fill.badge == 48.0f || height > 200.0f || fill.left >= fill.badgeX + fill.badge * 0.5f + 8.0f);
            }
        }
    }
}

void TestTileGrid()
{
    const auto smalls = [](size_t n) { return std::vector<TileSize>(n, TileSize::Small); };
    const TileGrid four = TileGrid::Of({ .rooms = true, .sizes = smalls(4) });
    CHECK(four.columns == 2 && four.rows == 2 && !four.more && four.width == TileGrid::WidthOf(false));
    // Not taller than wide, and on even pixels
    CHECK(four.tileHeight == 182.0f && four.tileWidth == 452.0f);
    CHECK(TileGrid::Of({ .rooms = true, .sizes = smalls(5) }).columns == 3);
    CHECK(TileGrid::Of({ .rooms = true, .narrow = true, .sizes = smalls(2) }).columns == 3);
    const TileGrid devices = TileGrid::Of({ .underButtons = true, .sizes = smalls(13) });
    CHECK(devices.columns == 4 && devices.rows == 4 && devices.more && devices.top == 130.0f);
    // Part of the next row shows
    CHECK(devices.height > 3.0f * devices.tileHeight + 2.0f * TileGrid::kGap);
    const TileGrid own = TileGrid::Of({ .own = true, .low = true, .sizes = { TileSize::Big, TileSize::Small } });
    CHECK(own.bands == 2 && own.rows == 2 && !own.more && own.height == TileGrid::FootOf(true) - 84.0f);
    // Home: four rows are the whole screen; under the bar for changing it they scroll
    const std::vector<TileSize> all{ TileSize::Big, TileSize::Wide, TileSize::Wide, TileSize::Tall, TileSize::Tall };
    const TileGrid home = TileGrid::Of({ .home = true, .bare = true, .own = true, .sizes = all });
    CHECK(home.rows == 4 && !home.more && home.top == 16.0f && home.tileWidth == 220.0f &&
          TileGrid::Span(home.tileHeight, 4) == home.height);
    const TileGrid changed = TileGrid::Of({ .home = true, .own = true, .low = true, .sizes = all });
    CHECK(changed.more && changed.top == 84.0f && changed.tileHeight == home.tileHeight);
    CHECK(TileGrid::Span(100.0f, 3) == 324.0f && TileGrid::Of({}).rows == 0);
}

// Home as the panel fills it, and what somebody puts on a page.
void TestHomePage()
{
    using Kind = MenuPage::Kind;
    using Ids = std::vector<std::string>;
    HomeSetup all = Sample();
    all.power = "sensor.watts";
    all.vacuum = "vacuum.a";
    all.camera = "camera.door";
    all.todo = "todo.shopping";
    all.scenes = { { .name = "Night", .entity = "scene.night" } };
    const auto places = [](const MenuPage& page)
    {
        int count = 0;
        for (const Cell& cell : Pack(
                 [&page]
                 {
                     std::vector<TileSize> sizes;
                     std::ranges::transform(OnPage(page), std::back_inserter(sizes), &Spot::size);
                     return sizes;
                 }(),
                 4))
        {
            count += cell.row + cell.tall <= 4 ? cell.wide * cell.tall : 100;
        }
        return count;
    };
    const MenuPage filled = HomePage(all, { .kind = Kind::Home });
    CHECK(filled.devices ==
          Ids{ "camera.door", "clock.now", "media_player.tv", "todo.shopping", "scenes.all", "light.a", "climate.k" });
    CHECK(SizeOn(filled, "camera.door") == TileSize::Big && SizeOn(filled, "clock.now") == TileSize::Wide &&
          SizeOn(filled, "climate.k") == TileSize::Tall);
    CHECK(places(filled) == 16);
    // A home with less has more lights and blinds in the places left
    HomeSetup bare = all;
    bare.camera = bare.media = bare.todo = {};
    bare.scenes.clear();
    CHECK(HomePage(bare, { .kind = Kind::Home }).devices.size() > 3 &&
          places(HomePage(bare, { .kind = Kind::Home })) <= 16);
    CHECK(HomePage(HomeSetup{}, { .kind = Kind::Home }).devices == Ids{ "clock.now" });
    // One somebody arranged is as it was, and so is any other
    const MenuPage mine{ .kind = Kind::Home, .devices = { "light.b" } };
    CHECK(HomePage(all, mine) == mine && HomePage(all, { .kind = Kind::Rooms }).devices.empty());
    // It comes back as it was kept, and what is no device is not asked about
    HomeSetup kept = all;
    kept.menu = { filled, { .kind = Kind::Rooms } };
    CHECK(FromJson(JsonView::Parse(ToJson(kept))) == kept);
    CHECK(std::ranges::none_of(kept.Entities(), IsOurs) && std::ranges::contains(kept.Entities(), "todo.shopping"));

    // On any page but the rooms', which follow the home
    HomeSetup setup = all;
    setup.menu = { { .kind = Kind::Rooms }, { .kind = Kind::Lights }, { .kind = Kind::Own, .name = "Mine" } };
    PutOn(setup, 0, "light.x");
    CHECK(setup.menu[0].devices.empty() && setup.menu[0].kind == Kind::Rooms &&
          DevicesOn(setup, setup.menu[0]).empty());
    PutOn(setup, 2, "media_player.tv");
    PutOn(setup, 2, "media_player.tv");
    PutOn(setup, 2, "light.a");
    CHECK(setup.menu[2].devices == Ids{ "media_player.tv", "light.a" });
    CHECK(SizeOn(setup.menu[2], "media_player.tv") == TileSize::Wide && setup.menu[2].sizes.size() == 1);
    TakeOff(setup, 2, "media_player.tv");
    CHECK(setup.menu[2].devices == Ids{ "light.a" } && setup.menu[2].sizes.empty());
    // One of a kind is somebody's own from then on
    const Ids lights = DevicesOn(setup, setup.menu[1]);
    PutOn(setup, 1, "camera.door");
    CHECK(!lights.empty() && setup.menu[1].kind == Kind::Own && setup.menu[1].devices.size() == lights.size() + 1);

    // Its tile, and a bell's, which tells when it rang
    const Home::Entities home{ { "energy.today", Entity{ .state = "21.9", .unit = "kWh", .cls = "energy" } },
                               { "event.bell", Entity{ .state = "2026-12-23T10:00:00+00:00" } } };
    const auto thing = [&](std::string id, std::optional<double> at = {})
    { return ThingOf(Spot{ .ids = { std::move(id) } }, home, at); };
    CHECK(thing("energy.today").name == "Energy today" && thing("energy.today").says.contains("21.9"));
    CHECK(KindIcon("energy.today", "energy") == "bolt");
    const HomeList list("E\tenergy.today\tEnergy today\t\tenergy\t");
    CHECK(list.Find("energy.today") && GroupOf(*list.Find("energy.today")) == Group::Energy);
    CHECK(list.Pick(Use::Tile, {}).size() == 1);
    const double rang = *ReadTime("2026-12-23T10:00:00+00:00");
    CHECK(thing("event.bell", rang + 5.0).on && !thing("event.bell", rang + 7200.0).on);
}

// What a blind or a door is drawn as, and how far open.
void TestOpenings()
{
    using Kind = Opening::Kind;
    Entities e;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "cover.a":{"s":"open","a":{"device_class":"curtain","current_position":60}},
        "cover.b":{"s":"closing","a":{"device_class":"garage"}},
        "cover.c":{"s":"open","a":{"device_class":"blind","current_position":40,"current_tilt_position":30}},
        "cover.d":{"s":"opening","a":{"device_class":"shutter","current_position":20}},
        "cover.e":{"s":"open","a":{"device_class":"damper"}},
        "cover.f":{"s":"closed","a":{}},
        "binary_sensor.door":{"s":"on","a":{"device_class":"door"}},
        "binary_sensor.window":{"s":"off","a":{"device_class":"window"}},
        "binary_sensor.motion":{"s":"on","a":{"device_class":"motion"}}}})"),
               e);
    const auto of = [&e](const std::string& id) { return DetailsOf({ .ids = { id } }, e).opening; };
    CHECK(of("cover.a") == Opening{ .kind = Kind::Curtain, .open = 60.0f });
    // One that can't say how far it is goes there by itself
    CHECK(of("cover.b") == Opening{ .kind = Kind::Garage, .open = 0.0f, .travels = true });
    CHECK(of("cover.c") == Opening{ .kind = Kind::Slats, .open = 40.0f, .slats = 30.0f });
    CHECK(of("cover.d") == Opening{ .kind = Kind::Shutter, .open = 20.0f });
    CHECK(!of("cover.e") && of("cover.f") == Opening{ .kind = Kind::Roller, .open = 0.0f });
    CHECK(of("binary_sensor.door") == Opening{ .kind = Kind::Door, .open = 100.0f });
    CHECK(of("binary_sensor.window") == Opening{ .kind = Kind::Window, .open = 0.0f });
    CHECK(!of("binary_sensor.motion"));
    CHECK(DetailsOf({ .ids = { "binary_sensor.door" } }, e).value.empty());

    // Each drawing changes as it opens, a small one too
    for (int kind = 0; kind <= static_cast<int>(Kind::Awning); ++kind)
    {
        for (const int tall : { kOpeningTall, 100 })
        {
            Frame around;
            around.Resize(kOpeningWide, tall);
            PaintAround(around.All(), static_cast<Kind>(kind), false);
            Frame closed = around;
            Frame open = around;
            PaintOpening(closed.All(), static_cast<Kind>(kind), 0.0f, 0.0f, false);
            PaintOpening(open.All(), static_cast<Kind>(kind), 1.0f, 1.0f, false);
            CHECK(closed.pixels != around.pixels && closed.pixels != open.pixels);

            // Where it goes shines through: a third of it, all, or nothing
            Frame through = closed;
            ShineThrough(through.All(), open.All(), 0.0f);
            CHECK(through.pixels == closed.pixels);
            ShineThrough(through.All(), open.All(), 0.36f);
            CHECK(through.pixels != closed.pixels && through.pixels != open.pixels);
            ShineThrough(through.All(), open.All(), 1.0f);
            CHECK(through.pixels == open.pixels);

            // What it says about where it draws is so, all the way
            const Region moves = MovesIn(kOpeningWide, tall, static_cast<Kind>(kind));
            int outside = 0;
            for (int step = 0; step <= 20; ++step)
            {
                Frame now = around;
                PaintOpening(now.All(), static_cast<Kind>(kind), static_cast<float>(step) / 20.0f, 0.5f, false);
                for (int y = 0; y < tall; ++y)
                {
                    for (int x = 0; x < kOpeningWide; ++x)
                    {
                        const size_t at = static_cast<size_t>(y) * kOpeningWide + x;
                        const bool inside = x >= moves.x0 && x < moves.x1 && y >= moves.y0 && y < moves.y1;
                        outside += !inside && now.pixels[at] != around.pixels[at];
                    }
                }
            }
            CHECK(outside == 0 && moves.Wide() % 2 == 0 && moves.Tall() % 2 == 0 && moves.Wide() > 0);
        }
    }
}

void TestShineThrough()
{
    // Halfway between black and white, and between two colours
    std::array<uint16_t, 3> under{ 0x0000, 0xF800, 0x1234 };
    std::array<uint16_t, 3> from{ 0xFFFF, 0x001F, 0x1234 };
    const Region part{ 0, 0, 3, 1 };
    ShineThrough({ under.data(), 3, 1, part }, { from.data(), 3, 1, part }, 0.5f);
    CHECK(under[0] == 0x7BEF && under[1] == 0x780F && under[2] == 0x1234);
}

void TestPainter()
{
    Frame frame;
    frame.Resize(8, 4);
    Painter on(frame.All());
    const Rgb white{ 255, 255, 255 };
    constexpr uint16_t kAll = 0xFFFF;
    on.Box(1.0f, 1.0f, 3.5f, 3.0f, white);
    const auto at = [&frame](int x, int y) { return frame.pixels[static_cast<size_t>(y) * 8 + x]; };
    CHECK(at(1, 1) == kAll && at(2, 2) == kAll && at(0, 1) == 0 && at(1, 0) == 0 && at(1, 3) == 0);
    // Half a pixel is half as bright
    CHECK((at(3, 1) >> 11) == 15 && ((at(3, 1) >> 5) & 63) == 31 && (at(3, 1) & 31) == 15 && at(4, 1) == 0);
    on.Clip(5.0f, 0.0f, 6.0f, 4.0f);
    on.Box(-100.0f, -100.0f, 100.0f, 100.0f, white);
    CHECK(at(5, 0) == kAll && at(5, 3) == kAll && at(6, 0) == 0 && at(4, 2) == 0);
    on.ClipNone();
    // Nothing, and not a crash
    on.Box(3.0f, 3.0f, 2.0f, 2.0f, white);
    on.Disc(-50.0f, -50.0f, 4.0f, white);
    CHECK(at(7, 3) == 0);

    // A part of a picture gets what the whole would have there
    Frame whole;
    whole.Resize(40, 30);
    const Region some{ 7, 5, 31, 22 };
    std::vector<uint16_t> pixels(static_cast<size_t>(some.Wide()) * some.Tall());
    const Canvas part{ pixels.data(), 40, 30, some };
    for (const Canvas& canvas : { whole.All(), part })
    {
        Painter draw(canvas, 1.5f, 2.0f, 1.0f);
        draw.Box(1.0f, 1.0f, 18.3f, 14.2f, Ink({ 200, 40, 90 }, { 10, 90, 220 }), 3.0f);
        draw.Disc(15.0f, 9.0f, 6.0f, Ink({ 250, 240, 60 }, 0.5f));
        draw.Line({ 0.0f, 0.0f }, { 22.0f, 17.0f }, 1.3f, Rgb{ 30, 250, 130 });
    }
    int other = 0;
    for (int y = some.y0; y < some.y1; ++y)
    {
        for (int x = some.x0; x < some.x1; ++x)
        {
            other += part.Row(y)[x] != whole.All().Row(y)[x];
        }
    }
    CHECK(other == 0 && whole.pixels[0] == 0);
}

// What the inspector has for each kind of device: only what it can do.
void TestDetails()
{
    Entities e;
    ApplyEvent(JsonView::Parse(R"({"a":{
        "light.a":{"s":"on","a":{"brightness":102,"color_temp_kelvin":2700,"supported_color_modes":["color_temp"]}},
        "light.b":{"s":"off","a":{"supported_color_modes":["brightness"]}},
        "light.c":{"s":"on","a":{"supported_color_modes":["onoff"]}},
        "climate.a":{"s":"heat","a":{"temperature":20,"min_temp":5,"max_temp":30,"hvac_modes":["off","heat","cool"],"hvac_action":"heating"}},
        "climate.b":{"s":"heat_cool","a":{"temperature":null,"target_temp_low":19,"target_temp_high":24,"hvac_modes":["heat_cool"]}},
        "cover.a":{"s":"open","a":{"current_position":60,"current_tilt_position":30,"supported_features":143}},
        "cover.b":{"s":"closed","a":{"supported_features":3}},
        "fan.a":{"s":"on","a":{"percentage":66,"supported_features":1}},
        "fan.b":{"s":"on","a":{"supported_features":0}},
        "switch.a":{"s":"off","a":{}},
        "lock.a":{"s":"locked","a":{}},
        "vacuum.a":{"s":"cleaning","a":{"battery_level":80,"supported_features":12316}},
        "media_player.a":{"s":"playing","a":{"media_title":"Song","media_artist":"Band","volume_level":0.35,"supported_features":53}},
        "sensor.a":{"s":"21.4","a":{"unit_of_measurement":"W"}},
        "scene.a":{"s":"unknown","a":{}},
        "camera.a":{"s":"idle","a":{}}
    }})"),
               e);
    const auto of = [&](std::vector<std::string> ids) { return DetailsOf({ .ids = std::move(ids) }, e); };
    const Details lamp = of({ "light.a" });
    CHECK(lamp.known && lamp.on && lamp.switches && lamp.bars.size() == 1 && lamp.bars[0].says == "40%" &&
          lamp.tone == 0);
    CHECK(lamp.acts.empty() && !lamp.heat);
    CHECK(of({ "light.b" }).bars[0].says == "Off" && !of({ "light.b" }).tone);
    CHECK(of({ "light.c" }).bars.empty() && of({ "light.c" }).switches);
    CHECK(of({ "light.b", "light.a" }).on && of({ "light.b", "light.a" }).tone == 0);

    const Details warm = of({ "climate.a" });
    CHECK(warm.heat && Near(warm.heat->target, 20.0f) && warm.heat->least == 5.0f && warm.heat->air == Air::Heating);
    CHECK(warm.switches && warm.choice && warm.choice->options == std::vector<std::string>({ "heat", "cool" }) &&
          warm.choice->names == std::vector<std::string>({ "Heat", "Cool" }) && warm.choice->picked == 0 &&
          warm.bars.empty());
    CHECK(ThingOf("climate.a", e, {}).says == "Heating to 20.0°" && ThingOf("climate.b", e, {}).says == "19 - 24°");
    const Details range = of({ "climate.b" });
    CHECK(!range.heat->target && range.value == "19 - 24°" && !range.switches && !range.choice);

    const Details blind = of({ "cover.a" });
    CHECK(blind.acts == std::vector<Act>({ Act::Open, Act::Stop, Act::Close }) && blind.bars.size() == 2);
    CHECK(blind.bars[0].level == Level::Open && blind.bars[0].value == 60.0f && blind.bars[1].says == "30%");
    CHECK(of({ "cover.b" }).acts == std::vector<Act>({ Act::Open, Act::Close }) && of({ "cover.b" }).bars.empty());

    CHECK(of({ "fan.a" }).bars[0].level == Level::Speed && of({ "fan.a" }).bars[0].value == 66.0f);
    CHECK(of({ "fan.b" }).bars.empty() && of({ "fan.b" }).switches && of({ "switch.a" }).switches);
    CHECK(of({ "lock.a" }).acts == std::vector<Act>{ Act::Unlock } &&
          of({ "scene.a" }).acts == std::vector<Act>{ Act::Run });
    CHECK(of({ "vacuum.a" }).acts == std::vector<Act>({ Act::Rest, Act::GoHome }) && of({ "vacuum.a" }).value == "80%");
    const Details song = of({ "media_player.a" });
    CHECK(song.acts == std::vector<Act>({ Act::Back, Act::Pause, Act::Next }) && song.bars[0].says == "35%");
    CHECK(song.value == "Song" && song.under == "Band");
    CHECK(of({ "sensor.a" }).value == "21.4 W" && of({ "camera.a" }).camera && !of({ "switch.none" }).known);

    CHECK(SetSpeed("fan.a", 40).data == "\"percentage\":40" && SetSpeed("fan.a", 0).service == "turn_off");
    CHECK(SetVolume("media_player.a", 35).data == "\"volume_level\":0.35");
    CHECK(SetTilt("cover.a", 50).data == "\"tilt_position\":50");

    const auto tile = [&](Spot spot) { return ThingOf(spot, e, std::nullopt); };
    const ThingState all = tile({ .ids = { "light.a", "light.b" }, .name = "All lights" });
    CHECK(all.name == "All lights" && all.on && all.says == "40%" && all.taps);
    CHECK(tile({ .ids = { "switch.a" }, .room = "Attic", .tellsRoom = true }).says == "Off · Attic");
}

std::string Bytes(std::string_view hex)
{
    std::string out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2)
    {
        out.push_back(static_cast<char>(std::stoi(std::string(hex.substr(i, 2)), nullptr, 16)));
    }
    return out;
}

// Pictures from the network: red on the left, blue on the right, 16 by 8.
void TestPhoto()
{
    const std::string png =
        Bytes("89504e470d0a1a0a0000000d49484452000000100000000808020000007f14e8c00000001a49444154789c63fccf801d"
              "3032609761622011308d6a60200c000070020f433e7f1c0000000049454e44ae426082");
    const std::string jpeg =
        Bytes("ffd8ffe000104a46494600010100000100010000ffdb0043000302020302020303030304030304050805050404050a07"
              "0706080c0a0c0c0b0a0b0b0d0e12100d0e110e0b0b1016101113141515150c0f171816141812141514ffdb0043010304"
              "0405040509050509140d0b0d141414141414141414141414141414141414141414141414141414141414141414141414"
              "1414141414141414141414141414ffc00011080008001003011100021101031101ffc400150001010000000000000000"
              "0000000000000708ffc40014100100000000000000000000000000000000ffc400150101010000000000000000000000"
              "0000000907ffc40014110100000000000000000000000000000000ffda000c03010002110311003f009d10c2a60238c1"
              "d1ffd9");
    for (const std::string& file : { png, jpeg })
    {
        const Photo photo = ReadPhoto(file);
        CHECK(photo && photo.width == 16 && photo.height == 8);
        const auto red = [](uint16_t p) { return (p >> 11) > 28 && (p & 31) < 3; };
        const auto blue = [](uint16_t p) { return (p >> 11) < 3 && (p & 31) > 28; };
        // Smaller, larger, and of another shape: the middle of it
        for (const auto& [w, h] : { std::pair(4, 2), std::pair(40, 20), std::pair(6, 6), std::pair(20, 2) })
        {
            const std::vector<uint16_t> out = Fill(photo, w, h);
            CHECK(out.size() == static_cast<size_t>(w * h) && red(out.front()) && blue(out.back()));
        }
    }
    // Cut short, or no picture at all
    CHECK(!ReadPhoto(std::string_view(png).substr(0, 30)) && !ReadPhoto("") && !ReadPhoto("<html>no</html>"));
    CHECK(Fill(Photo{}, 4, 4).empty());

    std::vector<uint16_t> white(4 * 10, 0xFFFF);
    Shade(white, 4, 10, 5);
    CHECK(white[4 * 4] == 0xFFFF && white[4 * 5] < 0xFFFF && (white.back() >> 11) < (white[4 * 5] >> 11));
    Shade(white, 4, 10, 50);

    CHECK(Rounded(0, 0, 50, 30, 12.0f) == 0.0f && Rounded(49, 29, 50, 30, 12.0f) == 0.0f);
    CHECK(Rounded(25, 0, 50, 30, 12.0f) == 1.0f && Rounded(0, 15, 50, 30, 12.0f) == 1.0f);
}

// A photo for the wall: red and green over blue and white, 64 by 48, with the
// marks some cameras put in between so that a broken part ends there.
void TestWallPhoto()
{
    const std::string jpeg =
        Bytes("ffd8ffe000104a46494600010100000100010000ffdb0043000d090a0b0a080d0b0a0b0e0e0d0f13201513121213271c"
              "1e17202e2931302e292d2c333a4a3e333646372c2d405741464c4e525352323e5a615a50604a51524fffdb0043010e0e"
              "0e131113261515264f352d354f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f4f"
              "4f4f4f4f4f4f4f4f4f4f4f4f4f4fffc00011080030004003012200021101031101ffc400190001000301010000000000"
              "000000000000000506070408ffc40014100100000000000000000000000000000000ffc4001901000301010100000000"
              "00000000000000000507040608ffc4001c110100010501010000000000000000000000631516a1a2e162e2ffdd000400"
              "03ffda000c03010002110311003f00af804ca48000b70050f3cbffd0ee01c7b82544410a45a736bf4addcd16dc4e8820"
              "5a736bf42e68b6e3ffd1ee1a004f49f78e9050e4c759f8d00149f78e8a1c98ebce802c266fffd2a100a4b1bd16026cd8"
              "0003ffd9");
    // The note a camera leaves on how it was held, first in either byte order
    const auto held = [&jpeg](int turn, bool small)
    {
        std::string note = small ? Bytes("ffe1002245786966000049492a00080000000100120103000100000000000000000000")
                                 : Bytes("ffe10022457869660000"
                                         "4d4d002a00000008000101120003000000010000000000000000");
        note.resize(36);
        note[small ? 28 : 29] = static_cast<char>(turn);
        return jpeg.substr(0, 2) + note + jpeg.substr(2);
    };
    const std::atomic<bool> stop{ false };
    const auto colour = [](uint16_t p)
    {
        const bool r = (p >> 11) > 24;
        const bool g = ((p >> 5) & 63) > 48;
        const bool b = (p & 31) > 24;
        return r && g && b ? 'w' : r ? 'r' : g ? 'g' : b ? 'b' : '?';
    };
    // Its corners, from the top left one round with the clock
    const auto corners = [&](const std::string& file, int width, int height) -> std::string
    {
        const std::optional<PhotoShape> shape = ShapeOf(file);
        if (!shape)
        {
            return "none";
        }
        std::vector<uint16_t> out(static_cast<size_t>(width) * height);
        if (!DrawPhoto(file, *shape, { width, height }, out.data(), stop))
        {
            return "broken";
        }
        const size_t w = static_cast<size_t>(width);
        return { colour(out[0]), colour(out[w - 1]), colour(out.back()), colour(out[out.size() - w]) };
    };
    // As large as it is, each way of making it smaller, and a bit larger
    for (const int part : { 1, 2, 4, 8 })
    {
        CHECK(corners(jpeg, 64 / part, 48 / part) == "rgwb");
    }
    CHECK(corners(jpeg, 80, 60) == "rgwb" && corners(jpeg, 21, 17) == "rgwb" && corners(jpeg, 60, 20) == "rgwb");
    // All the ways a camera can be held
    constexpr std::array<std::string_view, 8> kTurned{ "rgwb", "grbw", "wbrg", "bwgr", "rbwg", "brgw", "wgrb", "gwbr" };
    for (int turn = 1; turn <= 8; ++turn)
    {
        for (const bool small : { true, false })
        {
            const std::string file = held(turn, small);
            const std::optional<PhotoShape> shape = ShapeOf(file);
            CHECK(shape && shape->turn == turn && shape->width == (turn > 4 ? 48 : 64));
            CHECK(corners(file, turn > 4 ? 24 : 32, turn > 4 ? 32 : 24) == kTurned[static_cast<size_t>(turn - 1)]);
        }
    }
    // Cut short, no picture, and nobody waits for it
    CHECK(corners("<html>no</html>", 8, 8) == "none" && corners(jpeg.substr(0, 300), 32, 24) != "rgwb");
    const std::atomic<bool> stopped{ true };
    std::vector<uint16_t> out(64 * 48);
    CHECK(!DrawPhoto(jpeg, *ShapeOf(jpeg), { 64, 48 }, out.data(), stopped));

    // A wide one fills the wall, an upright one shows whole, a small one stays
    const auto size = [](int width, int height)
    {
        const WallSize s = OnWall({ .width = width, .height = height }, 1024, 600);
        return std::pair(s.width, s.height);
    };
    CHECK(size(4032, 3024) == std::pair(1024, 600) && size(4000, 2000) == std::pair(1024, 600));
    CHECK(size(3024, 4032) == std::pair(450, 600) && size(2000, 2000) == std::pair(600, 600));
    CHECK(size(400, 300) == std::pair(500, 375) && size(9000, 100) == std::pair(1024, 125));
}

void TestMediaFolder()
{
    const std::string text = MediaMessage(4, { .id = "media-source://media_source/local/A \"b\"" });
    const JsonView ask = JsonView::Parse(text);
    CHECK(ask["type"].Text() == "media_source/browse_media" && ask["id"].Number() == 4.0 &&
          ask["media_content_id"].Text() == "media-source://media_source/local/A \"b\"");
    CHECK(JsonView::Parse(MediaMessage(5, { .id = "x", .where = true }))["type"].Text() ==
          "media_source/resolve_media");

    const MediaAnswer list = ReadMedia(JsonView::Parse(R"({"title":"My media","children":[
        {"title":"Radio Browser","media_class":"app","media_content_type":"","media_content_id":"media-source://radio_browser","can_expand":true},
        {"title":"doorbell","media_class":"directory","media_content_type":"","media_content_id":"m/local/doorbell","can_expand":true},
        {"title":"Fotos","media_class":"directory","media_content_type":"","media_content_id":"m/local/Fotos","can_expand":true},
        {"title":"a.jpg","media_class":"image","media_content_type":"image/jpeg","media_content_id":"m/local/a.jpg","can_expand":false},
        {"title":"b.heic","media_class":"image","media_content_type":"image/heic","media_content_id":"m/local/b.heic","can_expand":false},
        {"title":"c","media_class":"image","media_content_type":"","media_content_id":"m/local/c","can_expand":false},
        {"title":"song.mp3","media_class":"music","media_content_type":"audio/mpeg","media_content_id":"m/local/song.mp3","can_expand":false}]})"));
    CHECK(list.title == "My media" && list.items.size() == 5);
    CHECK(list.items[0].opens && !list.items[0].photo && list.items[2].photo && list.items[3].strange &&
          !list.items[3].photo && list.items[4].photo);
    const std::vector<MediaItem> file{ { .id = "x", .title = "Photos", .photo = true } };
    const MediaItem* folder = PhotoFolder(list.items);
    CHECK(folder && folder->title == "Fotos" && !PhotoFolder(file));
    CHECK(ReadMedia(JsonView::Parse(R"({"url":"/media/local/a.jpg?authSig=x","mime_type":"image/jpeg"})")).url ==
          "/media/local/a.jpg?authSig=x");

    // The key goes to Home Assistant, and to nobody else
    const std::string server = "http://192.168.1.5:8123";
    const std::optional<HttpPlace> own = PlaceOf("/media/local/my day.jpg?authSig=x", server, "key");
    CHECK(own && own->host == "192.168.1.5" && own->port == 8123 && !own->secure && own->bearer == "key" &&
          own->path == "/media/local/my%20day.jpg?authSig=x");
    const std::optional<HttpPlace> whole = PlaceOf("http://192.168.1.5:8123/api/x.jpg", server, "key");
    CHECK(whole && whole->bearer == "key" && whole->path == "/api/x.jpg");
    const std::optional<HttpPlace> other = PlaceOf("https://photos.example.com/x=h2160", server, "key");
    CHECK(other && other->secure && other->port == 443 && other->bearer.empty() && other->host == "photos.example.com");
    const std::optional<HttpPlace> port = PlaceOf("http://192.168.1.5:81/x.jpg", server, "key");
    CHECK(port && port->port == 81 && port->bearer.empty());
    for (const char* bad : { "", "x.jpg", "ftp://a/b", "https://a", "http://192.168.1.5:8123@evil.example/x",
                             "/a\r\nX: y", "http://a:99999/x", "http:///x" })
    {
        CHECK(!PlaceOf(bad, server, "key"));
    }
}

// A lock that wants a code, and what a camera and a cover are.
void TestCodes()
{
    CHECK(OnlyDigits("^\\d{4}$") && OnlyDigits("^[0-9]{4,6}$") && OnlyDigits("number") && OnlyDigits("^\\d+$"));
    CHECK(!OnlyDigits("^\\w{4}$") && !OnlyDigits(".*") && !OnlyDigits("text") && !OnlyDigits("^[A-Z0-9]+$"));
    Entities e;
    ApplyEvent(JsonView::Parse(R"({"a":{"lock.a":{"s":"locked","a":{"code_format":"^\\d{4}$"}},
        "media_player.a":{"s":"playing","a":{"entity_picture":"/api/media_player_proxy/media_player.a?cache=1"}}}})"),
               e);
    CHECK(e["lock.a"].codeFormat == "^\\d{4}$" && e["media_player.a"].picture.ends_with("cache=1"));
    ApplyEvent(
        JsonView::Parse(
            R"({"c":{"lock.a":{"-":{"a":["code_format"]}},"media_player.a":{"+":{"a":{"entity_picture":null}}}}})"),
        e);
    CHECK(e["lock.a"].codeFormat.empty() && e["media_player.a"].picture.empty());

    const HomeList list("deki\nA\thall\tHall\t\nE\tcamera.garden\tGarden\t\t\t\nE\tcamera.d\tFront door\thall\t\t");
    HomeSetup setup = Suggest(list);
    CHECK(setup.camera == "camera.d" && FromJson(JsonView::Parse(ToJson(setup))).camera == "camera.d");
    // It is in its room, and can be on a page
    // The one in no area is on the page of its kind
    CHECK((setup.Entities() == std::vector<std::string>{ "camera.d", "camera.garden" }));
    CHECK(list.Pick(Use::Tile, {}).size() == 2 && setup.rooms.size() == 1);
}

void TestPlainJpeg()
{
    // A marker and its length, the length counting itself
    const auto part = [](uint8_t marker, size_t size)
    {
        std::string out = { '\xFF', static_cast<char>(marker), static_cast<char>((size + 2) >> 8),
                            static_cast<char>((size + 2) & 0xFF) };
        return out + std::string(size, '\0');
    };
    const std::string start = "\xFF\xD8";
    CHECK(PlainJpeg(start + part(0xE0, 14) + part(0xDB, 65) + part(0xC0, 15) + part(0xDA, 10)));
    // Progressive, as Home Assistant's demo camera has them
    CHECK(!PlainJpeg(start + part(0xE1, 22) + part(0xDB, 130) + part(0xC2, 15) + part(0xDA, 6)));
    // A Huffman table before the frame is not a frame
    CHECK(PlainJpeg(start + part(0xC4, 26) + part(0xC0, 15)));
    CHECK(!PlainJpeg("\x89PNG\r\n") && !PlainJpeg(start + part(0xDA, 6)) && !PlainJpeg(start));
}

void TestMjpeg()
{
    // As Home Assistant sends one camera's stills, each with its length
    MjpegReader reader("multipart/x-mixed-replace;boundary=frameboundary");
    CHECK(!reader.Broken() && !reader.Newest());
    const auto part = [](std::string_view data, bool length)
    {
        std::string out = "--frameboundary\r\nContent-Type: image/jpeg\r\n";
        if (length)
        {
            out += "Content-Length: " + std::to_string(data.size()) + "\r\n";
        }
        return out + "\r\n" + std::string(data) + "\r\n";
    };
    const std::string one = part("ONE--frame", true);
    reader.Add(one.substr(0, 40));
    CHECK(!reader.Newest());
    reader.Add(one.substr(40));
    CHECK(reader.Newest() == "ONE--frame" && !reader.Newest());
    // Two at once: only the newest
    reader.Add(part("TWO", true) + part("THREE", true));
    CHECK(reader.Newest() == "THREE");
    // A camera that says no length: it ends where the next starts
    MjpegReader other("multipart/x-mixed-replace; boundary=\"--myboundary\"");
    other.Add("--myboundary\r\nContent-Type: image/jpeg\r\n\r\nA\r\n");
    CHECK(!other.Newest());
    other.Add("--myboundary\r\n");
    CHECK(other.Newest() == "A");
    // Not a moving picture
    CHECK(MjpegReader("image/jpeg").Broken() && MjpegReader("multipart/mixed").Broken());
}

// Home Assistant is gone without a word: a cable is out, or the Wi-Fi.
void TestSilence()
{
    HomeLink link;
    FakeHome home(18123);
    link.Start(Sample());
    link.SetNetwork(true);
    CHECK(Wait([&] { return link.State() == LinkState::Online; }));
    link.TakeDropped();
    std::this_thread::sleep_for(300ms);
    home.silent = true;
    std::this_thread::sleep_for(50ms);
    const auto from = std::chrono::steady_clock::now();
    CHECK(link.Call(LightsOn({ "light.a" }, 50, {})));
    // Somebody waits for it: that is known sooner than with nobody there, and
    // said, as it was not done
    CHECK(Wait([&] { return link.State() == LinkState::Unreachable; }, 9000ms));
    CHECK(std::chrono::steady_clock::now() - from > 5s);
    CHECK(link.TakeDropped());
    CHECK(!link.Call(LightsOn({ "light.a" }, 50, {})) && link.TakeDropped());
    home.silent = false;
    CHECK(Wait([&] { return link.State() == LinkState::Online; }, 15000ms));
    std::this_thread::sleep_for(500ms);
    // Nothing of that is done now that it is back
    CHECK(home.calls == 0);
    // It is asked, answers, and is not taken for gone
    CHECK(link.Call(LightsOn({ "light.a" }, 50, {})));
    std::this_thread::sleep_for(3s);
    CHECK(home.calls == 1 && link.State() == LinkState::Online && !link.TakeDropped());
}

void TestGlides()
{
    // A blind that Home Assistant reports every second, ten percent at a time:
    // the panel counts every percent, and is there when the next report comes
    Home::Glides glides;
    Home::Entities shown;
    Home::Entity blind;
    blind.state = "open";
    blind.position = 70.0f;
    shown["cover.a"] = blind;
    Home::Entity real = blind;
    real.state = "closing";
    real.position = 60.0f;
    shown["cover.a"] = glides.Take("cover.a", shown["cover.a"], real);
    CHECK(shown["cover.a"].state == "closing");
    CHECK(Near(shown["cover.a"].position, 70.0f));
    std::vector<int> seen;
    const auto run = [&](int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            if (glides.Update(0.02f, shown))
            {
                seen.push_back(static_cast<int>(std::lround(*shown["cover.a"].position)));
            }
        }
    };
    run(50);
    CHECK(seen.size() == 10);
    CHECK(!seen.empty() && seen.front() == 69 && seen.back() == 60);
    run(2);
    CHECK(Near(shown["cover.a"].position, 60.0f));
    // The next one, about a second later: as fast again
    real.position = 50.0f;
    shown["cover.a"] = glides.Take("cover.a", shown["cover.a"], real);
    seen.clear();
    run(26);
    CHECK(seen.size() == 5);
    CHECK(*shown["cover.a"].position < 56.0f && *shown["cover.a"].position > 54.0f);
    // Stopped halfway, at what Home Assistant says and nothing else
    real.state = "open";
    real.position = 53.0f;
    shown["cover.a"] = glides.Take("cover.a", shown["cover.a"], real);
    run(100);
    CHECK(shown["cover.a"] == real);
    CHECK(!glides.Moving());
    // And back the other way
    real.state = "opening";
    real.position = 63.0f;
    shown["cover.a"] = glides.Take("cover.a", shown["cover.a"], real);
    seen.clear();
    run(150);
    CHECK(seen.size() == 10);
    CHECK(!seen.empty() && seen.front() == 54 && seen.back() == 63);

    // One that only says where it is once it is there: the whole way in a second
    Home::Glides late;
    Home::Entities blinds;
    Home::Entity closed;
    closed.state = "closed";
    closed.position = 0.0f;
    blinds["cover.b"] = closed;
    Home::Entity open;
    open.state = "open";
    open.position = 100.0f;
    blinds["cover.b"] = late.Take("cover.b", blinds["cover.b"], open);
    CHECK(Near(blinds["cover.b"].position, 0.0f));
    int steps = 0;
    for (int i = 0; i < 40; ++i)
    {
        steps += late.Update(0.02f, blinds) ? 1 : 0;
    }
    CHECK(steps >= 30);
    CHECK(*blinds["cover.b"].position > 50.0f && *blinds["cover.b"].position < 100.0f);
    for (int i = 0; i < 20; ++i)
    {
        late.Update(0.02f, blinds);
    }
    CHECK(blinds["cover.b"] == open);

    // A lamp: its brightness glides while it is on, turning it on is at once,
    // and its colour never waits
    Home::Glides lamps;
    Home::Entity off;
    off.state = "off";
    Home::Entity on;
    on.state = "on";
    on.brightness = 51.0f;
    CHECK(lamps.Take("light.a", off, on) == on);
    Home::Entity brighter = on;
    brighter.brightness = 204.0f;
    brighter.hue = 30.0f;
    const Home::Entity first = lamps.Take("light.a", on, brighter);
    CHECK(Near(first.brightness, 51.0f));
    CHECK(Near(first.hue, 30.0f));
    CHECK(lamps.Real("light.a") && *lamps.Real("light.a") == brighter);
    // Less than a percent is not a way
    Home::Entity same = on;
    same.brightness = 52.0f;
    Home::Glides still;
    CHECK(still.Take("light.b", on, same) == same);
    CHECK(!still.Moving());
    // A finger on it: the glide is over
    lamps.Drop("light.a");
    CHECK(!lamps.Moving() && !lamps.Real("light.a"));
    // One that stopped answering is shown as it is
    Home::Entity gone;
    gone.state = "unavailable";
    CHECK(lamps.Take("light.a", on, gone) == gone);
}

void TestTravels()
{
    // A blind that says where it is only once it stops: the panel goes there
    // with it, and the end is not shown before Home Assistant said so
    const std::string id = "cover.a";
    Home::Travels travels;
    Home::Entities shown;
    Home::Entity open;
    open.state = "open";
    open.position = 100.0f;
    shown[id] = open;
    const auto run = [&](Home::Travels& with, float seconds)
    {
        int steps = 0;
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 50.0f)); ++i)
        {
            steps += with.Update(0.02f, shown) ? 1 : 0;
        }
        return steps;
    };
    travels.Load("cover.a 0 100\nbroken\ncover.live tells\ncover.b 99999 x\n");
    travels.Start(id, shown[id], open, 0.0f);
    CHECK(shown[id].state == "closing");
    CHECK(travels.Goal(id) == 0.0f);
    CHECK(run(travels, 5.0f) == 50);
    CHECK(*shown[id].position > 49.0f && *shown[id].position < 51.0f);
    // Home Assistant repeats where it was: that changes nothing
    CHECK(travels.Take(id, open));
    run(travels, 7.0f);
    CHECK(Near(shown[id].position, 1.0f));
    CHECK(travels.Late().empty());
    // There, after 12 seconds instead of 10: that is learned
    Home::Entity closed;
    closed.state = "closed";
    closed.position = 0.0f;
    CHECK(!travels.Take(id, closed));
    CHECK(!travels.Real(id) && !travels.Goal(id));
    const std::optional<std::string> learned = travels.Learned();
    CHECK(learned && learned->contains("cover.a 0 120\n") && learned->contains("cover.live tells\n"));
    CHECK(learned && !learned->contains("cover.b") && !learned->contains("broken"));
    CHECK(!travels.Learned());

    // Stopped halfway: it waits there, and nothing is learned from it
    shown[id] = closed;
    travels.Start(id, shown[id], closed, 100.0f);
    run(travels, 6.0f);
    travels.Stop(id, shown[id]);
    CHECK(shown[id].state == "open");
    CHECK(!travels.Goal(id));
    CHECK(run(travels, 1.0f) == 0);
    Home::Entity half = open;
    half.position = 47.0f;
    CHECK(!travels.Take(id, half));
    CHECK(!travels.Learned());

    // It never came: back to what Home Assistant has
    shown[id] = closed;
    travels.Start(id, shown[id], closed, 100.0f);
    run(travels, 40.0f);
    const auto late = travels.Late();
    CHECK(late.size() == 1 && late.front().second == closed);
    CHECK(travels.Late().empty());
    // Not done at all
    travels.Start(id, shown[id], closed, 0.0f);
    CHECK(travels.Refused().size() == 1 && !travels.Real(id));

    // One that tells where it is on its way is not reckoned the next time
    Home::Travels other;
    shown[id] = closed;
    other.Start(id, shown[id], closed, 100.0f);
    Home::Entity going = open;
    going.state = "opening";
    going.position = 10.0f;
    CHECK(!other.Take(id, going));
    CHECK(other.Learned() == "cover.a tells\n");
    // Where it goes is known until it is there, or has halted elsewhere
    CHECK(other.Goal(id) == 100.0f);
    CHECK(run(other, 1.0f) == 0);
    going.position = 100.0f;
    going.state = "open";
    CHECK(!other.Take(id, going));
    CHECK(!other.Goal(id));
    shown[id] = closed;
    other.Start(id, shown[id], closed, 100.0f);
    CHECK(shown[id].state == "closed" && other.Goal(id) == 100.0f);
    CHECK(run(other, 1.0f) == 0);
    CHECK(!other.Take(id, closed));
    going.position = 20.0f;
    going.state = "opening";
    CHECK(!other.Take(id, going) && other.Goal(id) == 100.0f);
    going.position = 30.0f;
    going.state = "open";
    CHECK(!other.Take(id, going) && !other.Goal(id));
    CHECK(!other.Learned());
    // One that says where it is and not that it moves: it goes on for a while
    Home::Travels quiet;
    shown[id] = closed;
    quiet.Start(id, shown[id], closed, 100.0f);
    run(quiet, 3.0f);
    CHECK(!quiet.Take(id, going) && quiet.Goal(id) == 100.0f);
    run(quiet, 4.0f);
    CHECK(quiet.Late().empty());
    run(quiet, 2.0f);
    CHECK(quiet.Late().size() == 1 && !quiet.Goal(id) && !quiet.Learned());
    // Slower up than down: each way has its own time, and one that was only
    // seen going down goes up as fast at first
    Home::Travels two;
    two.Load("cover.a 0 80\n");
    shown[id] = closed;
    two.Start(id, shown[id], closed, 100.0f);
    run(two, 4.0f);
    CHECK(*shown[id].position > 49.0f && *shown[id].position < 51.0f);
    run(two, 12.0f);
    CHECK(!two.Take(id, open));
    CHECK(two.Learned() == "cover.a 160 80\n");
    shown[id] = open;
    two.Start(id, shown[id], open, 0.0f);
    run(two, 4.0f);
    CHECK(*shown[id].position > 49.0f && *shown[id].position < 51.0f);
    run(two, 4.1f);
    CHECK(!two.Take(id, closed));
    CHECK(!two.Learned());
    // Home Assistant's times win, and what only the panel knows goes there
    Home::Travels kept;
    kept.Load("cover.a 160 80\ncover.b 200 0\n");
    kept.Merge("cover.a 150 0\ncover.e tells\n");
    CHECK(kept.Learned() == "cover.a 150 80\ncover.b 200 0\ncover.e tells\n");
    CHECK(!kept.Learned());
    kept.Merge("cover.a 140 80\ncover.b 200 0\ncover.e tells\n");
    CHECK(!kept.Learned());
    kept.Merge("");
    CHECK(kept.Learned() == "cover.a 140 80\ncover.b 200 0\ncover.e tells\n");
    Home::Travels fresh;
    fresh.Merge("cover.a 140 80\n");
    CHECK(!fresh.Learned());
    const std::string note = Home::WriteNoteMessage(7, "cover.a 140 80\n");
    CHECK(Home::JsonView::Parse(note)["value"].Text() == "cover.a 140 80\n");
    CHECK(Home::JsonView::Parse(note)["key"].Text() == Home::JsonView::Parse(Home::ReadNoteMessage(8))["key"].Text());
    // One that never says where it is is not reckoned, nor one that is there
    Home::Entity simple;
    simple.state = "open";
    shown["cover.c"] = simple;
    other.Start("cover.c", shown["cover.c"], simple, 0.0f);
    CHECK(!other.Real("cover.c"));
    other.Start("cover.d", open, open, 100.0f);
    CHECK(!other.Real("cover.d") && open.state == "open");
}

void TestBlindsByHand()
{
    // The same through the devices of the panel: buttons and a finger
    const std::string id = "cover.a";
    HomeLink link;
    Home::LiveThings things;
    things.Start(link);
    HomeLink::News news;
    Home::Entity open;
    open.state = "open";
    open.position = 100.0f;
    open.features = 15.0f;
    news.entities[id] = open;
    things.Take(news);
    const auto run = [&](float seconds)
    {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 50.0f)); ++i)
        {
            things.Update(0.02f);
        }
    };
    things.Do(id, Home::Act::Close);
    run(6.5f);
    CHECK(things.Find(id)->state == "closing");
    CHECK(*things.Find(id)->position > 48.0f && *things.Find(id)->position < 52.0f);
    things.Do(id, Home::Act::Stop);
    news.entities[id].position = 44.0f;
    things.Take(news);
    run(3.0f);
    CHECK(*things.Find(id) == news.entities[id]);

    // The bar follows the finger; let go, it goes there from where it was
    things.SetLevel({ id }, Home::Level::Open, 60.0f);
    things.SetLevel({ id }, Home::Level::Open, 80.0f);
    run(0.5f);
    CHECK(Near(things.Find(id)->position, 80.0f) && !things.Goal(id));
    things.Settle(id);
    CHECK(Near(things.Find(id)->position, 44.0f) && things.Goal(id) == 80.0f);
    CHECK(things.Find(id)->state == "opening");
    run(1.3f);
    CHECK(*things.Find(id)->position > 52.0f && *things.Find(id)->position < 56.0f);
    things.Take(news);
    run(5.0f);
    CHECK(Near(things.Find(id)->position, 79.0f) && things.Goal(id) == 80.0f);
    news.entities[id].position = 79.0f;
    things.Take(news);
    run(1.0f);
    CHECK(*things.Find(id) == news.entities[id] && !things.Goal(id));
    // A touch that changed nothing asks for nothing
    things.Settle(id);
    CHECK(!things.Goal(id));
    // One that never goes there: back again. And nobody said the finger let go.
    things.SetLevel({ id }, Home::Level::Open, 20.0f);
    run(2.5f);
    CHECK(things.Goal(id) == 20.0f);
    run(30.0f);
    CHECK(Near(things.Find(id)->position, 79.0f));
    // A button while the finger is still on the bar: from where the blind is
    things.SetLevel({ id }, Home::Level::Open, 20.0f);
    things.Do(id, Home::Act::Close);
    CHECK(Near(things.Find(id)->position, 79.0f) && things.Goal(id) == 0.0f);
    things.Take(news);
    // Refused while on its way
    things.Do(id, Home::Act::Close);
    run(2.0f);
    HomeLink::News no;
    no.refused = true;
    things.Take(no);
    CHECK(*things.Find(id) == news.entities[id]);
}

// The home goes away while somebody sets things.
void TestLetGo()
{
    HomeLink link;
    Home::LiveThings things;
    things.Start(link);
    HomeLink::News news;
    Home::Entity lamp;
    lamp.state = "on";
    lamp.brightness = 40.0f;
    Home::Entity blind;
    blind.state = "open";
    blind.position = 100.0f;
    blind.features = 15.0f;
    news.entities = { { "light.a", lamp }, { "cover.a", blind }, { "cover.b", blind } };
    things.Take(news);
    // A finger is on a lamp's bar and on a blind's, and another blind is on
    // its way
    things.SetLevel({ "light.a" }, Home::Level::Light, 90.0f);
    things.SetLevel({ "cover.a" }, Home::Level::Open, 20.0f);
    things.Do("cover.b", Home::Act::Close);
    things.Update(0.02f);
    CHECK(*things.Find("light.a") != lamp && *things.Find("cover.a") != blind);
    things.LetGo();
    CHECK(*things.Find("light.a") == lamp && *things.Find("cover.a") == blind && *things.Find("cover.b") == blind);
    CHECK(!things.Goal("cover.a") && !things.Goal("cover.b"));
    // And nothing of it comes later
    link.TakeDropped();
    for (int i = 0; i < 500; ++i)
    {
        things.Update(0.02f);
    }
    CHECK(!link.TakeDropped() && *things.Find("cover.a") == blind && *things.Find("light.a") == lamp);
}

void TestNewDevices()
{
    // Every device the panel saw, four bytes each
    Home::KnownDevices known;
    const std::vector<std::string> home{ "light.hall", "cover.loose" };
    // The first look: all of it is what the home had, nothing is new
    CHECK(Home::TakeNew(home, known, true).empty());
    CHECK(known.Count() == 2 && known.Has("light.hall") && !known.Has("light.new"));
    // As it is kept, and read again
    Home::KnownDevices again(known.Text());
    CHECK(known.Text().size() == 16 && again.Count() == 2 && again.Has("cover.loose"));
    // One more: new once
    const std::vector<std::string> more{ "light.hall", "cover.loose", "light.new" };
    CHECK(Home::TakeNew(more, again, false) == std::vector<std::string>{ "light.new" });
    CHECK(Home::TakeNew(more, again, false).empty());

    // Lights and what a room works; not what only tells or sets a device up
    const Home::HomeList list("deki\n"
                              "E\tlight.a\tA\t\t\t\n"
                              "E\tswitch.a\tA\t\t\t\n"
                              "E\tcover.a\tA\t\t\t\n"
                              "E\tsensor.a\tA\t\tpower\t\n"
                              "E\tnumber.a\tA\t\t\t\n"
                              "E\tbutton.a\tA\t\t\t\n"
                              "E\tselect.a\tA\t\t\t\n");
    CHECK(std::ranges::count_if(list.Devices(), Home::CanArrive) == 3);

    CHECK(Home::NewDevicesText(0).empty());
    CHECK(Home::NewDevicesText(1) == "1 new device");
    CHECK(Home::NewDevicesText(12) == "12 new devices");
}

void TestTheme()
{
    using Home::Palette;
    using Home::Rgb;
    CHECK(Home::PaletteOf({}) == Home::ScenePalette());
    std::vector<Rgb> tiles(Home::kTileColours.begin(), Home::kTileColours.end());
    std::vector<Rgb> buttons(Home::kButtonColours.begin(), Home::kButtonColours.end());
    for (const Rgb& own : { Rgb{ 0, 0, 0 }, Rgb{ 255, 255, 255 }, Rgb{ 128, 128, 128 }, Rgb{ 60, 90, 40 } })
    {
        tiles.push_back(own);
        buttons.push_back(own);
    }
    const auto apart = [](const Rgb& a, const Rgb& b)
    {
        const float x = Home::Luminance(a) + 0.05f;
        const float y = Home::Luminance(b) + 0.05f;
        return std::max(x, y) / std::min(x, y);
    };
    for (const Rgb& tile : tiles)
    {
        for (const Rgb& button : buttons)
        {
            const Palette look = Home::PaletteOf({ .tile = tile, .button = button });
            bool alike = false;
            for (size_t a = 0; a < look.colours.size(); ++a)
            {
                for (size_t b = a + 1; b < look.colours.size(); ++b)
                {
                    alike = alike || look.colours[a] == look.colours[b];
                }
            }
            CHECK(!alike);
            CHECK(apart(look[Palette::Text], look[Palette::Tile]) >= 4.5f);
            CHECK(apart(look[Palette::Text], look[Palette::Page]) >= 4.5f);
            // White tinted for the fades is the page, as the screen has it (one step off next to black or white)
            const Rgb& page = look[Palette::Page];
            const Rgb& fade = look[Palette::Fade];
            CHECK(std::abs((31 * fade.r >> 8) - (page.r >> 3)) <= (page.r > 247 ? 1 : 0));
            CHECK(std::abs((63 * fade.g >> 8) - (page.g >> 2)) <= (page.g > 251 ? 1 : 0));
            CHECK(std::abs((31 * fade.b >> 8) - (page.b >> 3)) <= (page.b < 8 || page.b > 247 ? 1 : 0));
            CHECK(apart(look[Palette::OnAccent], look[Palette::Accent]) >= 3.0f);
            CHECK(apart(look[Palette::Dim], look[Palette::Tile]) >= 3.0f);
            CHECK(Home::ThemeFromJson(JsonView::Parse(Home::ToJson({ .tile = tile, .button = button })), {}) ==
                  (Home::ThemeChoice{ .tile = tile, .button = button }));
        }
    }
    CHECK(Home::ThemeFromJson(JsonView::Parse(""), {}) == Home::ThemeChoice{});
    CHECK(Home::ThemeFromJson(JsonView::Parse(R"({"tile":-4,"button":99999999})"), {}) == Home::ThemeChoice{});
    CHECK(Home::FromHue(0.0f, 0.5f, 1.0f) == (Rgb{ 255, 0, 0 }) &&
          Home::FromHue(0.3f, 1.0f, 1.0f) == (Rgb{ 255, 255, 255 }));
}

void TestScaledPart()
{
    // The camera on Home, whose picture the scaler did not finish: at 12
    // steps the last it wrote was 4 pixels by 10
    const auto home = FitForScaler(436, 262, 624, 416);
    CHECK(home.has_value());
    if (home)
    {
        CHECK(home->steps == 13);
        // A still is as close as the moving picture that follows it
        const float closer = home->Closer(436, 262, 624, 416);
        CHECK(closer > 1.16f && closer < 1.17f);
        CHECK(std::fabs(home->Closer(436, 262, 312, 208) * 2.0f - closer) < 0.001f);
    }
    int without = 0;
    bool fits = true;
    bool whole = true;
    for (int wide = 120; wide <= 1024; wide += 8)
    {
        for (int high = 90; high <= 600; high += 5)
        {
            const auto part = FitForScaler(wide, high, 640, 360);
            if (!part)
            {
                ++without;
                continue;
            }
            const int outWide = ScaledPart::Scaled(part->blockWide, part->steps);
            const int outHigh = ScaledPart::Scaled(part->blockHigh, part->steps);
            fits = fits && part->blockWide <= 640 && part->blockHigh <= 360 && outWide <= wide && outHigh <= high &&
                   wide - outWide <= 3 && high - outHigh <= 3;
            const int lastWide = ScaledPart::Scaled((part->blockWide - 1) % 64 + 1, part->steps);
            const int lastHigh = ScaledPart::Scaled((part->blockHigh - 1) % 16 + 1, part->steps);
            whole = whole && lastWide * lastHigh * 16 > 1536;
        }
    }
    CHECK(fits);
    CHECK(whole);
    CHECK(without == 0);
    CHECK(!FitForScaler(0, 100, 640, 360));
    CHECK(!FitForScaler(100, 100, 0, 360));
    CHECK(!FitForScaler(2, 2, 640, 360));
}

void TestGlaze()
{
    std::vector<uint8_t> speckles(static_cast<size_t>(Home::kSpeckleSide) * Home::kSpeckleSide);
    Home::PaintSpeckles(speckles.data());
    for (const auto& [width, height] : { std::pair{ 24, 24 }, std::pair{ 168, 132 }, std::pair{ 528, 40 } })
    {
        const Home::GlazeSize size{ .width = width, .height = height };
        std::vector<uint8_t> out(size.Bytes());
        std::vector<int16_t> spans(static_cast<size_t>(size.Rows()) * 2);
        Home::PaintGlaze({ .colour = { 0xF4, 0xF0, 0xE8 }, .round = 12.0f }, size, speckles.data(), out.data(),
                         spans.data());
        bool solid = true;
        for (int y = 0; y < size.Rows(); ++y)
        {
            for (int x = spans[static_cast<size_t>(y) * 2]; x < spans[static_cast<size_t>(y) * 2 + 1]; ++x)
            {
                solid = solid && out[(static_cast<size_t>(y) * size.Wide() + x) * 3 + 2] == 255;
            }
        }
        CHECK(solid && out[2] < 40);

        // With the page painted behind it: the same ceramic, the page as it is
        // where there is nothing, and what the other gives laid over the page
        const Home::GlazeSize onPage{ .width = width, .height = height, .below = 10, .solid = true };
        const Home::Rgb page{ 0xD6, 0xCE, 0xC5 };
        constexpr uint16_t kPage = 0xD6 >> 3 << 11 | 0xCE >> 2 << 5 | 0xC5 >> 3;
        CHECK(onPage.Bytes() == static_cast<size_t>(onPage.Wide() * (2 + height + 10) * 2));
        std::vector<uint8_t> flat(onPage.Bytes() + 4, 0xAB);
        Home::PaintGlaze({ .colour = { 0xF4, 0xF0, 0xE8 }, .round = 12.0f, .ground = page }, onPage, speckles.data(),
                         flat.data(), nullptr);
        CHECK(flat[onPage.Bytes()] == 0xAB && flat[onPage.Bytes() + 3] == 0xAB);
        const auto at = [](const std::vector<uint8_t>& from, size_t byte)
        { return static_cast<uint16_t>(from[byte] | from[byte + 1] << 8); };
        int wrong = 0;
        for (int y = 0; y < 2 + height; ++y)
        {
            for (int x = 0; x < onPage.Wide(); ++x)
            {
                const size_t i = static_cast<size_t>(y) * onPage.Wide() + x;
                const uint16_t is = at(flat, i * 2);
                const float covers = static_cast<float>(out[i * 3 + 2]) / 255.0f;
                const uint16_t over = at(out, i * 3);
                // Of the see-through one's shadow there is a whole step of the
                // screen's or none (10 of 255): the other has what is between
                constexpr uint16_t kShadow = 0x2A >> 3 << 11 | 0x1C >> 2 << 5 | 0x10 >> 3;
                const float step = over == kShadow ? 10.0f / 255.0f : 0.0f;
                const auto near = [&](int shift, int mask)
                {
                    const float between = step * static_cast<float>(kPage >> shift & mask);
                    const float want = std::lerp(static_cast<float>(kPage >> shift & mask),
                                                 static_cast<float>(over >> shift & mask), covers);
                    return std::fabs(static_cast<float>(is >> shift & mask) - want) <= 1.1f + between;
                };
                wrong += covers >= 1.0f ? is != over : !near(11, 31) || !near(5, 63) || !near(0, 31);
            }
        }
        CHECK(wrong == 0);
        CHECK(at(flat, onPage.Bytes() - 2) == kPage);
    }
}

// A large tile as its pieces, laid over each other, is what it is painted whole
void TestGlazeCuts()
{
    std::vector<uint8_t> speckles(static_cast<size_t>(Home::kSpeckleSide) * Home::kSpeckleSide);
    Home::PaintSpeckles(speckles.data());
    // As the screen has them: 0 to 31, 63 and 31
    using Steps = std::array<int, 3>;
    const auto steps = [](const uint8_t* at)
    {
        const int all = at[0] | at[1] << 8;
        return Steps{ all >> 11, all >> 5 & 63, all & 31 };
    };
    const auto lay = [](Steps& under, const Steps& over, int covers)
    {
        for (size_t i = 0; i < under.size(); ++i)
        {
            under[i] = (under[i] * (255 - covers) + over[i] * covers + 127) / 255;
        }
    };
    const Home::Rgb page{ 0xC6, 0xB6, 0xA4 };
    for (const Home::Rgb& colour : { Home::Rgb{ 0xE8, 0xD6, 0xB4 }, Home::Rgb{ 0x26, 0x29, 0x30 } })
    {
        std::vector<uint16_t> plate(static_cast<size_t>(Home::kPlateWide) * Home::kPlateTall);
        Home::PaintPlate(colour, speckles.data(), plate.data());
        for (const Home::GlazeSize& size :
             { Home::GlazeSize{ .width = 452, .height = 278, .below = 10, .solid = true },
               Home::GlazeSize{ .width = 219, .height = 145, .below = 10, .solid = true },
               Home::GlazeSize{ .width = 104, .height = 132, .below = 8, .solid = true },
               Home::GlazeSize{ .width = 944, .height = 56, .below = 5, .solid = true },
               Home::GlazeSize{ .width = 740, .height = 500 }, Home::GlazeSize{ .width = 692, .height = 118 } })
        {
            const Home::GlazeSpot spot{ .x = 88, .y = 304 };
            const Home::GlazeLook look{ .colour = colour, .round = 20.0f, .cut = true, .spot = spot, .ground = page };
            const size_t own = static_cast<size_t>(size.PixelBytes());
            std::vector<uint8_t> whole(size.Bytes());
            std::vector<int16_t> spans(static_cast<size_t>(size.Rows()) * 2);
            Home::PaintGlaze(look, size, speckles.data(), whole.data(), size.solid ? nullptr : spans.data());
            std::vector<uint8_t> corners(Home::CornersBytes(size, look.round));
            Home::PaintCorners(look, size, speckles.data(), corners.data());
            std::vector<uint8_t> frame(Home::FrameBytes(size));
            Home::PaintFrame(look, size, speckles.data(), frame.data());
            const Home::GlazeShine shine = Home::ShineOf(size);
            CHECK(shine.width <= size.width && shine.height <= size.height);
            std::vector<uint8_t> white(static_cast<size_t>(shine.width) * static_cast<size_t>(shine.height) * 3);
            Home::PaintShine(look, shine, white.data());

            bool within = true;
            const Steps ground{ page.r >> 3, page.g >> 2, page.b >> 3 };
            std::vector<Steps> made(static_cast<size_t>(size.Wide()) * static_cast<size_t>(size.Rows()), ground);
            for (const Home::GlazeCut& cut : Home::CutsOf(size, look.round, spot))
            {
                using From = Home::GlazeCut::From;
                for (int y = 0; y < cut.area.height; ++y)
                {
                    for (int x = 0; x < cut.area.width; ++x)
                    {
                        Steps& at = made[static_cast<size_t>(cut.area.y + y + Home::GlazeSize::kAbove) *
                                             static_cast<size_t>(size.Wide()) +
                                         static_cast<size_t>(cut.area.x + x + Home::GlazeSize::kSide)];
                        const int fromX = cut.fromX + (cut.painted.width == 1 ? 0 : x);
                        const int fromY = cut.fromY + (cut.painted.height == 1 ? 0 : y);
                        if (cut.from == From::Plate)
                        {
                            within = within && fromX < Home::kPlateWide && fromY < Home::kPlateTall;
                            at = steps(reinterpret_cast<const uint8_t*>(
                                &plate[static_cast<size_t>(fromY * Home::kPlateWide + fromX)]));
                            continue;
                        }
                        if (cut.from == From::Shine)
                        {
                            lay(at, { 31, 63, 31 }, white[static_cast<size_t>(fromY * shine.width + fromX) * 3 + 2]);
                            continue;
                        }
                        const auto& of = cut.from == From::Corners ? corners : frame;
                        const size_t bytes = cut.through ? 3 : 2;
                        const uint8_t* from =
                            &of[cut.at + static_cast<size_t>(fromY * cut.painted.width + fromX) * bytes];
                        lay(at, steps(from), cut.through ? from[2] : 255);
                    }
                }
            }
            CHECK(within);
            int most = 0;
            int64_t off = 0;
            for (size_t i = 0; i < made.size(); ++i)
            {
                Steps want = ground;
                lay(want, steps(&whole[i * own]), size.solid ? 255 : whole[i * own + 2]);
                for (size_t c = 0; c < want.size(); ++c)
                {
                    // Of 63 each
                    const int by = std::abs(want[c] - made[i][c]) * (c == 1 ? 1 : 2);
                    most = std::max(most, by);
                    off += by;
                }
            }
            CHECK(most <= 8);
            CHECK(off < static_cast<int64_t>(made.size()) * 3 / 2);
            if (const char* folder = std::getenv("GLAZE_CUTS"))
            {
                std::printf("%dx%d: %d at most, %.3f\n", size.width, size.height, most,
                            static_cast<double>(off) / static_cast<double>(made.size() * 3));
                const std::string name = std::string(folder) + "/" + std::to_string(size.width) +
                                         (colour.r < 128 ? "_dark" : "_sand") + ".ppm";
                std::ofstream file(name, std::ios::binary);
                file << "P6 " << size.Wide() << " " << size.Rows() << " 255\n";
                for (const Steps& s : made)
                {
                    file.put(static_cast<char>(s[0] * 255 / 31)).put(static_cast<char>(s[1] * 255 / 63));
                    file.put(static_cast<char>(s[2] * 255 / 31));
                }
            }
        }
    }
}

void TestWarnings()
{
    using Home::Danger;
    CHECK(Home::DangerOf("binary_sensor.sink", "moisture") == Danger::Water);
    CHECK(Home::DangerOf("binary_sensor.hall", "smoke") == Danger::Smoke);
    CHECK(Home::DangerOf("binary_sensor.boiler", "carbon_monoxide") == Danger::Monoxide);
    // How damp a plant is, in percent; and a door
    CHECK(!Home::DangerOf("sensor.plant", "moisture"));
    CHECK(!Home::DangerOf("binary_sensor.door", "door") && !Home::DangerOf("binary_sensor.any", ""));

    // The home says which there are: also one that is hidden or in no room
    const Home::HomeList list("deki\n"
                              "A\tkitchen\tKitchen\n"
                              "E\tlight.k\tLamp\tkitchen\t\t\n"
                              "E\tbinary_sensor.sink\tSink\tkitchen\tmoisture\t\n"
                              "E\tbinary_sensor.smoke\tSmoke alarm\t\tsmoke\t\n"
                              "E\tbinary_sensor.door\tDoor\tkitchen\tdoor\t\n");
    Home::HomeSetup setup;
    setup.server = "http://ha";
    setup.token = "t";
    setup.hidden = { "binary_sensor.sink" };
    setup.muted = { "binary_sensor.gone" };
    setup = Home::Follow(setup, list);
    CHECK(setup.alarms.size() == 2 && setup.muted.empty());
    const auto sink = std::ranges::find(setup.alarms, "binary_sensor.sink", &Home::NamedEntity::entity);
    CHECK(sink != setup.alarms.end() && sink->name == "Kitchen");
    CHECK(std::ranges::contains(setup.Entities(), "binary_sensor.smoke"));
    setup.muted = { "binary_sensor.smoke" };
    CHECK(Home::FromJson(Home::JsonView::Parse(Home::ToJson(setup))) == setup);
    setup.muted.clear();

    const auto sensor = [](const char* state, const char* cls, const char* name)
    {
        Home::Entity e;
        e.state = state;
        e.cls = cls;
        e.name = name;
        return e;
    };
    Home::Entities home{ { "binary_sensor.sink", sensor("off", "moisture", "Under the sink") },
                         { "binary_sensor.smoke", sensor("off", "smoke", "Smoke alarm") },
                         { "binary_sensor.door", sensor("on", "door", "Door") } };
    Home::Warnings warnings;
    // Before Home Assistant said anything, and while all is well
    warnings.Look(setup, {}, "12:00");
    warnings.Look(setup, home, "12:00");
    CHECK(warnings.ToShow().empty() && !warnings.GoesOn() && warnings.Ongoing().empty());

    home["binary_sensor.sink"].state = "on";
    warnings.Look(setup, home, "12:01");
    CHECK(warnings.ToShow().size() == 1);
    const Home::Warning leak = warnings.ToShow().front();
    CHECK(leak.danger == Danger::Water && leak.room == "Kitchen" && leak.name == "Under the sink" && leak.on);
    CHECK(leak.since == "12:01");
    // The same again is no other one, and it keeps its time
    warnings.Look(setup, home, "12:02");
    CHECK(warnings.ToShow() == std::vector{ leak });
    // The worst first
    home["binary_sensor.smoke"].state = "on";
    warnings.Look(setup, home, "12:03");
    CHECK(warnings.ToShow().size() == 2 && warnings.ToShow()[0].danger == Danger::Smoke);
    // One that was seen and goes on is under a new one, not above it
    home["binary_sensor.sink"].state = "off";
    home["binary_sensor.smoke"].state = "on";
    warnings.See();
    warnings.Look(setup, home, "12:03");
    CHECK(warnings.ToShow().empty());
    home["binary_sensor.sink"].state = "on";
    warnings.Look(setup, home, "12:01");
    CHECK(warnings.ToShow().size() == 2 && warnings.ToShow()[0].danger == Danger::Water);

    // The worse one is over: what goes on is first
    home["binary_sensor.smoke"].state = "off";
    warnings.ShowAgain();
    warnings.Look(setup, home, "12:04");
    CHECK(warnings.ToShow().size() == 2 && warnings.ToShow()[0].danger == Danger::Water && !warnings.ToShow()[1].on);
    home["binary_sensor.smoke"].state = "on";
    warnings.Look(setup, home, "12:04");

    // Seen, but still so: in the header, until it is over
    warnings.See();
    CHECK(warnings.ToShow().empty() && warnings.GoesOn());
    // In the header and behind the bell are both, the worst first
    CHECK(warnings.Ongoing().size() == 2 && warnings.Ongoing()[0].danger == Danger::Smoke);
    home["binary_sensor.smoke"].state = "off";
    warnings.Look(setup, home, "12:05");
    CHECK(warnings.Ongoing().size() == 1 && warnings.Ongoing()[0].entity == leak.entity);
    // A tap on that shows it again
    warnings.ShowAgain();
    CHECK(warnings.ToShow() == std::vector{ leak } && !warnings.GoesOn());
    warnings.See();
    // Out of reach is not dry
    home["binary_sensor.sink"].state = "unavailable";
    warnings.Look(setup, home, "12:06");
    CHECK(warnings.GoesOn());
    home["binary_sensor.sink"].state = "off";
    warnings.Look(setup, home, "12:07");
    CHECK(!warnings.GoesOn() && warnings.Ongoing().empty());

    // It comes back when it happens again; over before anybody saw it, it waits
    home["binary_sensor.sink"].state = "on";
    warnings.Look(setup, home, "13:00");
    home["binary_sensor.sink"].state = "off";
    warnings.Look(setup, home, "13:10");
    CHECK(warnings.ToShow().size() == 1 && !warnings.ToShow()[0].on && warnings.ToShow()[0].since == "13:00");
    warnings.See();
    CHECK(warnings.ToShow().empty() && !warnings.GoesOn());

    // On already when the panel started: nobody knows since when
    home["binary_sensor.sink"].state = "on";
    Home::Warnings late;
    late.Look(setup, home, "14:00");
    CHECK(late.ToShow().size() == 1 && late.ToShow()[0].since.empty());
    // Somebody wants none from that one
    setup.muted = { "binary_sensor.sink" };
    late.Look(setup, home, "14:01");
    CHECK(late.ToShow().empty() && !late.GoesOn());
}

void TestFollow()
{
    using Ids = std::vector<std::string>;
    // The panel as somebody set it up by hand, before it followed the home
    Home::HomeSetup setup;
    setup.server = "http://ha";
    setup.token = "t";
    Home::RoomPlan living;
    living.name = "living room";
    living.lights = { "light.sofa", "light.desk" };
    Home::RoomPlan attic;
    attic.name = "Attic";
    attic.lights = { "light.old" };
    Home::RoomPlan bed;
    bed.name = "Bedroom";
    bed.lights = { "light.bed" };
    bed.climate = "climate.bed2";
    setup.rooms = { attic, bed, living };
    setup.blinds = { { .name = "My blind", .entity = "cover.bed" }, { .name = "Gone", .entity = "cover.gone" } };
    setup.scenes = { { .name = "Night", .entity = "scene.night" }, { .name = "Old", .entity = "scene.old" },
                     { .name = "Mine", .entity = {}, .kept = { { .entity = "light.sofa", .on = true } } } };
    Home::MenuPage page;
    page.name = "Favourites";
    page.devices = { "light.sofa", "light.old", "camera.door" };
    page.sizes = { { "light.old", Home::TileSize::Big }, { "light.sofa", Home::TileSize::Wide } };
    setup.menu = { Home::MenuPage{ .kind = Home::MenuPage::Kind::Home },
                   Home::MenuPage{ .kind = Home::MenuPage::Kind::Rooms }, page };
    setup.media = "media_player.old";
    setup.camera = "camera.door";

    const Home::HomeList list("deki\n"
                              "A\tliving\tLiving Room\n"
                              "A\tbed\tBedroom\n"
                              "A\tjai\tJai Room\n"
                              "A\tempty\tEmpty\n"
                              "E\tlight.sofa\tSofa lamp\tliving\t\t\n"
                              "E\tlight.corner\tCorner lamp\tliving\t\t\n"
                              "E\tswitch.plug\tPlug\tliving\t\t\n"
                              "E\tnumber.plug_delay\tPlug delay\tliving\t\t\n"
                              "E\tlight.desk\tDesk lamp\tjai\t\t\n"
                              "E\tlight.bed\tBed lamp\tbed\t\t\n"
                              "E\tclimate.bed\tBed heat\tbed\t\t\n"
                              "E\tclimate.bed2\tBed heat two\tbed\t\t\n"
                              "E\tsensor.bed_t\tBed temperature\tbed\ttemperature\t\n"
                              "E\tcover.bed\tBed blind\tbed\tblind\t\n"
                              "E\tcover.garage\tGarage\t\tgarage\t\n"
                              "E\tcover.one\tBlinds Curtain\t\tcurtain\t\n"
                              "E\tcover.two\tBlinds Curtain\t\tcurtain\t\n"
                              "E\tclimate.heater\tHeater\t\t\t\n"
                              "E\tlight.loose\tLoose lamp\t\t\t\n"
                              "E\tcamera.door\tDoor\t\t\t\n"
                              "E\tscene.night\tGood night\t\t\t\n");
    CHECK(list.IsWhole());
    // The first time, what is in no area and was not on the panel stays off
    const Home::HomeSetup begun = Home::Follow(setup, list);
    CHECK(begun.parked.size() == 5 && begun.loose == Ids{ "camera.door" } && begun.blinds.size() == 1);
    CHECK(begun.rooms.size() == 3 && begun.rooms[1].lights == Ids{ "light.sofa", "light.corner" });
    CHECK(Home::Follow(begun, list) == begun);
    // Given an area in Home Assistant, it comes by itself; shown by somebody too
    const Home::HomeList placed("deki\nA\tliving\tLiving Room\nE\tlight.sofa\tSofa lamp\tliving\t\t\n"
                                "E\tlight.loose\tLoose lamp\tliving\t\t\nE\tcover.one\tBlinds Curtain\t\tcurtain\t\n"
                                "E\tcamera.door\tDoor\t\t\t");
    const Home::HomeSetup came = Home::Follow(begun, placed);
    CHECK(came.rooms[0].lights == Ids{ "light.sofa", "light.loose" } && came.parked == Ids{ "cover.one" });
    Home::HomeSetup shown = came;
    Home::ShowDevice(shown, placed, "cover.one");
    CHECK(shown.parked.empty() && shown.blinds.size() == 1 && Home::Follow(shown, placed) == shown);
    // One new in the home after that shows, area or not
    const Home::HomeList grown("deki\nA\tliving\tLiving Room\nE\tlight.sofa\tSofa lamp\tliving\t\t\n"
                               "E\tlight.loose\tLoose lamp\tliving\t\t\nE\tcover.one\tBlinds Curtain\t\tcurtain\t\n"
                               "E\tcamera.door\tDoor\t\t\t\nE\tlight.fresh\tFresh\t\t\t");
    CHECK(Home::Follow(came, grown).loose == Ids{ "camera.door", "light.fresh" });

    // From here on: a panel where all of it shows
    Home::HomeSetup all = setup;
    all.follows = true;
    const Home::HomeSetup next = Home::Follow(all, list);
    CHECK(next.follows && next.server == "http://ha" && next.token == "t");
    // The rooms are the areas that have something: in somebody's order, a new
    // one last. The one the home has not is gone, an empty area is no room
    CHECK(next.rooms.size() == 3);
    CHECK(next.rooms[0].name == "Bedroom" && next.rooms[0].area == "bed");
    CHECK(next.rooms[1].name == "Living Room" && next.rooms[1].area == "living");
    CHECK(next.rooms[2].name == "Jai Room");
    // What is in each is what the area has: theirs first, as they had them
    CHECK(next.rooms[1].lights == Ids{ "light.sofa", "light.corner" });
    CHECK(next.rooms[1].devices == Ids{ "switch.plug" });
    CHECK(next.rooms[2].lights == Ids{ "light.desk" });
    // The thermostat somebody chose for the tile stays; the other is a device
    CHECK(next.rooms[0].climate == "climate.bed2" && next.rooms[0].temperature == "sensor.bed_t");
    CHECK(next.rooms[0].devices == Ids{ "cover.bed", "climate.bed" });
    // Blinds: named as the home names them, those it has; no garage door
    CHECK(next.blinds.size() == 3 && next.blinds[0].name == "Bed blind" && next.blinds[0].entity == "cover.bed");
    CHECK(next.blinds[1].entity == "cover.one" && next.blinds[2].entity == "cover.two");
    // In no area: on the page of their kind
    CHECK(next.loose.size() == 4 && std::ranges::contains(next.loose, "light.loose") &&
          std::ranges::contains(next.loose, "climate.heater") && std::ranges::contains(next.loose, "camera.door") &&
          std::ranges::contains(next.loose, "cover.garage"));
    CHECK(std::ranges::contains(next.Entities(), "light.loose"));
    const std::vector<Home::Spot> lights = Home::OfKind(next, Home::MenuPage::Kind::Lights, std::array{ 0, 1, 2 });
    CHECK(lights.size() == 5 && lights.back().ids == Ids{ "light.loose" } && lights.back().roomAt == -1);
    const std::vector<Home::Spot> heat = Home::OfKind(next, Home::MenuPage::Kind::Heating, std::array{ 0, 1, 2 });
    CHECK(heat.size() == 3 && heat.back().ids == Ids{ "climate.heater" });
    // What the home has no more leaves the pages, buttons and cards; the
    // rest of what somebody arranged stays
    CHECK(next.menu.size() == 3 && next.menu[2].name == "Favourites");
    CHECK(next.menu[2].devices == Ids{ "light.sofa", "camera.door" } && next.menu[2].sizes.size() == 1);
    CHECK(next.scenes.size() == 2 && next.scenes[0].name == "Good night" && next.scenes[1].name == "Mine");
    CHECK(next.media.empty() && next.camera == "camera.door");
    // Said again, nothing changes; written and read, it is the same
    CHECK(Home::Follow(next, list) == next);
    CHECK(Home::FromJson(Home::JsonView::Parse(Home::ToJson(next))) == next);

    // The lights' page, arranged by somebody: a lamp taken off stays off it, a
    // new one comes to it, one that left the home goes
    Home::HomeSetup arranged = next;
    Home::MenuPage kind;
    kind.kind = Home::MenuPage::Kind::Lights;
    Home::MenuPage own = Home::Arranged(next, kind);
    CHECK(own.of == Home::MenuPage::Kind::Lights && own.devices.size() == 5);
    std::erase(own.devices, "light.sofa");
    arranged.menu.push_back(own);
    // Which page shows a device: one of a kind, an arranged one, or none
    CHECK(Home::PageWith(next, std::array{ Home::MenuPage{}, kind }, "light.loose") == "Lights");
    CHECK(Home::PageWith(next, std::array{ Home::MenuPage{}, own }, "light.loose") == "Lights");
    CHECK(Home::PageWith(next, std::array{ Home::MenuPage{}, own }, "light.sofa").empty());
    CHECK(Home::PageWith(next, std::array{ next.menu[2] }, "camera.door") == "Favourites");
    CHECK(Home::Follow(arranged, list) == arranged);
    CHECK(Home::FromJson(Home::JsonView::Parse(Home::ToJson(arranged))) == arranged);
    const Home::HomeList more("deki\nA\tliving\tLiving Room\nE\tlight.sofa\tSofa lamp\tliving\t\t\n"
                              "E\tlight.new\tNew lamp\tliving\t\t\nE\tlight.loose\tLoose\t\t\t\n");
    CHECK(Home::Follow(arranged, more).menu.back().devices == Ids{ "light.loose", "light.new" });
    // Kept before a page knew what it was: by its name and icon
    const auto kept = Home::FromJson(Home::JsonView::Parse(
        "{\"menu\":[{\"kind\":\"own\",\"name\":\"Lights\",\"icon\":\"bulb\",\"devices\":[\"light.a\"]},"
        "{\"kind\":\"own\",\"name\":\"Mine\",\"icon\":\"star\",\"devices\":[\"light.a\"]}]}"));
    CHECK(kept.menu.size() == 4 && kept.menu[2].of == Home::MenuPage::Kind::Lights &&
          kept.menu[3].of == Home::MenuPage::Kind::Own);

    // What somebody will see change
    const std::vector<std::string> lines = Home::Differences(setup, next, list);
    const auto says = [&lines](std::string_view line) { return std::ranges::contains(lines, line); };
    CHECK(says("Room gone: Attic") && says("New room: Jai Room") && says("Gone: light.old"));
    CHECK(says("Now in Jai Room: Desk lamp (was in living room)") && says("New in Living Room: Corner lamp"));
    CHECK(says("New: Loose lamp") && says("Blind named anew: My blind is Bed blind") && says("Gone: cover.gone"));
    CHECK(!says("Room gone: living room") && !says("New room: Living Room"));
    CHECK(Home::Differences(next, next, list).empty());

    // The home changes: an area named anew, a lamp moved, one given an area,
    // one taken away, a room emptied
    const Home::HomeList later("deki\n"
                               "A\tliving\tLounge\n"
                               "A\tbed\tBedroom\n"
                               "A\tjai\tJai Room\n"
                               "E\tlight.sofa\tSofa lamp\tbed\t\t\n"
                               "E\tlight.corner\tCorner lamp\tliving\t\t\n"
                               "E\tlight.bed\tBed lamp\tbed\t\t\n"
                               "E\tclimate.bed\tBed heat\tbed\t\t\n"
                               "E\tcover.bed\tBed blind\tbed\tblind\t\n"
                               "E\tlight.loose\tLoose lamp\tliving\t\t\n"
                               "E\tcamera.door\tDoor\t\t\t\n");
    const Home::HomeSetup moved = Home::Follow(next, later);
    CHECK(moved.rooms.size() == 2 && moved.rooms[1].name == "Lounge");
    CHECK(moved.rooms[1].lights == Ids{ "light.corner", "light.loose" });
    CHECK(moved.rooms[0].lights == Ids{ "light.bed", "light.sofa" } && moved.rooms[0].climate == "climate.bed");
    CHECK(moved.loose == Ids{ "camera.door" } && moved.blinds.size() == 1);
    CHECK(moved.menu[2].devices == Ids{ "light.sofa", "camera.door" });

    // Somebody takes the corner lamp and a blind off in Edit: they stay off,
    // also when the home is read again
    Home::HomeSetup edited = next;
    std::erase(edited.rooms[1].lights, "light.corner");
    edited.blinds.erase(edited.blinds.begin() + 1);
    Home::KeepHidden(next, edited);
    CHECK(edited.hidden == Ids{ "light.corner", "cover.one" } || edited.hidden == Ids{ "cover.one", "light.corner" });
    const Home::HomeSetup without = Home::Follow(edited, list);
    CHECK(without.rooms[1].lights == Ids{ "light.sofa" } && without.blinds.size() == 2);
    CHECK(without == edited);
    // Put back, it is hidden no more
    Home::HomeSetup back = without;
    back.rooms[1].lights.push_back("light.corner");
    Home::KeepHidden(without, back);
    CHECK(back.hidden == Ids{ "cover.one" });
    CHECK(Home::Follow(back, list).rooms[1].lights == Ids{ "light.sofa", "light.corner" });
    // Taken out of the home, it is forgotten: new if it ever comes again
    CHECK(Home::Follow(edited, later).hidden == Ids{ "light.corner" });

    // One device, shown or hidden from where somebody looks at it
    Home::HomeSetup one = next;
    CHECK(Home::Shows(one, "light.sofa") && Home::Shows(one, "cover.bed") && !Home::Shows(one, "light.nowhere"));
    Home::HideDevice(one, "light.sofa");
    Home::HideDevice(one, "cover.bed");
    Home::HideDevice(one, "light.loose");
    Home::HideDevice(one, "sensor.bed_t");
    CHECK(!Home::Shows(one, "light.sofa") && !Home::Shows(one, "cover.bed") && !Home::Shows(one, "light.loose"));
    CHECK(one.hidden.size() == 4 && one.rooms[0].temperature.empty() && one.menu[2].devices.front() == "light.sofa");
    CHECK(Home::Follow(one, list) == one);
    Home::ShowDevice(one, list, "light.sofa");
    Home::ShowDevice(one, list, "cover.bed");
    Home::ShowDevice(one, list, "light.loose");
    Home::ShowDevice(one, list, "sensor.bed_t");
    CHECK(one.hidden.empty() && one.rooms[1].lights == Ids{ "light.corner", "light.sofa" });
    CHECK(one.rooms[0].devices == Ids{ "climate.bed", "cover.bed" } && one.blinds.back().entity == "cover.bed");
    CHECK(one.loose.back() == "light.loose" && one.rooms[0].temperature == "sensor.bed_t");
    CHECK(Home::Follow(one, list) == one);
    // A room whose every device was hidden is no room; one shown again makes it one
    Home::HomeSetup bare = next;
    Home::HideDevice(bare, "light.desk");
    bare = Home::Follow(bare, list);
    CHECK(bare.rooms.size() == 2);
    Home::ShowDevice(bare, list, "light.desk");
    CHECK(bare.rooms.size() == 3 && bare.rooms[2].name == "Jai Room" && bare.rooms[2].lights == Ids{ "light.desk" });
    CHECK(Home::Follow(bare, list) == bare);
    // "None" for a room's sensor hides it, and the next one is not taken instead
    Home::HomeSetup noSensor = next;
    noSensor.rooms[0].temperature.clear();
    Home::KeepHidden(next, noSensor);
    CHECK(noSensor.hidden == Ids{ "sensor.bed_t" } && Home::Follow(noSensor, list).rooms[0].temperature.empty());
    // A heater's child lock is a setting of it, not a device of the home
    const std::string with = "deki\nA\ta\tA\nE\tswitch.heater_child_lock\tChild lock\t\t\t\nE\tclimate.heater\tHeater\t\t\t\n"
                             "E\tsensor.heater_battery\tBattery\t\tbattery\t%\nE\tswitch.plug\tPlug\ta\t\t\nM\tgrid\tsensor.x";
    const std::string display = R"({"entity_categories":{"0":"config","1":"diagnostic"},"entities":[
        {"ei":"switch.heater_child_lock","ec":0},{"ei":"climate.heater","pl":"tuya"},
        {"ei":"sensor.heater_battery","ec":1},{"ei":"switch.plug","ai":"a"}]})";
    const std::string plain = Home::WithoutHelpers(with, Home::JsonView::Parse(display));
    CHECK(plain == "deki\nA\ta\tA\nE\tclimate.heater\tHeater\t\t\t\nE\tswitch.plug\tPlug\ta\t\t\nM\tgrid\tsensor.x");
    CHECK(Home::WithoutHelpers(with, Home::JsonView::Parse("{}")) == with);

    // Searching does not mind accents or capitals, in the name or the room
    const Home::HomeList spanish("deki\nA\tjai\tHabitaci\xC3\xB3n\nE\tlight.cabecera\tL\xC3\xA1mpara de cabecera\tjai\t\t\n"
                                 "E\tlight.sofa\tSofa lamp\t\t\t\nE\tcover.nino\tPersiana NI\xC3\x91O\t\t\t");
    CHECK(spanish.Pick(Home::Use::Any, "lampara").size() == 1 && spanish.Pick(Home::Use::Any, "LAMP").size() == 2);
    CHECK(spanish.Pick(Home::Use::Any, "l\xC3\xA1mpara cabecera").size() == 1);
    CHECK(spanish.Pick(Home::Use::Any, "habitacion").size() == 1 && spanish.Pick(Home::Use::Any, "nino").size() == 1);
    CHECK(spanish.Pick(Home::Use::Any, "ni\xC3\xB1o").size() == 1 && spanish.Pick(Home::Use::Any, "xyz").empty());

    // What a first setup suggests follows the home from the start
    const Home::HomeSetup suggested = Home::Suggest(list);
    CHECK(suggested.follows && suggested.rooms.size() == 3 && suggested.rooms[0].area == "living");
    CHECK(Home::Follow(suggested, list) == suggested);
    // The panel as it comes, and as a reset has it: nothing of what somebody
    // arranged, and the same home
    const Home::HomeSetup came1st = Home::FirstSetup(list, "http://ha", "t");
    CHECK(came1st.Configured() && came1st.server == "http://ha" && came1st.token == "t" && came1st.follows);
    CHECK(came1st.rooms == suggested.rooms && came1st.hidden.empty() && Home::Follow(came1st, list) == came1st);
    CHECK(std::ranges::all_of(came1st.rooms, [](const Home::RoomPlan& r) { return r.order.empty(); }));

    // The shorter list has not all there is: nothing leaves for not being in it
    const Home::HomeList part("deki\n"
                              "A\tliving\tLiving Room\n"
                              "E\tlight.sofa\tSofa lamp\tliving\t\t\n"
                              "S\tshort");
    CHECK(!part.IsWhole());
    const Home::HomeSetup less = Home::Follow(next, part);
    CHECK(less.menu[2].devices == Ids{ "light.sofa", "camera.door" } && less.camera == "camera.door");
    CHECK(less.scenes.size() == 2);

    // A home where nothing has an area has no rooms: all is on its kind's page
    const Home::HomeList flat("deki\n"
                              "E\tlight.a\tA\t\t\t\n"
                              "E\tswitch.b\tB\t\t\t\n");
    Home::HomeSetup fresh;
    fresh.follows = true;
    const Home::HomeSetup none = Home::Follow(fresh, flat);
    CHECK(none.rooms.size() == 1 && none.rooms[0].name == "Home" && none.rooms[0].lights == Ids{ "light.a" });
    CHECK(none.loose == Ids{ "switch.b" } && Home::Follow(none, flat) == none);
    CHECK(Home::OfKind(none, Home::MenuPage::Kind::Plugs, {}).size() == 1);
}

// A line typed with a place in it, and the capitals of a phone's keyboard.
void TestTyping()
{
    using Home::LetterCase;
    using Home::TextEdit;
    using Case = LetterCase::Case;
    TextEdit edit;
    edit.Set("L\xC3\xA1mpara");
    CHECK(edit.At() == 8 && TextEdit::Count(edit.Text()) == 7);
    // Never into the middle of a letter
    edit.MoveTo(2);
    CHECK(edit.At() == 1);
    edit.MoveTo(3);
    edit.Erase();
    CHECK(edit.Text() == "Lmpara" && edit.At() == 1);
    edit.Insert("\xC3\xA1", 7);
    CHECK(edit.Text() == "L\xC3\xA1mpara" && edit.At() == 3);
    // No more than fit
    edit.Insert("x", 7);
    CHECK(edit.Text() == "L\xC3\xA1mpara" && edit.At() == 3);
    edit.MoveTo(0);
    edit.Erase();
    CHECK(edit.At() == 0 && edit.Text().size() == 8);
    // Another keyboard types at the end, and it goes to the place
    edit.Follow("L\xC3\xA1mparaZ", 20);
    CHECK(edit.Text() == "ZL\xC3\xA1mpara" && edit.At() == 1);
    edit.Follow("ZL\xC3\xA1mpar", 20);
    CHECK(edit.Text() == "L\xC3\xA1mpara" && edit.At() == 0);
    edit.Follow("Else", 20);
    CHECK(edit.Text() == "Else" && edit.At() == 4);

    LetterCase letters;
    letters.Start(true);
    edit.Set("");
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Once);
    edit.Insert("A", 20);
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Small);
    // One tap: the next letter only
    letters.Press();
    CHECK(letters.Now() == Case::Once);
    edit.Insert("B", 20);
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Small);
    // A slow second tap takes it back, a quick one keeps them all
    letters.Press();
    letters.Update(1.0f);
    letters.Press();
    CHECK(letters.Now() == Case::Small);
    letters.Update(1.0f);
    letters.Press();
    letters.Update(0.1f);
    letters.Press();
    CHECK(letters.Now() == Case::Locked);
    edit.Insert("C", 20);
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Locked);
    letters.Press();
    CHECK(letters.Now() == Case::Small);
    // A new sentence, but not a number with a dot
    edit.Set("Hi. ");
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Once);
    edit.Set("1.");
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Small);
    letters.Start(false);
    edit.Set("");
    letters.Typed(edit);
    CHECK(letters.Now() == Case::Small);
}

// What the panel says to Home Assistant for another name, against a home that
// answers: the last word on how a device is called is its friendly name.
void TestRenaming()
{
    using Home::JsonView;
    using Home::Renaming;
    const auto done = [](int id, const std::string& result)
    { return "{\"id\":" + std::to_string(id) + ",\"type\":\"result\",\"success\":true,\"result\":" + result + "}"; };
    const auto says = [](int id, const std::string& text)
    { return "{\"id\":" + std::to_string(id) + ",\"type\":\"event\",\"event\":{\"result\":\"" + text + "\"}}"; };
    const auto tell = [](Renaming& r, const std::string& text) { return r.Take(JsonView::Parse(text)); };
    const auto has = [](const std::string& text, std::string_view part)
    { return text.find(part) != std::string::npos; };

    // A lamp that is all its device is, which somebody named itself: the name
    // goes to the device, and its own, which would be said twice, goes away
    Renaming lamp("light.a", "Reading lamp");
    CHECK(has(lamp.Begin(), "entity_registry/get\""));
    CHECK(has(tell(lamp, done(1, R"({"device_id":"d1","name":"Bed Lamp 2"})")), "render_template"));
    CHECK(tell(lamp, done(2, "null")).empty());
    CHECK(has(tell(lamp, says(2, "deki\\nBed Bed Lamp 2\\nBed\\nlight.a\\nswitch.a_night\\nsensor.a")), "get_entries"));
    const std::string named = tell(lamp, done(3, R"({"light.a":{"original_name":"Light"},
        "switch.a_night":{"original_name":"Night"},"sensor.a":{"original_name":"Power"}})"));
    CHECK(has(named, "device_registry/update") && has(named, "Reading lamp") && has(named, "\"id\":4"));
    const std::string cleared = tell(lamp, done(4, "{}"));
    CHECK(has(cleared, "\"name\":null") && has(cleared, "\"id\":5"));
    CHECK(has(tell(lamp, done(5, "{}")), "friendly_name"));
    CHECK(tell(lamp, done(6, "null")).empty() && !lamp.Done());
    // Still the old one for a moment
    CHECK(tell(lamp, says(6, "deki\\nBed Bed Lamp 2\\n")).empty() && !lamp.Done());
    CHECK(tell(lamp, says(6, "deki\\nReading lamp\\n")).empty() && lamp.Done() && lamp.Why().empty());

    // Home Assistant adds what kind it is: "Lamp Light"
    Renaming kind("light.a", "Lamp");
    kind.Begin();
    tell(kind, done(1, R"({"device_id":"d1","name":null})"));
    tell(kind, says(2, "deki\\nBed Light\\nBed\\nlight.a"));
    CHECK(has(tell(kind, done(3, R"({"light.a":{"original_name":"Light"}})")), "device_registry/update"));
    CHECK(has(tell(kind, done(4, "{}")), "friendly_name"));
    CHECK(has(tell(kind, says(5, "deki\\nLamp Light\\n")), "\"name\":\"\""));
    CHECK(tell(kind, done(6, "{}")).empty() && kind.Done());

    // One of two sockets: itself, without the device's name in front
    Renaming left("switch.left", "Plug Heater");
    left.Begin();
    tell(left, done(1, R"({"device_id":"d2","name":null})"));
    tell(left, says(2, "deki\\nPlug Left\\nPlug\\nswitch.left\\nswitch.right"));
    const std::string one =
        tell(left, done(3, R"({"switch.left":{"original_name":"Left"},"switch.right":{"original_name":"Right"}})"));
    CHECK(has(one, "entity_registry/update") && has(one, "Plug Heater"));
    tell(left, done(4, "{}"));
    const std::string shorter = tell(left, says(5, "deki\\nPlug Plug Heater\\n"));
    CHECK(has(shorter, "\"name\":\"Heater\""));
    CHECK(tell(left, done(6, "{}")).empty() && left.Done());

    // An older home, where a device's name is no part of it, and no word of it
    // for a while
    Renaming old("light.a", "Lamp");
    old.Begin();
    tell(old, done(1, R"({"device_id":"d1","name":null})"));
    tell(old, says(2, "deki\\nCeiling\\nBed\\nlight.a"));
    tell(old, done(3, R"({"light.a":{"original_name":"Ceiling"}})"));
    tell(old, done(4, "{}"));
    CHECK(has(old.Waited(), "\"name\":\"Lamp\""));
    CHECK(tell(old, done(6, "{}")).empty() && old.Done());

    // No device at all, and somebody who may not
    Renaming helper("switch.helper", "Party");
    helper.Begin();
    CHECK(has(tell(helper, done(1, R"({"device_id":null,"name":null})")), "\"name\":\"Party\""));
    CHECK(tell(helper, done(2, "{}")).empty() && helper.Done());
    Renaming guest("light.a", "Lamp");
    guest.Begin();
    CHECK(tell(guest, R"({"id":1,"type":"result","success":false,"error":{"code":"unauthorized"}})").empty());
    CHECK(guest.Why().starts_with("Only an administrator") && !guest.Done());
}

// Tiles moved and made larger with a finger.
void TestArranging()
{
    using namespace Home;
    using Strings = std::vector<std::string>;
    Strings all{ "a", "x", "b", "c", "y" };
    // c, a, b of those that show; x and y stay
    Reorder(all, { 3, 0, 2 });
    CHECK(all == Strings({ "c", "x", "a", "b", "y" }));
    Reorder(all, {});
    CHECK(all.size() == 5);

    CHECK(Pulled(TileSize::Small, 0, 0) == TileSize::Small && Pulled(TileSize::Small, 1, 0) == TileSize::Wide);
    CHECK(Pulled(TileSize::Small, 0, 1) == TileSize::Tall && Pulled(TileSize::Tall, 1, 0) == TileSize::Big);
    CHECK(Pulled(TileSize::Big, -1, 0) == TileSize::Tall && Pulled(TileSize::Tall, 0, -1) == TileSize::Small);
    CHECK(Pulled(TileSize::Small, 1, 1) == TileSize::Big && Pulled(TileSize::Wide, 0, 1) == TileSize::Big);
    CHECK(Pulled(TileSize::Wide, -1, 0) == TileSize::Small && Pulled(TileSize::Wide, 1, 0) == TileSize::Wide);
    CHECK(Pulled(TileSize::Big, 0, -1) == TileSize::Wide && Pulled(TileSize::Big, -1, -1) == TileSize::Small);
    CHECK(Pulled(TileSize::Big, 2, 2) == TileSize::Big);

    // Four across, and a large one first
    const std::vector<TileSize> sizes{ TileSize::Big, TileSize::Small, TileSize::Small, TileSize::Small };
    const std::vector<Cell> cells = Pack(sizes, 4);
    CHECK(PlaceAt(cells, 1, 1, 1) == 0 && PlaceAt(cells, 1, 0, 3) == 2);
    // In no tile: after what is before it
    CHECK(PlaceAt(cells, 0, 5, 0) == 3 && PlaceAt({}, 0, 1, 1) == 0);

    HomeSetup setup = Sample();
    const auto keys = [&setup]
    {
        std::string out;
        for (const Spot& spot : InRoom(setup, 0))
        {
            out += std::string(KeyOf(spot)) + (spot.size == TileSize::Big ? "! " : " ");
        }
        return out;
    };
    CHECK(keys().starts_with("all.lights light.a light.b climate.k"));
    setup.rooms[0].size = TileSize::Wide;
    setup.rooms[0].order = { "light.b", "climate.k", "all.lights" };
    setup.rooms[0].sizes = { { "climate.k", TileSize::Big } };
    // What nobody moved comes after those
    CHECK(keys().starts_with("light.b climate.k! all.lights light.a"));
    CHECK(FromJson(JsonView::Parse(ToJson(setup))) == setup);

    // A room can be larger than the others, and then needs two rows at once
    const TileGrid rooms =
        TileGrid::Of({ .rooms = true, .sizes = { TileSize::Big, TileSize::Small, TileSize::Small } });
    CHECK(rooms.bands == 2 && rooms.columns == 3 && rooms.rows == 2);
    CHECK(TileGrid::Of({ .rooms = true, .sizes = { TileSize::Wide, TileSize::Small } }).bands == 1);

    // Home Assistant's news leaves all that as it is
    const HomeList list("deki\nA\tliving\tLiving Room\nE\tlight.sofa\tSofa lamp\tliving\t\t\n");
    HomeSetup ours = Follow(HomeSetup{}, list);
    CHECK(ours.rooms.size() == 1);
    ours.rooms[0].size = TileSize::Big;
    ours.rooms[0].order = { "light.sofa" };
    ours.rooms[0].sizes = { { "light.sofa", TileSize::Wide } };
    CHECK(Follow(ours, list).rooms == ours.rooms);
}

void TestNames()
{
    CHECK(Home::DetailsOf({ .ids = { "light.a" } }, {}).kind == "Light");
    // A room or a page changes under the screen as it is; a card does not
    Home::HomeSetup other;
    other.server = "http://home";
    other.media = "media_player.a";
    Home::HomeSetup rooms = other;
    rooms.rooms = { { .name = "Attic", .floor = {}, .lights = {}, .climate = {}, .temperature = {}, .humidity = {} } };
    rooms.menu = { { .kind = Home::MenuPage::Kind::Home } };
    CHECK(Home::SameTop(other, rooms));
    rooms.lock = "lock.front";
    CHECK(!Home::SameTop(other, rooms));
    using Home::WithoutKind;
    // Home Assistant adds the kind where a device has nothing else to say
    CHECK(WithoutKind("L\xC3\xA1mpara de cabecera  Light", "light.lamp") == "L\xC3\xA1mpara de cabecera");
    CHECK(WithoutKind("Bedside lamp Light", "light.lamp") == "Bedside lamp");
    CHECK(WithoutKind("Blinds Curtain", "cover.blinds") == "Blinds Curtain");
    CHECK(WithoutKind("Left blinds Curtain", "cover.blinds") == "Left blinds");
    // What somebody called it themselves stays
    CHECK(WithoutKind("Living room fan", "fan.living") == "Living room fan");
    Home::Entities named;
    named["fan.a"] = { .state = "off", .name = "Living room" };
    named["fan.b"] = { .state = "off", .name = "Living room fan" };
    CHECK(Home::ThingOf(Home::Spot{ .ids = { "fan.a" }, .room = "Living room", .roomAt = 0 }, named, {}).name == "Fan");
    CHECK(Home::ThingOf(Home::Spot{ .ids = { "fan.b" }, .room = "Living room", .roomAt = 0 }, named, {}).name == "Fan");
    // The ways into a room
    Home::RoomPlan garden{
        .name = "Garden", .floor = {}, .lights = {}, .climate = {}, .temperature = {}, .humidity = {}
    };
    garden.devices = { "cover.gate", "cover.pergola", "lock.shed" };
    named["cover.gate"] = { .state = "closed", .name = "Gate", .cls = "gate" };
    named["cover.pergola"] = { .state = "open", .name = "Pergola", .cls = "shade" };
    named["lock.shed"] = { .state = "locked", .name = "Shed" };
    CHECK(Home::StateOf(garden, named).ways == 2 && Home::StateOf(garden, named).way.empty());
    named["cover.gate"].state = "unavailable";
    CHECK(Home::StateOf(garden, named).ways == 1 && Home::StateOf(garden, named).way.empty());
    named["cover.gate"].state = "open";
    CHECK(Home::StateOf(garden, named).way == "Gate open");
    named["lock.shed"].state = "unlocked";
    CHECK(Home::StateOf(garden, named).way == "2 open" && Home::StateOf(garden, named).waysOpen == 2);
    // Not what is a name of its own, nor another kind's word
    CHECK(WithoutKind("Night Light", "light.night") == "Night Light");
    CHECK(WithoutKind("Hall light switch", "light.hall") == "Hall light switch");
    CHECK(WithoutKind("Light", "light.a") == "Light" && WithoutKind("", "light.a").empty());
    CHECK(Home::NameDeviceMessage(2, "abc", "Bed \"lamp\"") ==
          "{\"id\":2,\"type\":\"config/device_registry/update\",\"device_id\":\"abc\",\"name_by_user\":\"Bed \\\"lamp\\\"\"}");
}

int main()
{
    TestJson();
    TestFrames();
    TestAddress();
    TestSetup();
    TestMenu();
    TestThings();
    TestPlaces();
    TestPanelMenu();
    TestTileFill();
    TestTileGrid();
    TestHomePage();
    TestDetails();
    TestOpenings();
    TestPainter();
    TestShineThrough();
    TestKept();
    TestCan();
    TestStates();
    TestCalls();
    TestColours();
    TestMoreDevices();
    TestLists();
    TestReach();
    TestLinkWatch();
    TestForecast();
    TestMjpeg();
    TestPlainJpeg();
    TestEnergy();
    TestAnswers();
    TestSteps();
    TestFind();
    TestList();
    TestMeters();
    TestWords();
    TestArt();
    TestScreen();
    TestBlend();
    TestPhoto();
    TestWallPhoto();
    TestMediaFolder();
    TestCodes();
    TestPictures();
    TestClock();
    TestAsked();
    TestLink();
    TestSilence();
    TestGlides();
    TestTravels();
    TestBlindsByHand();
    TestLetGo();
    TestNewDevices();
    TestNames();
    TestTyping();
    TestRenaming();
    TestArranging();
    TestFollow();
    TestWarnings();
    TestTheme();
    TestGlaze();
    TestGlazeCuts();
    TestScaledPart();
    std::printf("%d checks, %d failed\n", s_Checked, s_Failed);
    return s_Failed == 0 ? 0 : 1;
}
