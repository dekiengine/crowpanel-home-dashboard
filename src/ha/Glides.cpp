#include "ha/Glides.h"

#include <algorithm>
#include <cmath>

namespace Home
{

namespace
{
struct Field
{
    std::optional<float> Entity::* value;
    // What one percent is in the entity's own measure
    float percent;
    // Only between two reports of it being on: off to on is a jump
    bool whileOn;
};
constexpr std::array<Field, 5> kFields{ { { &Entity::position, 1.0f, false },
                                          { &Entity::tilt, 1.0f, false },
                                          { &Entity::speed, 1.0f, true },
                                          { &Entity::brightness, 2.55f, true },
                                          { &Entity::volume, 0.01f, false } } };
// Between two reports of something that moves, when Home Assistant has only
// said so once
constexpr float kMovingSeconds = 1.0f;
constexpr float kLeastSeconds = 0.15f;
constexpr float kMostSeconds = 1.5f;
// A jump: a short one is quick, the whole way takes a second
constexpr float kJumpSeconds = 0.35f;
constexpr float kJumpMore = 0.65f;
// A way that is done is kept this long, to know how far apart reports come
constexpr float kForgetSeconds = 3.0f;

bool Moves(const Entity& e)
{
    return e.state == "opening" || e.state == "closing";
}
}

Entity Glides::Take(const std::string& id, const Entity& shown, const Entity& real)
{
    Entity out = real;
    if (!shown.Available() || !real.Available())
    {
        m_Ways.erase(id);
        return out;
    }
    std::array<float, kLevels> far{};
    float farthest = 0.0f;
    for (size_t i = 0; i < kFields.size(); ++i)
    {
        const Field& field = kFields[i];
        const std::optional<float>& from = shown.*field.value;
        const std::optional<float>& to = real.*field.value;
        if (!from || !to || (field.whileOn && (shown.state != "on" || real.state != "on")))
        {
            continue;
        }
        far[i] = std::fabs(*to - *from) / field.percent;
        if (far[i] < 1.0f)
        {
            far[i] = 0.0f;
            continue;
        }
        out.*field.value = *from;
        farthest = std::max(farthest, far[i]);
    }
    const auto before = m_Ways.find(id);
    if (farthest == 0.0f)
    {
        if (before != m_Ways.end())
        {
            before->second.real = real;
            before->second.speed = {};
            before->second.since = 0.0f;
            before->second.there = true;
        }
        return out;
    }
    const float seconds = before != m_Ways.end() ? std::clamp(before->second.since, kLeastSeconds, kMostSeconds)
                          : Moves(real)          ? kMovingSeconds
                                                 : kJumpSeconds + kJumpMore * farthest / 100.0f;
    Way& way = m_Ways[id];
    way.real = real;
    way.since = 0.0f;
    way.there = false;
    for (size_t i = 0; i < kFields.size(); ++i)
    {
        way.speed[i] = far[i] / seconds;
    }
    return out;
}

bool Glides::Update(float seconds, Entities& shown)
{
    bool changed = false;
    for (auto it = m_Ways.begin(); it != m_Ways.end();)
    {
        Way& way = it->second;
        way.since += seconds;
        if (way.there)
        {
            it = way.since > kForgetSeconds ? m_Ways.erase(it) : std::next(it);
            continue;
        }
        const auto found = shown.find(it->first);
        if (found == shown.end())
        {
            it = m_Ways.erase(it);
            continue;
        }
        Entity& entity = found->second;
        bool there = true;
        for (size_t i = 0; i < kFields.size(); ++i)
        {
            const Field& field = kFields[i];
            std::optional<float>& now = entity.*field.value;
            const std::optional<float>& to = way.real.*field.value;
            if (way.speed[i] == 0.0f || !now || !to)
            {
                continue;
            }
            const float step = way.speed[i] * field.percent * seconds;
            const float next = *now < *to ? std::min(*to, *now + step) : std::max(*to, *now - step);
            changed |= std::lround(next / field.percent) != std::lround(*now / field.percent);
            now = next;
            there &= next == *to;
        }
        if (there)
        {
            changed |= entity != way.real;
            entity = way.real;
            way.there = true;
        }
        ++it;
    }
    return changed;
}

const Entity* Glides::Real(std::string_view id) const
{
    const auto way = m_Ways.find(id);
    return way != m_Ways.end() && !way->second.there ? &way->second.real : nullptr;
}

bool Glides::Moving() const
{
    return std::ranges::any_of(m_Ways, [](const auto& way) { return !way.second.there; });
}

}
