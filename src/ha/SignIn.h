#pragma once

// Signs in to Home Assistant as its own page does, with the name and password
// somebody has there, and gets the panel a key of its own: a long-lived access
// token. The name and password are used for that once and kept nowhere. The
// key shows up in Home Assistant as "Home panel", where it can be taken away.
//
// Every step waits for the server: HomeLink's thread does it.

#include "ha/HomeSetup.h"
#include "net/Json.h"

#include <atomic>
#include <string>

namespace Home
{

// What Home Assistant says to a step of signing in.
struct SignInStep
{
    enum class Kind
    {
        // In: `value` is a code to be traded for a key
        In,
        // It wants a code from an app or a message as well
        Code,
        // It asks which of several ways that code is to come: `value` is one
        Choose,
        // The name or password is wrong, or that code
        Wrong,
        // Anything else
        Failed,
    };
    Kind kind = Kind::Failed;
    std::string value{};
    // Where the next step goes
    std::string flow{};
};
SignInStep ReadStep(const JsonView& answer);

class SignIn
{
public:
    struct Result
    {
        // The panel's own key, when all went well
        std::string token{};
        // It wants a code as well: go on with Code
        bool wantsCode = false;
        // What went wrong, in words for the screen
        std::string error{};
        // It was the name, the password or the code
        bool wrong = false;
    };

    // `server` as ReadAddress takes it.
    Result Start(const std::string& server, const std::string& name, const std::string& password,
                 const std::atomic<bool>& stop);
    Result Code(const std::string& code, const std::atomic<bool>& stop);
    // Goes on from Home Assistant's own page, opened on a phone by `client`
    // (PhoneSignIn), with the code that gave.
    Result FromPage(const std::string& server, const std::string& client, const std::string& code,
                    const std::atomic<bool>& stop);

private:
    SignInStep Post(const std::string& path, const std::string& members, const std::atomic<bool>& stop);
    Result Next(SignInStep step, const std::atomic<bool>& stop);
    Result TakeKey(const std::string& code, const std::atomic<bool>& stop);

    ServerAddress m_Server;
    // Who the panel says it is
    std::string m_Client;
    std::string m_Flow;
    bool m_Answered = false;
};

}
