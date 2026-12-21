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
constexpr int kWhichId = 1;
constexpr int kNameId = 2;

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
    const auto until = Clock::now() + 10s;
    while (!stop && socket.IsOpen() && Clock::now() < until)
    {
        const std::optional<std::string> text = socket.Receive();
        if (!text)
        {
            std::this_thread::sleep_for(10ms);
            continue;
        }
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
            socket.Send(WhichDeviceMessage(kWhichId, entity));
        }
        else if (type == "result")
        {
            const int id = static_cast<int>(message["id"].Number().value_or(0));
            if (!message["success"].Bool())
            {
                const std::string code = message["error"]["code"].Text();
                return code == "unauthorized"
                           ? "Only an administrator may rename in Home Assistant. Rename it there, or sign the panel "
                             "in as one."
                           : "Home Assistant did not rename it: " + message["error"]["message"].Text(code);
            }
            if (id == kNameId)
            {
                return {};
            }
            // The device's name where the entity's is made of it
            const JsonView found = message["result"];
            const std::string device = found["device_id"].Text();
            const bool ofDevice = !device.empty() && found["name"].IsNull() &&
                                  (found["has_entity_name"].Bool() || found["original_name"].IsNull());
            socket.Send(ofDevice ? NameDeviceMessage(kNameId, device, name) : NameEntityMessage(kNameId, entity, name));
        }
    }
    return "Home Assistant did not answer. Try again.";
}

}
