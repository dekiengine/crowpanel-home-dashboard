#pragma once

#include "ha/Messages.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

// The panel's clock. On a computer it is the computer's own. On the board the
// time comes from the internet and Home Assistant, and how far the home is from
// Greenwich, daylight saving included, from Home Assistant: it knows where the
// home is. Until both are known there is no time to show.
class HomeClock
{
public:
    struct Time
    {
        int year = 0;
        // 1 to 12
        int month = 1;
        // 1 to 31
        int day = 1;
        // 0 Sunday to 6 Saturday
        int weekday = 0;
        int hour = 0;
        int minute = 0;
        int second = 0;

        int MinuteOfDay() const { return hour * 60 + minute; }
        bool operator==(const Time&) const = default;
    };

    // With the offset Home Assistant said last time, if it ever did.
    void Start();

    // What Home Assistant's clock says. It sets the board's too when nothing
    // else has: a home without internet has the time all the same.
    void SetServer(const ServerTime& server);

    // Reads the device's clock a few times a second: reading it takes the C
    // library's locks, which the WiFi link on the other core holds often.
    void Update(float seconds);

    // There is a time to show.
    bool IsReal() const { return m_Real; }

    const Time& Now() const { return m_Now; }
    // The same in seconds since 1970; nothing while there is none.
    std::optional<int64_t> Seconds() const { return m_Real ? std::optional(m_Seconds) : std::nullopt; }

    // "18:42", or empty; and the day, as Date has it. They are asked for in
    // every frame, and written once a minute.
    const std::string& Text() const;
    const std::string& Today() const;

    // "Thursday, 10 December".
    static std::string Date(const Time& t);

    // "Good morning", "Good afternoon" and so on.
    static std::string_view Greeting(int hour);

    // `seconds` since 1970, counted where the home is.
    static Time At(int64_t seconds);
    // The time where the home is, at `seconds` since 1970 in Greenwich.
    Time Of(int64_t seconds) const;

private:
    void Read();
    void Write() const;

    float m_SinceRead = 0.0f;
    Time m_Now;
    bool m_Real = false;
    int64_t m_Seconds = 0;
    // Seconds ahead of Greenwich
    std::optional<int> m_Offset;
    // Home Assistant set the board's clock, not the internet
    bool m_FromServer = false;
    // The time as it is written, and of when that is: -1 for none yet
    mutable int m_Written = -1;
    mutable std::string m_Text;
    mutable std::string m_Today;
};

}
