#include "ha/HomeRename.h"

#include "ha/HomeSetup.h"
#include "ha/Messages.h"
#include "net/Json.h"
#include "net/WebSocket.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <thread>
#include <utility>

namespace Home
{

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace
{
// What has a tile of its own beside another on the same device
constexpr std::array<std::string_view, 15> kMains{
    "light",      "switch",     "cover",  "climate", "fan",   "lock",         "media_player",
    "vacuum",     "humidifier", "camera", "siren",   "valve", "water_heater", "alarm_control_panel",
    "lawn_mower",
};
// What an answer to Check starts with, as a name can look like a number
constexpr std::string_view kSays = "deki\n";

std::string Line(std::string_view& text)
{
    const size_t end = std::min(text.find('\n'), text.size());
    const std::string line(text.substr(0, end));
    text.remove_prefix(std::min(end + 1, text.size()));
    return line;
}

// Whether `entity` is what its device is, of all that is on it
bool IsWhole(const std::string& entity, const JsonView& family)
{
    if (family[entity]["original_name"].Text().empty())
    {
        return true;
    }
    const std::string_view own = DomainOf(entity);
    bool alone = true;
    family.ForEachMember(
        [&](const std::string& id, const JsonView& other)
        {
            const std::string_view domain = DomainOf(id);
            // A switch beside a lamp or a heater is a setting of it
            const bool setting = domain == "switch" && own != "switch";
            if (id != entity && std::ranges::contains(kMains, domain) && !setting &&
                other["entity_category"].Text().empty() && other["disabled_by"].Text().empty() &&
                other["hidden_by"].Text().empty())
            {
                alone = false;
            }
        });
    return alone;
}

char Small(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
}

// What Home Assistant calls the main part of a device of that kind
constexpr std::array<std::pair<std::string_view, std::string_view>, 12> kKinds{ {
    { "light", "light" },
    { "switch", "switch" },
    { "cover", "cover" },
    { "cover", "curtain" },
    { "climate", "thermostat" },
    { "climate", "climate" },
    { "fan", "fan" },
    { "lock", "lock" },
    { "camera", "camera" },
    { "vacuum", "vacuum" },
    { "humidifier", "humidifier" },
    { "media_player", "media player" },
} };
}

std::string_view WithoutKind(std::string_view name, std::string_view entity)
{
    const std::string_view domain = entity.substr(0, entity.find('.'));
    for (const auto& [of, word] : kKinds)
    {
        if (of != domain || name.size() < word.size() + 2)
        {
            continue;
        }
        const size_t at = name.size() - word.size();
        if (name[at - 1] != ' ' || !std::ranges::equal(name.substr(at), word, {}, Small, Small))
        {
            continue;
        }
        std::string_view rest = name.substr(0, at - 1);
        // Two blanks before it: the device's own name ended in one
        const bool doubled = !rest.empty() && rest.back() == ' ';
        // Home Assistant writes the kind with a capital: "Living room fan" is
        // what somebody called it
        if (!doubled && name[at] >= 'a' && name[at] <= 'z')
        {
            continue;
        }
        while (!rest.empty() && rest.back() == ' ')
        {
            rest.remove_suffix(1);
        }
        if (!rest.empty() && (doubled || rest.find(' ') != std::string_view::npos))
        {
            return rest;
        }
    }
    return name;
}

Renaming::Renaming(std::string entity, std::string name)
    : m_Entity(std::move(entity)),
      m_Name(std::move(name))
{
}

std::string Renaming::Begin()
{
    return WhichDeviceMessage(++m_Id, m_Entity);
}

std::string Renaming::Take(const JsonView& message)
{
    // One of an earlier question
    if (Done() || static_cast<int>(message["id"].Number().value_or(0)) != m_Id)
    {
        return {};
    }
    if (message["type"].Text() == "event")
    {
        const std::string text = message["event"]["result"].Text();
        if (!text.starts_with(kSays))
        {
            return {};
        }
        std::string_view rest = std::string_view(text).substr(kSays.size());
        m_Now = Line(rest);
        if (m_At == At::Checking)
        {
            // Not there yet: it says so again when it is
            return m_Now == m_Before && m_Now != m_Name ? std::string() : Settle();
        }
        if (m_At != At::Place)
        {
            return {};
        }
        m_Before = m_Now;
        m_DeviceName = Line(rest);
        std::vector<std::string> ids;
        while (!rest.empty() && ids.size() < 100)
        {
            if (std::string id = Line(rest); IsEntityId(id))
            {
                ids.push_back(std::move(id));
            }
        }
        m_At = At::Family;
        return WhichDevicesMessage(++m_Id, ids);
    }
    if (message["type"].Text() != "result")
    {
        return {};
    }
    if (!message["success"].Bool())
    {
        const std::string code = message["error"]["code"].Text();
        m_Why = code == "unauthorized"
                    ? "Only an administrator may rename in Home Assistant. Rename it there, or sign the panel "
                      "in as one."
                    : "Home Assistant did not rename it: " + message["error"]["message"].Text(code);
        return {};
    }
    const JsonView found = message["result"];
    switch (m_At)
    {
        case At::Entity:
            m_Device = found["device_id"].Text();
            m_Named = found["name"].IsString();
            if (m_Device.empty())
            {
                return Last(m_Name);
            }
            m_At = At::Place;
            return TemplateMessage(++m_Id, std::string("deki\n{{ state_attr('") + m_Entity +
                                               "', 'friendly_name') or '' }}\n{% set d = '" + m_Device +
                                               "' %}{{ device_attr(d, 'name_by_user') or device_attr(d, 'name') or '' "
                                               "}}\n{{ device_entities(d) | join('\n') }}");
        case At::Family: return Name(IsWhole(m_Entity, found));
        case At::Naming:
            if (!m_Next.empty())
            {
                const std::string next = std::move(m_Next.front());
                m_Next.erase(m_Next.begin());
                ++m_Id;
                return next;
            }
            if (m_Last)
            {
                m_At = At::Done;
                return {};
            }
            return Check();
        default: return {};
    }
}

std::string Renaming::Name(bool device)
{
    m_At = At::Naming;
    m_ByDevice = device;
    ++m_Id;
    if (!device)
    {
        return NameEntityMessage(m_Id, m_Entity, m_Name);
    }
    if (m_Named)
    {
        m_Next.push_back(NameEntityMessage(m_Id + 1, m_Entity, std::nullopt));
    }
    return NameDeviceMessage(m_Id, m_Device, m_Name);
}

std::string Renaming::Check()
{
    m_At = At::Checking;
    m_Now.clear();
    return TemplateMessage(++m_Id, "deki\n{{ state_attr('" + m_Entity + "', 'friendly_name') or '' }}\n");
}

std::string Renaming::Waited()
{
    return m_At == At::Checking ? Settle() : std::string();
}

// How it is called now, against how it should be.
std::string Renaming::Settle()
{
    if (m_Now == m_Name || WithoutKind(m_Now, m_Entity) == m_Name)
    {
        m_At = At::Done;
        return {};
    }
    if (m_ByDevice)
    {
        // "Lamp Light" for "Lamp": it needs no name beside the device's. And
        // before 2023 the device's name was no part of it
        return Last(m_Now.starts_with(m_Name) ? std::string_view() : std::string_view(m_Name));
    }
    // "Plug Left" typed for the left one of "Plug"
    if (const std::string before = m_DeviceName + " "; m_Name.starts_with(before) && m_Name.size() > before.size())
    {
        return Last(std::string_view(m_Name).substr(before.size()));
    }
    m_At = At::Done;
    return {};
}

std::string Renaming::Last(std::string_view own)
{
    m_At = At::Naming;
    m_Last = true;
    return NameEntityMessage(++m_Id, m_Entity, own);
}

std::string RenameInHome(const std::string& server, const std::string& token, const std::string& entity,
                         const std::string& name, const std::atomic<bool>& stop)
{
    std::string why;
    const std::optional<ServerAddress> address = ReadAddress(server, why);
    if (!address)
    {
        return why;
    }
    WebSocket socket;
    if (!socket.Open(address->host, address->port, "/api/websocket", 4000, address->secure))
    {
        return NoAnswer(*address);
    }
    Renaming renaming(entity, name);
    const auto send = [&socket](const std::string& text)
    {
        if (!text.empty())
        {
            socket.Send(text);
        }
    };
    const auto until = Clock::now() + 10s;
    auto last = Clock::now();
    while (!stop && socket.IsOpen() && Clock::now() < until)
    {
        const std::optional<std::string> text = socket.Receive();
        if (!text)
        {
            // Its state follows its name at once
            if (Clock::now() - last > 1500ms)
            {
                last = Clock::now();
                send(renaming.Waited());
                if (renaming.Done())
                {
                    return {};
                }
            }
            std::this_thread::sleep_for(10ms);
            continue;
        }
        last = Clock::now();
        const JsonView message = JsonView::Parse(*text);
        const std::string type = message["type"].Text();
        if (type == "auth_required")
        {
            socket.Send(AuthMessage(token));
        }
        else if (type == "auth_invalid")
        {
            return "Home Assistant does not let this panel in any more. Sign in again.";
        }
        else if (type == "auth_ok")
        {
            send(renaming.Begin());
        }
        else
        {
            send(renaming.Take(message));
            if (renaming.Done() || !renaming.Why().empty())
            {
                return renaming.Why();
            }
        }
    }
    return "Home Assistant did not answer. Try again.";
}

}
