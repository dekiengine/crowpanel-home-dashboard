#include "live/LiveCamera.h"

#include "art/Photo.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <utility>

namespace Home
{

namespace
{
constexpr int kWidth = 500;
constexpr int kHeight = 308;
constexpr float kRound = 12.0f;
// Round it, in its card
constexpr int kMargin = 10;
// Under "Front door"
constexpr int kShade = 120;
constexpr float kEverySeconds = 2.0f;
constexpr float kAgainSeconds = 10.0f;
// An older one is not what is at the door now
constexpr float kOldSeconds = 15.0f;

std::string_view WordsFor(HomePictures::Trouble trouble)
{
    using Trouble = HomePictures::Trouble;
    switch (trouble)
    {
    case Trouble::NotLetIn: return "Home Assistant keeps the camera to itself";
    case Trouble::Gone: return "Home Assistant has no such camera";
    case Trouble::Off: return "The camera is off";
    case Trouble::Unreadable: return "The panel cannot show this camera";
    default: return "The camera does not answer";
    }
}
}

void LiveCamera::Wire(const Parts& parts, const HomeSetup& setup, const MorePage& page, HomePictures& pictures)
{
    m_Pictures = &pictures;
    // It may scale the picture down, which takes less time to send and to read
    m_Path = setup.camera.empty()
                 ? std::string()
                 : std::format("/api/camera_proxy/{}?width={}&height={}", setup.camera, kWidth, kHeight);
    m_LivePath = setup.camera.empty() ? std::string() : "/api/camera_proxy_stream/" + setup.camera;
    m_Stream.Start(setup.server, setup.token);
    m_Card = parts.Find("Group camera");
    m_Icon = parts.Find("Cam icon");
    m_Picture = parts.Get<Deki2D::SpriteComponent>("Cam picture");
    m_TimeBack = parts.Find("Cam time back");
    m_Time = parts.Get<Deki2D::TextComponent>("Cam time");
    m_Note = parts.Get<Deki2D::TextComponent>("Cam note");
    if (m_Path.empty())
    {
        for (Deki::Object* part : { m_Icon, ObjectOf(m_Picture), m_TimeBack, ObjectOf(m_Time), ObjectOf(m_Note) })
        {
            SetShown(part, false);
        }
        return;
    }
    // Where its left top corner is in what is behind it
    const std::vector<CardBox> cards = CardsOf(setup);
    const CardBox& card = *std::ranges::find(cards, Card::Door, &CardBox::card);
    m_Behind = page.Backdrop();
    m_Behind.x = card.x0 + kMargin - m_Behind.x;
    m_Behind.y = card.y0 + kMargin - m_Behind.y;
    Say("Getting the picture...");
}

void LiveCamera::Say(std::string_view note)
{
    const bool there = note.empty();
    SetShown(ObjectOf(m_Picture), there);
    SetShown(m_Icon, !there);
    SetShown(m_TimeBack, there);
    SetShown(ObjectOf(m_Time), there);
    SetShown(ObjectOf(m_Note), !there);
    if (!there)
    {
        SetText(m_Note, note);
        if (m_Picture)
        {
            m_Picture->sprite = nullptr;
        }
        m_Shown.reset();
    }
}

void LiveCamera::Update(float seconds, bool online, const HomeClock::Time& now)
{
    if (m_Path.empty() || !m_Picture)
    {
        return;
    }
    m_Age += seconds;
    m_Wait -= seconds;
    const bool showing = m_Card && m_Card->IsActiveInHierarchy();
    if (m_Stream.Still())
    {
        Stills(showing, online, now);
    }
    else
    {
        if (showing && online && !m_Stream.Watching())
        {
            m_Stream.Watch({ .path = m_LivePath, .width = kWidth, .height = kHeight, .shade = kShade });
        }
        else if ((!showing || !online) && m_Stream.Watching())
        {
            m_Stream.Stop();
        }
        if (std::optional<HomePictures::Ready> ready = m_Stream.Take())
        {
            if (ready->sprite)
            {
                Put(std::move(ready->sprite), now);
            }
            else
            {
                Say(WordsFor(ready->trouble));
            }
        }
    }
    if (m_Shown && m_Age > kOldSeconds)
    {
        Say(online ? "Getting the picture..." : "No answer from Home Assistant");
    }
    if (m_Shown && showing && m_Picture->sprite.Get() != m_Shown.get())
    {
        // Deki lets go of what is not from a file when it clears its own
        m_Picture->sprite = m_Shown.get();
    }
}

void LiveCamera::Stills(bool showing, bool online, const HomeClock::Time& now)
{
    if (m_Asked)
    {
        if (std::optional<HomePictures::Ready> ready = m_Pictures->Take(HomePictures::kDoor))
        {
            m_Asked = false;
            m_Wait = ready->sprite ? kEverySeconds : kAgainSeconds;
            if (ready->sprite)
            {
                Put(std::move(ready->sprite), now);
            }
            else
            {
                Say(WordsFor(ready->trouble));
            }
        }
    }
    if (showing && !m_Asked && m_Wait <= 0.0f && online)
    {
        m_Asked = true;
        m_Pictures->Ask(HomePictures::kDoor,
                        { .path = m_Path, .width = kWidth, .height = kHeight, .shade = kShade });
    }
}

void LiveCamera::Put(std::unique_ptr<Deki2D::Sprite> sprite, const HomeClock::Time& now)
{
    RoundCorners(*sprite);
    m_Picture->sprite = sprite.get();
    // The old one goes only now that nothing draws it
    m_Shown = std::move(sprite);
    m_Age = 0.0f;
    // A clock without a time has no year
    SetText(m_Time, now.year == 0 ? std::string("Now") : std::format("{:02}:{:02}:{:02}", now.hour, now.minute, now.second));
    Say({});
}

// In its corners is what is behind it, so it draws as one solid picture.
void LiveCamera::RoundCorners(Deki2D::Sprite& sprite) const
{
    const Deki2D::Sprite* back = m_Behind.picture;
    if (!back || back->format != sprite.format || m_Behind.x + sprite.width > back->width ||
        m_Behind.y + sprite.height > back->height)
    {
        return;
    }
    const int size = static_cast<int>(kRound) + 1;
    for (int cy = 0; cy < 2 * size; ++cy)
    {
        for (int cx = 0; cx < 2 * size; ++cx)
        {
            const int x = cx < size ? cx : sprite.width - 2 * size + cx;
            const int y = cy < size ? cy : sprite.height - 2 * size + cy;
            const float inside = Rounded(x, y, sprite.width, sprite.height, kRound);
            const size_t at = (static_cast<size_t>(y) * sprite.width + x) * sizeof(uint16_t);
            uint16_t mine = 0;
            uint16_t behind = 0;
            std::memcpy(&mine, sprite.data + at, sizeof(mine));
            const size_t under = static_cast<size_t>(m_Behind.y + y) * back->width + static_cast<size_t>(m_Behind.x + x);
            std::memcpy(&behind, back->data + under * sizeof(uint16_t), sizeof(behind));
            const auto mix = [&](int shift, int mask)
            {
                const float a = static_cast<float>((mine >> shift) & mask);
                const float b = static_cast<float>((behind >> shift) & mask);
                return static_cast<int>(b + (a - b) * inside + 0.5f) << shift;
            };
            mine = static_cast<uint16_t>(mix(11, 31) | mix(5, 63) | mix(0, 31));
            std::memcpy(sprite.data + at, &mine, sizeof(mine));
        }
    }
}

}
