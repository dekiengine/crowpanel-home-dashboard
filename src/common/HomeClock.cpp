#include "common/HomeClock.h"

#include "common/Store.h"

#include <array>
#include <charconv>
#include <chrono>
#include <ctime>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#ifdef ESP_PLATFORM
#include <sys/time.h>
#endif

namespace Home
{

namespace
{
#ifdef ESP_PLATFORM
constexpr std::string_view kOffsetFile = "clock.txt";
// The start of 2025. A clock before it has not been set: a board starts at 1970.
constexpr int64_t kFirstReal = 1735689600;
// Home Assistant's time is some seconds old when it gets here
constexpr int64_t kNear = 20;
#endif
}

void HomeClock::Start()
{
#ifdef ESP_PLATFORM
    if (const std::string kept = Store::Read(kOffsetFile); !kept.empty())
    {
        // Left as it is when the file says no number
        if (int offset = 0; std::from_chars(kept.data(), kept.data() + kept.size(), offset).ec == std::errc{})
        {
            m_Offset = offset;
        }
    }
#endif
    Read();
}

void HomeClock::SetServer([[maybe_unused]] const ServerTime& server)
{
#ifdef ESP_PLATFORM
    if (m_Offset != server.offset)
    {
        m_Offset = server.offset;
        Store::Write(kOffsetFile, std::to_string(server.offset));
    }
    const int64_t here = std::time(nullptr);
    const bool set = here >= kFirstReal;
    if (server.now >= kFirstReal && (!set || (m_FromServer && std::abs(here - server.now) > kNear)))
    {
        const timeval now{ .tv_sec = static_cast<time_t>(server.now), .tv_usec = 0 };
        settimeofday(&now, nullptr);
        m_FromServer = true;
    }
    Read();
#endif
}

void HomeClock::Update(float seconds)
{
    m_SinceRead += seconds;
    // Read often enough that the seconds shown stay on time
    constexpr float kReadEvery = 0.25f;
    if (m_SinceRead >= kReadEvery)
    {
        Read();
    }
}

void HomeClock::Read()
{
    m_SinceRead = 0.0f;
    m_Seconds = static_cast<int64_t>(std::time(nullptr));
#ifdef ESP_PLATFORM
    m_Real = m_Seconds >= kFirstReal && m_Offset;
#else
    m_Real = true;
#endif
    m_Now = m_Real ? Of(m_Seconds) : Time{};
}

HomeClock::Time HomeClock::Of(int64_t seconds) const
{
#ifdef ESP_PLATFORM
    return At(seconds + m_Offset.value_or(0));
#else
    const auto at = static_cast<std::time_t>(seconds);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &at);
#else
    localtime_r(&at, &local);
#endif
    return { .year = local.tm_year + 1900,
             .month = local.tm_mon + 1,
             .day = local.tm_mday,
             .weekday = local.tm_wday,
             .hour = local.tm_hour,
             .minute = local.tm_min,
             .second = local.tm_sec };
#endif
}

HomeClock::Time HomeClock::At(int64_t seconds)
{
    using namespace std::chrono;
    const sys_seconds at{ std::chrono::seconds(seconds) };
    const sys_days day = floor<days>(at);
    const year_month_day date(day);
    const hh_mm_ss time(at - day);
    return { .year = static_cast<int>(date.year()),
             .month = static_cast<int>(static_cast<unsigned>(date.month())),
             .day = static_cast<int>(static_cast<unsigned>(date.day())),
             .weekday = static_cast<int>(weekday(day).c_encoding()),
             .hour = static_cast<int>(time.hours().count()),
             .minute = static_cast<int>(time.minutes().count()),
             .second = static_cast<int>(time.seconds().count()) };
}

void HomeClock::Write() const
{
    const int now = m_Real ? (m_Now.month * 32 + m_Now.day) * 24 * 60 + m_Now.MinuteOfDay() : 0;
    if (std::exchange(m_Written, now) != now)
    {
        m_Text = m_Real ? std::format("{:02}:{:02}", m_Now.hour, m_Now.minute) : std::string();
        m_Today = m_Real ? Date(m_Now) : std::string();
    }
}

const std::string& HomeClock::Text() const
{
    Write();
    return m_Text;
}

const std::string& HomeClock::Today() const
{
    Write();
    return m_Today;
}

std::string HomeClock::Date(const Time& t)
{
    static constexpr std::array kDays{ "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    static constexpr std::array kMonths{ "January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December" };
    return std::format("{}, {} {}", kDays[t.weekday % 7], t.day, kMonths[(t.month + 11) % 12]);
}

std::string_view HomeClock::Greeting(int hour)
{
    if (hour >= 5 && hour < 12)
    {
        return "Good morning";
    }
    if (hour >= 12 && hour < 18)
    {
        return "Good afternoon";
    }
    return hour >= 18 && hour < 23 ? "Good evening" : "Good night";
}

}
