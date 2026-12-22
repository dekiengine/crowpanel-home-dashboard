#include "ha/Travels.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// One that nobody saw move yet
constexpr float kWholeSeconds = 13.0f;
constexpr float kLeastSeconds = 2.0f;
constexpr float kMostSeconds = 180.0f;
// A shorter way says too little of the whole one
constexpr float kLearnPercent = 30.0f;
// Worth keeping
constexpr float kNewsPart = 0.1f;
// Never the end itself: that is for Home Assistant to say
constexpr float kShort = 1.0f;
constexpr float kStopSeconds = 8.0f;
constexpr float kLateSeconds = 5.0f;
constexpr float kLatePart = 1.5f;

bool Moves(const Entity& e)
{
    return e.state == "opening" || e.state == "closing";
}

bool Same(const std::optional<float>& a, const std::optional<float>& b)
{
    return a.has_value() == b.has_value() && (!a || std::fabs(*a - *b) < 1.0f);
}
}

float Travels::Seconds(std::string_view id, float from, float to) const
{
    float whole = kWholeSeconds;
    if (const auto known = m_Whole.find(id); known != m_Whole.end())
    {
        const auto& [opens, closes, tells] = known->second;
        // One only seen the other way: that is the best guess there is
        whole = to > from ? opens.value_or(closes.value_or(whole)) : closes.value_or(opens.value_or(whole));
    }
    return whole * std::fabs(to - from) / 100.0f;
}

std::optional<float> Travels::Goal(std::string_view id) const
{
    const auto way = m_Ways.find(id);
    return way != m_Ways.end() && !way->second.stopped ? std::optional(way->second.to) : std::nullopt;
}

void Travels::Start(const std::string& id, Entity& shown, const Entity& real, float to)
{
    m_Ways.erase(id);
    const auto known = m_Whole.find(id);
    const bool tells = known != m_Whole.end() && known->second.tells;
    if (!shown.Available() || !shown.position || !real.position)
    {
        return;
    }
    const float from = *shown.position;
    if (std::fabs(to - from) <= kShort)
    {
        return;
    }
    m_Ways[id] = Way{ .real = real, .from = from, .to = to, .seconds = Seconds(id, from, to), .told = tells };
    if (!tells)
    {
        shown.state = to > from ? "opening" : "closing";
    }
}

void Travels::Stop(std::string_view id, Entity& shown)
{
    if (const auto way = m_Ways.find(id); way != m_Ways.end())
    {
        way->second.stopped = true;
        way->second.since = 0.0f;
        shown.state = "open";
    }
}

void Travels::Drop(std::string_view id)
{
    if (const auto way = m_Ways.find(id); way != m_Ways.end())
    {
        m_Ways.erase(way);
    }
}

bool Travels::Take(const std::string& id, const Entity& real)
{
    const auto found = m_Ways.find(id);
    if (found == m_Ways.end())
    {
        return false;
    }
    Way& way = found->second;
    if (real.Available() && Same(real.position, way.real.position))
    {
        way.real = real;
        return !way.told;
    }
    if (real.Available() && real.position && !way.stopped)
    {
        const bool there = std::fabs(*real.position - way.to) <= kShort;
        const bool halted = way.told && Moves(way.real) && !Moves(real);
        if (Moves(real))
        {
            m_Learned = m_Learned || !m_Whole[id].tells;
            m_Whole[id].tells = true;
        }
        if (Moves(real) || (!there && !halted))
        {
            way.real = real;
            way.since = 0.0f;
            way.told = true;
            return false;
        }
        const float far = std::fabs(way.to - way.from);
        if (there && !way.told && far >= kLearnPercent)
        {
            Learn(id, way.to > way.from, std::clamp(way.since * 100.0f / far, kLeastSeconds, kMostSeconds));
        }
    }
    m_Ways.erase(found);
    return false;
}

void Travels::Learn(const std::string& id, bool opens, float seconds)
{
    Whole& whole = m_Whole[id];
    std::optional<float>& known = opens ? whole.opens : whole.closes;
    if (known && std::fabs(*known - seconds) <= *known * kNewsPart)
    {
        return;
    }
    known = seconds;
    m_Learned = true;
}

