#include "ha/SignIn.h"

#include "ha/Messages.h"
#include "net/Http.h"
#include "net/WebSocket.h"

#include <chrono>
#include <optional>
#include <thread>
#include <utility>

#ifdef ESP_PLATFORM
#include "esp_random.h"
#else
#include <random>
#endif

namespace Home
{

namespace
{
using namespace std::chrono_literals;

constexpr int kTimeoutMs = 10000;

// Home Assistant takes no two keys with one name
std::string KeyName()
{
#ifdef ESP_PLATFORM
    const uint32_t random = esp_random();
#else
    const uint32_t random = std::random_device{}();
#endif
    return "Home panel " + std::to_string(1000 + random % 9000);
}
}

SignInStep ReadStep(const JsonView& answer)
{
    SignInStep step;
    step.flow = answer["flow_id"].Text();
    const std::string type = answer["type"].Text();
    if (type == "create_entry")
    {
        step.value = answer["result"].Text();
        step.kind = step.value.empty() ? SignInStep::Kind::Failed : SignInStep::Kind::In;
        return step;
    }
    if (type != "form")
    {
        return step;
    }
    const std::string name = answer["step_id"].Text();
    const std::string error = answer["errors"]["base"].Text();
    if (error == "invalid_auth" || error == "invalid_code")
    {
        step.kind = SignInStep::Kind::Wrong;
    }
    else if (name == "mfa")
    {
        step.kind = SignInStep::Kind::Code;
    }
    else if (name == "select_mfa_module")
    {
        // [["totp","Authenticator app"],...]: an app's code needs nothing sent
        answer["data_schema"].ForEachItem(
            [&step](const JsonView& field)
            {
                field["options"].ForEachItem(
                    [&step](const JsonView& option)
                    {
                        std::string id;
                        option.ForEachItem([&id](const JsonView& part) { id = id.empty() ? part.Text() : id; });
                        if (step.value.empty() || id == "totp")
                        {
                            step.value = id;
                        }
                    });
            });
        step.kind = step.value.empty() ? SignInStep::Kind::Failed : SignInStep::Kind::Choose;
    }
    return step;
}

// One step: `members` of the JSON object sent, without braces.
SignInStep SignIn::Post(const std::string& path, const std::string& members, const std::atomic<bool>& stop)
{
    const std::string page = JsonQuote(m_Client);
    const HttpAnswer answer = HttpPost(m_Server.host, m_Server.port, m_Server.secure, path, "application/json",
                                       "{\"client_id\":" + page + "," + members + "}", kTimeoutMs, stop);
    m_Answered = answer.status != 0;
    return answer.status == 200 ? ReadStep(JsonView::Parse(answer.body)) : SignInStep{};
}

SignIn::Result SignIn::Start(const std::string& server, const std::string& name, const std::string& password,
                             const std::atomic<bool>& stop)
{
    Result out;
    m_Flow.clear();
    const std::optional<ServerAddress> address = ReadAddress(server, out.error);
    if (!address)
    {
        return out;
    }
    m_Server = *address;
    m_Client = m_Server.Url() + "/";
    const SignInStep first = Post("/auth/login_flow",
                                  "\"handler\":[\"homeassistant\",null],\"redirect_uri\":" +
                                      JsonQuote(m_Client),
                                  stop);
    if (first.flow.empty())
    {
        out.error = m_Answered ? "This Home Assistant does not let anyone sign in with a password."
                               : NoAnswer(m_Server);
        return out;
    }
    m_Flow = first.flow;
    return Next(Post("/auth/login_flow/" + m_Flow,
                     "\"username\":" + JsonQuote(name) + ",\"password\":" + JsonQuote(password), stop),
                stop);
}

SignIn::Result SignIn::Code(const std::string& code, const std::atomic<bool>& stop)
{
    return Next(Post("/auth/login_flow/" + m_Flow, "\"code\":" + JsonQuote(code), stop), stop);
}

SignIn::Result SignIn::FromPage(const std::string& server, const std::string& client, const std::string& code,
                                const std::atomic<bool>& stop)
{
    Result out;
    const std::optional<ServerAddress> address = ReadAddress(server, out.error);
    if (!address)
    {
        return out;
    }
    m_Server = *address;
    m_Client = client;
    return TakeKey(code, stop);
}

SignIn::Result SignIn::Next(SignInStep step, const std::atomic<bool>& stop)
{
    if (step.kind == SignInStep::Kind::Choose)
    {
        step = Post("/auth/login_flow/" + m_Flow, "\"multi_factor_auth_module\":" + JsonQuote(step.value), stop);
    }
    Result out;
    switch (step.kind)
    {
    case SignInStep::Kind::In: return TakeKey(step.value, stop);
    case SignInStep::Kind::Code: out.wantsCode = true; break;
    case SignInStep::Kind::Wrong: out.wrong = true; break;
    default:
        out.error = m_Answered ? "Home Assistant did not let the panel in. Try again."
                               : "Home Assistant stopped answering. Try again.";
        break;
    }
    return out;
}

// Trades the code for keys that last half an hour, and those for the panel's
// own; then hands the first ones back.
SignIn::Result SignIn::TakeKey(const std::string& code, const std::atomic<bool>& stop)
{
    constexpr std::string_view kForm = "application/x-www-form-urlencoded";
    Result out;
    const HttpAnswer answer = HttpPost(m_Server.host, m_Server.port, m_Server.secure, "/auth/token", kForm,
                                       "grant_type=authorization_code&code=" + FormValue(code) +
                                           "&client_id=" + FormValue(m_Client),
                                       kTimeoutMs, stop);
    const JsonView keys = JsonView::Parse(answer.body);
    const std::string brief = keys["access_token"].Text();
    const std::string refresh = keys["refresh_token"].Text();
    if (answer.status != 200 || brief.empty())
    {
        out.error = "Home Assistant does not let this person in from here. Try another account.";
        return out;
    }
    WebSocket socket;
    if (socket.Open(m_Server.host, m_Server.port, "/api/websocket", kTimeoutMs, m_Server.secure))
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(kTimeoutMs);
        bool done = false;
        while (!done && !stop && socket.IsOpen() && std::chrono::steady_clock::now() < until)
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
                socket.Send(AuthMessage(brief));
            }
            else if (type == "auth_ok")
            {
                socket.Send(NewKeyMessage(1, KeyName()));
            }
            else if (type == "result" || type == "auth_invalid")
            {
                out.token = message["result"].Text();
                done = true;
            }
        }
        socket.Close();
    }
    if (!refresh.empty())
    {
        HttpPost(m_Server.host, m_Server.port, m_Server.secure, "/auth/revoke", kForm, "token=" + FormValue(refresh), kTimeoutMs, stop);
    }
    if (out.token.empty())
    {
        out.error = "Home Assistant did not give the panel a key. Try again.";
    }
    return out;
}

}
