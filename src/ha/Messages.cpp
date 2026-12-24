#include "ha/Messages.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>

namespace Home
{

namespace
{
constexpr std::string_view kNoteKey = "deki_home_panel.blinds";

std::string List(const std::vector<std::string>& items)
{
    std::string out = "[";
    for (const std::string& item : items)
    {
        out += (out.size() > 1 ? "," : "") + JsonQuote(item);
    }
    return out + "]";
}

std::string Start(int id, std::string_view type)
{
    return std::format("{{\"id\":{},\"type\":\"{}\"", id, type);
}
}

// On one line: Home Assistant keeps the line breaks of a template.
// Both lists differ only in which devices are on them. The floors are asked for
// their rooms: floor_id() knows a room by its name only, not by its id.
#define HOME_LIST(WHICH)                                                                                              \
    "deki\n"                                                                                                          \
    "{%- for f in floors() %}{{ '\\nF\\t' ~ f ~ '\\t' ~ floor_name(f) }}"                                             \
    "{%- for a in floor_areas(f) %}{{ '\\nL\\t' ~ a ~ '\\t' ~ f }}{% endfor -%}{% endfor -%}"                         \
    "{%- for a in areas() %}{{ '\\nA\\t' ~ a ~ '\\t' ~ area_name(a) }}{% endfor -%}"                                  \
    "{%- for s in states if (" WHICH ") and not is_hidden_entity(s.entity_id) -%}"                                    \
    "{{ '\\nE\\t' ~ s.entity_id ~ '\\t' ~ s.name ~ '\\t' ~ (area_id(s.entity_id) or '') ~ '\\t' ~ "                   \
    "(s.attributes.get('device_class') or '') ~ '\\t' ~ (s.attributes.get('unit_of_measurement') or "                 \
    "('pauses' if s.domain == 'media_player' and "                                                                    \
    "(s.attributes.get('supported_features') or 0) | bitwise_and(1) else '')) }}"                                     \
    "{%- endfor -%}"

const std::string_view kListTemplate =
    HOME_LIST("s.domain in ['light','climate','cover','media_player','weather','vacuum','lock','camera','scene',"
              "'script','switch','fan','input_boolean','humidifier','water_heater','sensor','binary_sensor','button',"
              "'input_button','alarm_control_panel','person','lawn_mower','valve','siren','number','input_number',"
              "'select','input_select','counter','update','automation','calendar','todo'] or (s.domain == "
              "'event' and s.attributes.get('device_class') == 'doorbell')");

const std::string_view kShortListTemplate =
    HOME_LIST("s.domain in ['light','climate','cover','media_player','weather','vacuum','lock','camera','scene',"
              "'script','switch','fan','input_boolean','humidifier','water_heater'] or (s.domain == 'sensor' and "
              "s.attributes.get('device_class') in ['temperature','humidity','power','energy']) or (s.domain == "
              "'binary_sensor' and s.attributes.get('device_class') in ['door','window','garage_door','moisture',"
              "'smoke','gas','carbon_monoxide','occupancy','motion','sound',none]) or (s.domain == 'event' and "
              "s.attributes.get('device_class') == "
              "'doorbell')");

#undef HOME_LIST

const std::string_view kDayTemplate =
    "deki {{ today_at('00:00').isoformat() }} {{ now().replace(minute=0, second=0, microsecond=0).isoformat() }} "
    "{{ now().hour }}";

const std::string_view kTimeTemplate =
    "deki {{ now().utcoffset().total_seconds() | int }} {{ as_timestamp(now()) | int }}";

std::optional<ServerTime> ReadServerTime(std::string_view text)
{
    constexpr std::string_view kStart = "deki ";
    if (!text.starts_with(kStart))
    {
        return std::nullopt;
    }
    ServerTime time;
    const char* const end = text.data() + text.size();
    const std::from_chars_result offset = std::from_chars(text.data() + kStart.size(), end, time.offset);
    if (offset.ec != std::errc{} || offset.ptr == end || *offset.ptr != ' ')
    {
        return std::nullopt;
    }
    const std::from_chars_result now = std::from_chars(offset.ptr + 1, end, time.now);
    // No place is further from Greenwich than 14 hours
    constexpr int kMost = 14 * 3600;
    if (now.ec != std::errc{} || now.ptr != end || std::abs(time.offset) > kMost)
    {
        return std::nullopt;
    }
    return time;
}

ServiceCall LightsOn(const std::vector<std::string>& lights, std::optional<int> percent, std::optional<int> kelvin,
                     std::optional<Swatch> colour)
{
    ServiceCall call{ .domain = "light", .service = "turn_on", .entities = lights, .data = {} };
    if (percent)
    {
        call.data = std::format("\"brightness_pct\":{}", std::clamp(*percent, 1, 100));
    }
    if (colour)
    {
        call.data += std::format("{}\"hs_color\":[{},{}]", call.data.empty() ? "" : ",", std::clamp(colour->hue, 0, 360),
                                 std::clamp(colour->saturation, 0, 100));
    }
    else if (kelvin)
    {
        call.data += std::format("{}\"color_temp_kelvin\":{}", call.data.empty() ? "" : ",", *kelvin);
    }
    return call;
}

ServiceCall LightsOff(const std::vector<std::string>& lights)
{
    return { .domain = "light", .service = "turn_off", .entities = lights, .data = {} };
}

ServiceCall SetTemperature(const std::string& climate, float degrees)
{
    ServiceCall call = Plain(climate, "set_temperature");
    call.data = std::format("\"temperature\":{:.1f}", degrees);
    return call;
}

ServiceCall SetMode(const std::string& climate, std::string_view mode)
{
    ServiceCall call = Plain(climate, "set_hvac_mode");
    call.data = "\"hvac_mode\":" + JsonQuote(mode);
    return call;
}

ServiceCall RunScene(const std::string& scene)
{
    return Plain(scene, "turn_on");
}

ServiceCall Plain(const std::string& entity, std::string_view service)
{
    return { .domain = std::string(DomainOf(entity)), .service = std::string(service), .entities = { entity }, .data = {} };
}

std::string AuthMessage(const std::string& token)
{
    return "{\"type\":\"auth\",\"access_token\":" + JsonQuote(token) + "}";
}

std::string NewKeyMessage(int id, const std::string& name)
{
    return Start(id, "auth/long_lived_access_token") + ",\"client_name\":" + JsonQuote(name) + ",\"lifespan\":3650}";
}

std::string CallMessage(int id, const ServiceCall& call)
{
    return Start(id, "call_service") + ",\"domain\":" + JsonQuote(call.domain) + ",\"service\":" +
           JsonQuote(call.service) + ",\"target\":{\"entity_id\":" + List(call.entities) + "},\"service_data\":{" +
           call.data + "}}";
}

std::string SubscribeMessage(int id, const std::vector<std::string>& entities)
{
    return Start(id, "subscribe_entities") + ",\"entity_ids\":" + List(entities) + "}";
}

std::string UnsubscribeMessage(int id, int subscription)
{
    return Start(id, "unsubscribe_events") + std::format(",\"subscription\":{}}}", subscription);
}

std::string EventsMessage(int id, std::string_view kind)
{
    return Start(id, "subscribe_events") + ",\"event_type\":" + JsonQuote(kind) + "}";
}

std::string TemplateMessage(int id, std::string_view text)
{
    return Start(id, "render_template") + ",\"report_errors\":true,\"template\":" + JsonQuote(text) + "}";
}

std::string EnergyChoiceMessage(int id)
{
    return Start(id, "energy/get_prefs") + "}";
}

std::string ReadNoteMessage(int id)
{
    return Start(id, "frontend/get_user_data") + ",\"key\":" + JsonQuote(kNoteKey) + "}";
}

std::string WriteNoteMessage(int id, std::string_view text)
{
    return Start(id, "frontend/set_user_data") + ",\"key\":" + JsonQuote(kNoteKey) + ",\"value\":" + JsonQuote(text) +
           "}";
}

std::string WhichDeviceMessage(int id, std::string_view entity)
{
    return Start(id, "config/entity_registry/get") + ",\"entity_id\":" + JsonQuote(entity) + "}";
}

std::string NameDeviceMessage(int id, std::string_view device, std::string_view name)
{
    return Start(id, "config/device_registry/update") + ",\"device_id\":" + JsonQuote(device) +
           ",\"name_by_user\":" + JsonQuote(name) + "}";
}

std::string WhichDevicesMessage(int id, const std::vector<std::string>& entities)
{
    return Start(id, "config/entity_registry/get_entries") + ",\"entity_ids\":" + List(entities) + "}";
}

std::string NameEntityMessage(int id, std::string_view entity, std::optional<std::string_view> name)
{
    return Start(id, "config/entity_registry/update") + ",\"entity_id\":" + JsonQuote(entity) +
           ",\"name\":" + (name ? JsonQuote(*name) : std::string("null")) + "}";
}

std::string HelpersMessage(int id)
{
    return Start(id, "config/entity_registry/list_for_display") + "}";
}

std::string ConfigMessage(int id)
{
    return Start(id, "get_config") + "}";
}

std::string EnergyChoice(const JsonView& prefs)
{
    std::string out;
    const auto line = [&out](std::string_view what, const JsonView& meter)
    {
        if (const std::string id = meter.Text(); IsMeterId(id))
        {
            out += std::format("\nM\t{}\t{}", what, id);
        }
    };
    bool simple = true;
    JsonView gridPower;
    JsonView housePower;
    prefs["energy_sources"].ForEachItem(
        [&](const JsonView& source)
        {
            const std::string type = source["type"].Text();
            if (type == "grid")
            {
                // As it is now, and as it was before 2026
                line("grid", source["stat_energy_from"]);
                line("returned", source["stat_energy_to"]);
                source["flow_from"].ForEachItem([&](const JsonView& flow) { line("grid", flow["stat_energy_from"]); });
                source["flow_to"].ForEachItem([&](const JsonView& flow) { line("returned", flow["stat_energy_to"]); });
                // Two connections: neither says what the house uses
                simple = simple && gridPower.Text().empty();
                gridPower = source["stat_rate"];
            }
            else if (type == "solar")
            {
                line("solar", source["stat_energy_from"]);
                simple = false;
            }
            else if (type == "battery")
            {
                simple = false;
            }
            else if (type == "home")
            {
                housePower = source["stat_rate"];
            }
        });
    // What comes from the grid is what the house uses where nothing else feeds it
    line("power", !housePower.Text().empty() || !simple ? housePower : gridPower);
    return out;
}

std::string StatisticsMessage(int id, const std::vector<std::string>& meters, const std::string& start,
                              std::string_view period)
{
    return Start(id, "recorder/statistics_during_period") + ",\"start_time\":" + JsonQuote(start) +
           ",\"statistic_ids\":" + List(meters) + ",\"period\":" + JsonQuote(period) +
           ",\"types\":[\"change\"],\"units\":{\"energy\":\"kWh\"}}";
}

EnergyDay ReadEnergy(const HomeSetup& setup, const JsonView& hours, const JsonView& steps, double dayStart, int hour)
{
    constexpr double kHourMs = 3600.0 * 1000.0;
    EnergyDay day;
    day.hour = std::clamp(hour, 0, 23);
    const auto readOne = [&](const std::string& meter, std::array<float, 24>& out)
    {
        const auto add = [&](const JsonView& row, double from) -> double
        {
            const std::optional<double> start = row["start"].Number();
            const std::optional<double> change = row["change"].Number();
            if (!start || !change || *start < from)
            {
                return from;
            }
            const int h = static_cast<int>((*start - dayStart) / kHourMs);
            if (*start >= dayStart && h < 24)
            {
                // A meter put back to nothing counts down for a moment
                out[static_cast<size_t>(h)] += std::max(0.0f, static_cast<float>(*change));
            }
            return row["end"].Number().value_or(*start);
        };
        double counted = dayStart;
        hours[meter].ForEachItem([&](const JsonView& row) { counted = add(row, counted); });
        steps[meter].ForEachItem([&](const JsonView& row) { add(row, counted); });
    };
    const auto read = [&](const std::string& meters, std::array<float, 24>& out)
    {
        for (const std::string& meter : MetersOf(meters))
        {
            readOne(meter, out);
        }
    };
    read(setup.grid, day.grid);
    read(setup.solar, day.solar);
    read(setup.returned, day.returned);
    return day;
}

}
