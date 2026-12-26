#include "live/LiveStills.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

namespace
{
constexpr float kEverySeconds = 2.0f;
// A moving picture is waited for so long before a still is asked for
constexpr float kFirstSeconds = 3.0f;
constexpr float kAgainSeconds = 10.0f;
// An older one is not what is there now
constexpr float kOldSeconds = 20.0f;
// As wide, in pixels, a picture covers the page's tiles (CameraView)
constexpr int kFillsScreen = 800;
}

void LiveStills::Start(HomePictures& pictures, const std::string& server, const std::string& token)
{
    m_Pictures = &pictures;
    for (CameraStream& stream : m_Streams)
    {
        stream.Start(server, token);
    }
}

void LiveStills::LetGo(Still& still)
{
    if (still.stream >= 0)
    {
        m_Streams[static_cast<size_t>(still.stream)].Stop();
        still.stream = -1;
    }
}

void LiveStills::ShareStreams()
{
    const auto area = [](const Still& s) { return s.want.width * s.want.height; };
    // Those that get one: the largest
    std::array<Still*, kMost> order{};
    size_t count = 0;
    for (Still& still : m_Stills)
    {
        if (!still.want.camera.empty() && !still.onlyStills)
        {
            order[count++] = &still;
        }
    }
    std::stable_sort(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(count),
                     [&](const Still* a, const Still* b) { return area(*a) > area(*b); });
    // One that fills the screen is over the others: it alone moves, as fast
    // as the panel can read it
    const size_t most = count > 0 && order[0]->want.width >= kFillsScreen ? 1 : kMostMoving;
    for (size_t i = most; i < count; ++i)
    {
        LetGo(*order[i]);
    }
    for (size_t i = 0; i < std::min(count, most); ++i)
    {
        Still& still = *order[i];
        if (still.stream >= 0)
        {
            continue;
        }
        for (size_t s = 0; s < m_Streams.size(); ++s)
        {
            const int index = static_cast<int>(s);
            if (std::ranges::none_of(m_Stills, [index](const Still& other) { return other.stream == index; }))
            {
                still.stream = index;
                m_Streams[s].Watch({ .path = "/api/camera_proxy_stream/" + still.want.camera,
                                     .width = still.want.width,
                                     .height = still.want.height,
                                     .round = still.want.round,
                                     .shade = still.want.shade });
                break;
            }
        }
    }
}

void LiveStills::Show(const std::vector<Want>& wants)
{
    for (Still& still : m_Stills)
    {
        if (!still.want.camera.empty() && !std::ranges::contains(wants, still.want))
        {
            m_Old.push_back(std::move(still.picture));
            LetGo(still);
            still = {};
        }
    }
    for (const Want& want : wants)
    {
        if (want.camera.empty() || Find(want))
        {
            continue;
        }
        const auto free = std::ranges::find_if(m_Stills, [](const Still& s) { return s.want.camera.empty(); });
        if (free == m_Stills.end())
        {
            break;
        }
        free->want = want;
    }
    ShareStreams();
}

bool LiveStills::Update(float seconds)
{
    m_Older = std::exchange(m_Old, {});
    bool changed = false;
    bool share = false;
    for (size_t i = 0; i < m_Stills.size(); ++i)
    {
        Still& still = m_Stills[i];
        const size_t slot = HomePictures::kStills + i;
        if (still.want.camera.empty() || (m_Holds && still.picture))
        {
            continue;
        }
        still.age += seconds;
        still.waited += seconds;
        still.wait -= seconds;
        if (still.stream >= 0)
        {
            CameraStream& stream = m_Streams[static_cast<size_t>(still.stream)];
            if (stream.Still())
            {
                // Stills only from here on, and its place to another
                still.onlyStills = true;
                LetGo(still);
                share = true;
            }
            else if (std::optional<HomePictures::Ready> ready = stream.Take(); ready && ready->sprite)
            {
                m_Old.push_back(std::exchange(still.picture, std::move(ready->sprite)));
                still.trouble = HomePictures::Trouble::None;
                still.closer = ready->closer;
                still.age = 0.0f;
                changed = true;
            }
            // The first there is to see is the moving one, where it comes soon
            if (still.stream >= 0 && !still.picture && !still.asked && still.waited < kFirstSeconds)
            {
                continue;
            }
            // While they keep coming no still is asked for
            if (still.stream >= 0 && still.picture && still.age < kEverySeconds && !still.asked)
            {
                continue;
            }
        }
        if (still.asked)
        {
            if (std::optional<HomePictures::Ready> ready = m_Pictures->Take(slot))
            {
                still.asked = false;
                still.trouble = ready->trouble;
                still.wait = ready->sprite ? kEverySeconds : kAgainSeconds;
                // Not in the place of a moving one that came since
                if (ready->sprite && !(still.stream >= 0 && still.picture && still.age < kEverySeconds))
                {
                    m_Old.push_back(std::exchange(still.picture, std::move(ready->sprite)));
                    still.age = 0.0f;
                }
                changed = true;
            }
        }
        else if (still.wait <= 0.0f)
        {
            // It may scale the picture down, which takes less time to send and to read
            m_Pictures->Ask(slot, { .path = std::format("/api/camera_proxy/{}?width={}&height={}", still.want.camera,
                                                        still.want.width, still.want.height),
                                    .width = still.want.width,
                                    .height = still.want.height,
                                    .round = still.want.round,
                                    .shade = still.want.shade,
                                    .closer = still.closer });
            still.asked = true;
        }
        if (still.picture && still.age > kOldSeconds)
        {
            m_Old.push_back(std::move(still.picture));
            still.trouble = HomePictures::Trouble::NoAnswer;
            changed = true;
        }
    }
    if (share)
    {
        ShareStreams();
    }
    return changed;
}

const LiveStills::Still* LiveStills::Find(const Want& want) const
{
    const auto still = std::ranges::find(m_Stills, want, &Still::want);
    return still != m_Stills.end() ? &*still : nullptr;
}

Deki2D::Sprite* LiveStills::Of(const Want& want) const
{
    const Still* still = Find(want);
    return still ? still->picture.get() : nullptr;
}

std::string_view LiveStills::Says(const Want& want) const
{
    using Trouble = HomePictures::Trouble;
    const Still* still = Find(want);
    if (!still || still->picture)
    {
        return {};
    }
    if (m_Rests)
    {
        return "Not connected";
    }
    switch (still->trouble)
    {
        case Trouble::None: return "Getting the picture...";
        case Trouble::NotLetIn: return "Kept to itself by Home Assistant";
        case Trouble::Gone: return "No such camera any more";
        case Trouble::Off: return "The camera is off";
        case Trouble::Unreadable: return "The panel cannot show this one";
        default: return "The camera does not answer";
    }
}

}
