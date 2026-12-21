#include "live/LiveThings.h"

#include "ha/Can.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace Home
{

namespace
{
constexpr float kSendSeconds = 0.25f;
constexpr float kHoldSeconds = 2.0f;
}

const Entity* LiveThings::Find(std::string_view id) const
{
    const auto it = m_Shown.find(id);
    return it != m_Shown.end() ? &it->second : nullptr;
}

bool LiveThings::Take(const HomeLink::News& news)
{
    bool changed = false;
    for (const auto& [id, entity] : news.entities)
    {
        if (!entity.modes.empty() && entity.Available() && entity.state != "off")
        {
            m_Modes.insert_or_assign(id, entity.state);
        }
        const auto held = m_Held.find(id);
        if (held != m_Held.end() && !(held->second.quick && m_Shown[id].state == entity.state) && entity.Available())
        {
            held->second.real = entity;
            // A blind on its way to where it was set: that takes its time
            if (entity.state == "opening" || entity.state == "closing")
            {
                held->second.left = kHoldSeconds;
            }
            continue;
        }
        if (held != m_Held.end())
        {
            m_Held.erase(held);
        }
        if (m_Travels.Take(id, entity))
        {
            continue;
        }
        const auto shown = m_Shown.find(id);
        if (shown == m_Shown.end())
        {
            m_Shown.emplace(id, entity);
        }
        else
        {
            shown->second = m_Glides.Take(id, shown->second, entity);
        }
        changed = true;
    }
    if (news.refused)
    {
        // It did not happen: the panel shows what is
        for (auto& [id, held] : m_Held)
        {
            m_Shown.insert_or_assign(id, std::move(held.real));
        }
        changed |= !m_Held.empty();
        m_Held.clear();
        for (auto& [id, real] : m_Travels.Refused())
        {
            m_Shown.insert_or_assign(id, std::move(real));
            changed = true;
        }
    }
    return changed;
}

bool LiveThings::Update(float seconds)
{
    for (auto& [key, due] : m_Dues)
    {
        due.left = std::max(0.0f, due.left - seconds);
        if (due.waits && due.left == 0.0f)
        {
            m_Link->Call(std::exchange(due.call, {}));
            due.waits = false;
            due.left = kSendSeconds;
        }
    }
    bool changed = m_Glides.Update(seconds, m_Shown);
    changed |= m_Travels.Update(seconds, m_Shown);
    for (const auto& [id, real] : m_Travels.Late())
    {
        Entity& shown = m_Shown[id];
        shown = m_Glides.Take(id, shown, real);
        changed = true;
    }
    for (auto it = m_Held.begin(); it != m_Held.end();)
    {
        it->second.left -= seconds;
        if (it->second.left > 0.0f)
        {
            ++it;
            continue;
        }
        if (it->second.was)
        {
            // Nobody said that the finger let go
            const std::string id = it->first;
            ++it;
            Settle(id);
            changed = true;
            continue;
        }
        Entity& shown = m_Shown[it->first];
        changed |= shown != it->second.real;
        shown = m_Glides.Take(it->first, shown, it->second.real);
        it = m_Held.erase(it);
    }
    return changed;
}

const Entity& LiveThings::RealOf(const std::string& id, const Entity& shown) const
{
    if (const auto held = m_Held.find(id); held != m_Held.end())
    {
        return held->second.real;
    }
    if (const Entity* real = m_Travels.Real(id))
    {
        return *real;
    }
    // Of one on its way, where Home Assistant has it
    const Entity* real = m_Glides.Real(id);
    return real ? *real : shown;
}

void LiveThings::Hold(const std::string& id, bool quick, const std::function<void(Entity&)>& change)
{
    const auto shown = m_Shown.find(id);
    if (shown == m_Shown.end() || !shown->second.Available())
    {
        return;
    }
    Held& held = m_Held.try_emplace(id, Held{ .real = RealOf(id, shown->second) }).first->second;
    held.left = kHoldSeconds;
    held.quick = quick;
    m_Glides.Drop(id);
    m_Travels.Drop(id);
    change(shown->second);
}

void LiveThings::Send(const std::string& key, ServiceCall call)
{
    Due& due = m_Dues[key];
    if (due.left == 0.0f)
    {
        m_Link->Call(std::move(call));
        due.waits = false;
        due.left = kSendSeconds;
        return;
    }
    due.call = std::move(call);
    due.waits = true;
}

void LiveThings::Switch(const std::vector<std::string>& ids, bool on)
{
    if (ids.empty())
    {
        return;
    }
    const std::string_view domain = DomainOf(ids.front());
    const Entity* heater = domain == "water_heater" ? Find(ids.front()) : nullptr;
    // A water heater with a way of heating that is "off" is turned off with that
    const bool byMode = domain == "climate" || (heater && std::ranges::contains(heater->modes, std::string("off")));
    if (byMode)
    {
        const Entity* climate = Find(ids.front());
        const auto last = m_Modes.find(ids.front());
        const std::string mode = !on       ? std::string("off")
                                 : climate ? ModeToStart(*climate, last != m_Modes.end() ? last->second : std::string())
                                           : std::string();
        if (!mode.empty())
        {
            SetMode(ids.front(), mode);
        }
        return;
    }
    ServiceCall call = Plain(ids.front(), on ? "turn_on" : "turn_off");
    call.entities = ids;
    // What was still to be sent is from before
    m_Dues.erase(ids.front());
    m_Link->Call(std::move(call));
    for (const std::string& id : ids)
    {
        Hold(id, true, [on](Entity& e) { e.state = on ? "on" : "off"; });
    }
}

void LiveThings::SetLevel(const std::vector<std::string>& ids, Level level, float percent)
{
    if (ids.empty())
    {
        return;
    }
    const std::string& id = ids.front();
    const int whole = std::clamp(static_cast<int>(std::lround(percent)), 0, 100);
    switch (level)
    {
        case Level::Light:
        {
            // Of several, those that are on; all of them when none is
            std::vector<std::string> lit;
            std::ranges::copy_if(ids, std::back_inserter(lit),
                                 [this](const std::string& one)
                                 {
                                     const Entity* light = Find(one);
                                     return light && light->state == "on";
                                 });
            const std::vector<std::string>& lights = lit.empty() ? ids : lit;
            const int least = std::max(1, whole);
            Send(id, LightsOn(lights, least, std::nullopt));
            for (const std::string& one : lights)
            {
                Hold(one, false,
                     [least](Entity& e)
                     {
                         e.state = "on";
                         e.brightness = static_cast<float>(least) * 2.55f;
                     });
            }
            break;
        }
        case Level::Speed:
            Send(id, SetSpeed(id, whole));
            Hold(id, false,
                 [whole](Entity& e)
                 {
                     e.state = whole > 0 ? "on" : "off";
                     e.speed = static_cast<float>(whole);
                 });
            break;
        case Level::Open:
            if (const Entity* cover = Find(id); cover && cover->Available() && cover->position)
            {
                const auto held = m_Held.find(id);
                const std::optional<float> was =
                    held != m_Held.end() && held->second.was ? held->second.was : cover->position;
                Hold(id, false, [whole](Entity& e) { e.position = static_cast<float>(whole); });
                m_Held[id].was = was;
            }
            break;
        case Level::Tilt:
            Send(id + " tilt", SetTilt(id, whole));
            Hold(id, false, [whole](Entity& e) { e.tilt = static_cast<float>(whole); });
            break;
        case Level::Volume:
            Send(id, SetVolume(id, whole));
            Hold(id, false, [whole](Entity& e) { e.volume = static_cast<float>(whole) / 100.0f; });
            break;
        case Level::Number:
            if (const Entity* number = Find(id))
            {
                const float value = NumberAt(*number, percent);
                ServiceCall call = Plain(id, "set_value");
                call.data = std::format("\"value\":{}", value);
                Send(id, std::move(call));
                Hold(id, false, [value](Entity& e) { e.state = std::format("{}", value); });
            }
            break;
        case Level::Humidity:
            if (const Entity* humidifier = Find(id))
            {
                const int value = HumidityAt(*humidifier, percent);
                ServiceCall call = Plain(id, "set_humidity");
                call.data = std::format("\"humidity\":{}", value);
                Send(id, std::move(call));
                Hold(id, false, [value](Entity& e) { e.wanted = static_cast<float>(value); });
            }
            break;
    }
}

void LiveThings::SetTone(const std::vector<std::string>& ids, int tone)
{
    if (ids.empty())
    {
        return;
    }
    const int kelvin = kToneKelvin[std::clamp(tone, 0, 2)];
    std::vector<std::string> lights;
    std::ranges::copy_if(ids, std::back_inserter(lights),
                         [this](const std::string& one)
                         {
                             const Entity* light = Find(one);
                             return light && light->colours;
                         });
    if (lights.empty())
    {
        return;
    }
    m_Link->Call(LightsOn(lights, std::nullopt, kelvin));
    for (const std::string& one : lights)
    {
        Hold(one, false,
             [kelvin](Entity& e)
             {
                 e.state = "on";
                 e.kelvin = static_cast<float>(kelvin);
                 e.colourMode = "color_temp";
             });
    }
}

void LiveThings::SetSwatch(const std::vector<std::string>& ids, int swatch)
{
    if (ids.empty() || swatch < 0 || swatch >= kSwatchCount)
    {
        return;
    }
    const Swatch& picked = kSwatches[swatch];
    std::vector<std::string> lights;
    std::ranges::copy_if(ids, std::back_inserter(lights),
                         [this](const std::string& one)
                         {
                             const Entity* light = Find(one);
                             return light && light->tints;
                         });
    if (lights.empty())
    {
        return;
    }
    m_Link->Call(LightsOn(lights, std::nullopt, std::nullopt,
                          HueColour{ .hue = picked.hue, .saturation = picked.saturation }));
    for (const std::string& one : lights)
    {
        Hold(one, false,
             [picked](Entity& e)
             {
                 e.state = "on";
                 e.colourMode = "hs";
                 e.hue = static_cast<float>(picked.hue);
                 e.saturation = static_cast<float>(picked.saturation);
             });
    }
}

void LiveThings::SetTarget(const std::string& id, float degrees)
{
    Send(id, SetTemperature(id, degrees));
    Hold(id, false, [degrees](Entity& e) { e.target = degrees; });
}

void LiveThings::SetMode(const std::string& id, const std::string& mode)
{
    std::optional<ServiceCall> call = ChooseCall(id, mode);
    if (!call)
    {
        return;
    }
    m_Dues.erase(id);
    m_Link->Call(*std::move(call));
    const std::string_view domain = DomainOf(id);
    // What it does then, it says itself
    Hold(id, true,
         [&mode, domain](Entity& e)
         {
             if (domain == "humidifier" || domain == "media_player")
             {
                 e.option = mode;
                 return;
             }
             e.state = mode;
             e.action.clear();
         });
}

void LiveThings::MoveBlind(const std::string& id, Move move, ServiceCall call)
{
    const auto shown = m_Shown.find(id);
    // Its slats are another way than its position
    if (move != Move::Stop && shown != m_Shown.end() && !call.service.contains("tilt"))
    {
        Go(id, move == Move::Open ? 100.0f : 0.0f, std::move(call));
        return;
    }
    m_Link->Call(std::move(call));
    if (move == Move::Stop && shown != m_Shown.end())
    {
        m_Travels.Stop(id, shown->second);
    }
}

void LiveThings::Go(const std::string& id, float to, ServiceCall call)
{
    m_Dues.erase(id);
    m_Link->Call(std::move(call));
    Entity& shown = m_Shown[id];
    const Entity real = RealOf(id, shown);
    if (const auto held = m_Held.find(id); held != m_Held.end())
    {
        // It is not where the finger is: it goes from where it was
        shown.position = held->second.was ? held->second.was : shown.position;
        m_Held.erase(held);
    }
    m_Glides.Drop(id);
    m_Travels.Start(id, shown, real, to);
}

void LiveThings::Settle(const std::string& id)
{
    const auto held = m_Held.find(id);
    if (held == m_Held.end() || !held->second.was)
    {
        return;
    }
    const Entity& shown = m_Shown[id];
    const float to = shown.position.value_or(*held->second.was);
    if (std::optional<ServiceCall> call = SetCover(id, shown, static_cast<int>(std::lround(to))))
    {
        Go(id, to, *std::move(call));
    }
}

void LiveThings::Do(const std::string& id, Act act)
{
    const Entity* e = Find(id);
    if (!e)
    {
        return;
    }
    const std::string_view domain = DomainOf(id);
    if (act == Act::Open || act == Act::Stop || act == Act::Close)
    {
        if (domain == "valve")
        {
            m_Link->Call(Plain(id, act == Act::Open ? "open_valve" : "close_valve"));
        }
        else
        {
            const Move move = act == Act::Open ? Move::Open : act == Act::Stop ? Move::Stop : Move::Close;
            if (std::optional<ServiceCall> call = MoveCover(id, *e, move))
            {
                MoveBlind(id, move, *std::move(call));
            }
        }
        return;
    }
    switch (act)
    {
        case Act::Back: m_Link->Call(PlayerCall(id, *e, "media_previous_track")); break;
        case Act::Next: m_Link->Call(PlayerCall(id, *e, "media_next_track")); break;
        case Act::Play: m_Link->Call(PlayerCall(id, *e, "media_play")); break;
        case Act::Pause: m_Link->Call(PlayerCall(id, *e, "media_pause")); break;
        case Act::Clean: m_Link->Call(Plain(id, "start")); break;
        case Act::Rest: m_Link->Call(Plain(id, "pause")); break;
        case Act::GoHome: m_Link->Call(Plain(id, "return_to_base")); break;
        case Act::Run:
            m_Link->Call(domain == "button" || domain == "input_button" ? Plain(id, "press")
                         : domain == "automation"                       ? Plain(id, "trigger")
                                                                        : RunScene(id));
            break;
        case Act::Sound: m_Link->Call(Plain(id, "turn_on")); break;
        case Act::Silence: m_Link->Call(Plain(id, "turn_off")); break;
        case Act::Install: m_Link->Call(Plain(id, "install")); break;
        case Act::Skip: m_Link->Call(Plain(id, "skip")); break;
        default: break;
    }
}

}
