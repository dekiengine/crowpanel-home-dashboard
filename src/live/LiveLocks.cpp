#include "live/LiveLocks.h"

#include "ha/Words.h"

#include <utility>

namespace Home
{

namespace
{
constexpr float kAnswerSeconds = 15.0f;
// A motor that is slow to say it turns
constexpr float kTurnSeconds = 6.0f;
}

void LiveLocks::Start(HomeLink& link, Pad pad)
{
    m_Link = &link;
    m_Pad = std::move(pad);
}

void LiveLocks::Work(const std::string& id, const Entity& lock, std::string_view service)
{
    const bool alarm = DomainOf(id) == "alarm_control_panel";
    m_Job = { .id = id,
              .name = !lock.name.empty() ? Drawable(lock.name) : alarm ? std::string("the alarm") : std::string("the door"),
              .service = std::string(service),
              .format = lock.codeFormat,
              .before = lock.state };
    Send({});
}

void LiveLocks::Send(const std::string& code)
{
    ServiceCall call = Plain(m_Job.id, m_Job.service);
    m_Job.coded = !code.empty();
    if (m_Job.coded)
    {
        call.data = "\"code\":" + JsonQuote(code);
    }
    call.tag = m_Job.tag = ++m_LastTag;
    m_Job.taken = false;
    m_Job.left = kAnswerSeconds;
    if (!m_Link->Call(std::move(call)))
    {
        m_Job.tag = 0;
        if (m_Job.coded)
        {
            m_Pad.again("Home Assistant does not answer. Try again later.");
        }
    }
}

void LiveLocks::Ask()
{
    const std::string_view service = m_Job.service;
    const std::string_view verb = service == "unlock"         ? "Unlock "
                                  : service == "lock"         ? "Lock "
                                  : service == "alarm_disarm" ? "Turn off "
                                                              : "Arm ";
    m_Pad.ask({ .title = std::string(verb) + m_Job.name,
                .digits = OnlyDigits(m_Job.format),
                .typed = [this](const std::string& code) { Send(code); },
                .left = [this] { m_Job = {}; } });
}

void LiveLocks::Take(const std::vector<CallAnswer>& answers)
{
    for (const CallAnswer& answer : answers)
    {
        if (answer.tag != m_Job.tag)
        {
            continue;
        }
        m_Job.tag = 0;
        if (answer.done)
        {
            m_Job.taken = m_Job.coded;
            m_Job.left = kTurnSeconds;
        }
        else if (m_Job.coded)
        {
            m_Pad.again(answer.why == "add_default_code" ? "That does not look like its code. Try again."
                                                         : "That code was not taken. Try again.");
        }
        else if (!m_Job.format.empty())
        {
            Ask();
        }
    }
}

void LiveLocks::Update(float seconds, const Entities& entities)
{
    if (m_Job.taken)
    {
        const auto lock = entities.find(m_Job.id);
        m_Job.left -= seconds;
        if (lock == entities.end() || lock->second.state != m_Job.before)
        {
            m_Job.taken = false;
            m_Pad.done();
        }
        else if (m_Job.left <= 0.0f)
        {
            m_Job.taken = false;
            m_Pad.again(m_Job.service == "unlock" ? "It is still locked. Check the code and try again."
                        : m_Job.service == "lock" ? "It is still open. Check the code and try again."
                                                  : "Nothing changed. Check the code and try again.");
        }
        return;
    }
    if (m_Job.tag == 0)
    {
        return;
    }
    m_Job.left -= seconds;
    if (m_Job.left <= 0.0f)
    {
        m_Job.tag = 0;
        if (m_Job.coded)
        {
            m_Pad.again("It does not answer. Try again.");
        }
    }
}

}
