#include "setup/ScreenScreens.h"

#include "Camera.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <utility>

namespace Home
{

namespace
{
const std::vector<std::string> kLights{ "Full", "Medium", "Soft", "By the light in the room" };
const std::vector<std::string> kNights{ "As by day", "Dim", "Screen off" };

template <size_t N>
std::vector<std::string> Hours(const std::array<int, N>& hours)
{
    std::vector<std::string> names;
    std::ranges::transform(hours, std::back_inserter(names), HourInWords);
    return names;
}
}

void ScreenScreens::Wire(ScreenSettings& settings, std::function<void()> darkNow)
{
    m_Settings = &settings;
    m_DarkNow = std::move(darkNow);
}

std::string ScreenScreens::Summary() const
{
    using Night = ScreenSettings::Night;
    const std::string_view what = m_Settings->night == Night::Off ? "Off" : "Dim";
    return m_Settings->night == Night::Same
               ? std::string()
               : std::format("{} from {} to {}", what, HourInWords(m_Settings->from), HourInWords(m_Settings->until));
}

void ScreenScreens::Show(SetupView& view)
{
    view.title = "Screen and night";
    view.note = [] { return std::string("At night it waits a minute after the last touch. A touch brings it back."); };
    view.actions[0] = { .text = "Screen off now", .run = [this] { m_DarkNow(); } };

    std::vector<SetupLine> lines;
    const auto choice = [this, &lines](std::string icon, std::string name, std::string note,
                                       std::vector<std::string> names, size_t now, std::function<void(size_t)> picked)
    {
        std::string value = now < names.size() ? names[now] : std::string();
        lines.push_back({ .row = { .icon = std::move(icon),
                                   .name = name,
                                   .note = std::move(note),
                                   .value = std::move(value),
                                   .end = SetupRow::End::Open },
                          .tap = [this, name, names = std::move(names), now, picked = std::move(picked)](RowTap)
                          { m_Screens.Choose(name, names, now, picked); } });
    };
    const bool camera = DekiCamera::Camera::GetCurrent() != nullptr;
    const bool room = m_Settings->light == ScreenSettings::Light::Room;
    std::vector<std::string> lights = kLights;
    if (!camera)
    {
        lights.pop_back();
    }
    choice("sun", "Brightness",
           room ? "The camera looks for two seconds, three times a minute. No picture is kept or sent." : std::string(),
           std::move(lights), static_cast<size_t>(m_Settings->light),
           [this](size_t i) { m_Settings->light = static_cast<ScreenSettings::Light>(i); });
    choice("moon", "At night", {}, kNights, static_cast<size_t>(m_Settings->night),
           [this](size_t i) { m_Settings->night = static_cast<ScreenSettings::Night>(i); });
    if (m_Settings->night != ScreenSettings::Night::Same)
    {
        const auto place = [](const auto& hours, int hour)
        { return static_cast<size_t>(std::ranges::find(hours, hour) - hours.begin()); };
        choice("gauge", "The night starts", {}, Hours(kNightFrom), place(kNightFrom, m_Settings->from),
               [this](size_t i) { m_Settings->from = kNightFrom[i]; });
        choice("gauge", "The night ends", {}, Hours(kNightUntil), place(kNightUntil, m_Settings->until),
               [this](size_t i) { m_Settings->until = kNightUntil[i]; });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

}