bool Travels::Update(float seconds, Entities& shown)
{
    bool changed = false;
    for (auto& [id, way] : m_Ways)
    {
        way.since += seconds;
        const auto found = shown.find(id);
        if (way.stopped || way.told || found == shown.end() || !found->second.position)
        {
            continue;
        }
        const float all = way.to - way.from;
        const float done = std::min(way.since / way.seconds * std::fabs(all), std::fabs(all) - kShort);
        const float next = way.from + std::copysign(done, all);
        changed |= std::lround(next) != std::lround(*found->second.position);
        found->second.position = next;
    }
    return changed;
}

bool Travels::IsLate(const Way& way)
{
    if (way.stopped)
    {
        return way.since >= kStopSeconds;
    }
    // One that said where it was, and not that it still moves, may be there
    const bool rests = way.told && !Moves(way.real) && !Same(way.real.position, way.from);
    return way.since >= (rests ? 0.0f : way.seconds * kLatePart) + kLateSeconds;
}

std::vector<std::pair<std::string, Entity>> Travels::Late()
{
    std::vector<std::pair<std::string, Entity>> late;
    for (auto it = m_Ways.begin(); it != m_Ways.end();)
    {
        const Way& way = it->second;
        if (!IsLate(way))
        {
            ++it;
            continue;
        }
        late.emplace_back(it->first, way.real);
        it = m_Ways.erase(it);
    }
    return late;
}

std::vector<std::pair<std::string, Entity>> Travels::Refused()
{
    std::vector<std::pair<std::string, Entity>> all;
    for (auto& [id, way] : m_Ways)
    {
        all.emplace_back(id, std::move(way.real));
    }
    m_Ways.clear();
    return all;
}

const Entity* Travels::Real(std::string_view id) const
{
    const auto way = m_Ways.find(id);
    return way != m_Ways.end() ? &way->second.real : nullptr;
}

std::map<std::string, Travels::Whole, std::less<>> Travels::Read(std::string_view text)
{
    // "cover.a 130 118": tenths of a second up and down, 0 for not known yet;
    // "cover.b tells"
    const auto next = [](std::string_view& from, char end)
    {
        const std::string_view piece = from.substr(0, from.find(end));
        from.remove_prefix(std::min(from.size(), piece.size() + 1));
        return piece;
    };
    const auto seconds = [](std::string_view piece) -> std::optional<float>
    {
        int tenths = 0;
        std::from_chars(piece.data(), piece.data() + piece.size(), tenths);
        const float value = static_cast<float>(tenths) / 10.0f;
        return value >= kLeastSeconds && value <= kMostSeconds ? std::optional(value) : std::nullopt;
    };
    std::map<std::string, Whole, std::less<>> all;
    while (!text.empty())
    {
        std::string_view line = next(text, '\n');
        const std::string_view id = next(line, ' ');
        const std::string_view first = next(line, ' ');
        const Whole whole{ .opens = seconds(first), .closes = seconds(line), .tells = first == "tells" };
        if (!id.empty() && (whole.opens || whole.closes || whole.tells))
        {
            all.insert_or_assign(std::string(id), whole);
        }
    }
    return all;
}

void Travels::Load(std::string_view text)
{
    m_Whole = Read(text);
}

void Travels::Merge(std::string_view text)
{
    std::map<std::string, Whole, std::less<>> kept = Read(text);
    for (const auto& [id, mine] : m_Whole)
    {
        Whole& theirs = kept[id];
        if (theirs.tells)
        {
            continue;
        }
        m_Learned = m_Learned || mine.tells || (mine.opens && !theirs.opens) || (mine.closes && !theirs.closes);
        theirs.opens = theirs.opens ? theirs.opens : mine.opens;
        theirs.closes = theirs.closes ? theirs.closes : mine.closes;
        theirs.tells = mine.tells;
    }
    m_Whole = std::move(kept);
}

std::optional<std::string> Travels::Learned()
{
    if (!std::exchange(m_Learned, false))
    {
        return std::nullopt;
    }
    const auto tenths = [](const std::optional<float>& seconds) { return std::lround(seconds.value_or(0.0f) * 10.0f); };
    std::string text;
    for (const auto& [id, whole] : m_Whole)
    {
        text += whole.tells ? std::format("{} tells\n", id)
                            : std::format("{} {} {}\n", id, tenths(whole.opens), tenths(whole.closes));
    }
    return text;
}

}
