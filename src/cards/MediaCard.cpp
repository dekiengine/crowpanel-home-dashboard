#include "cards/MediaCard.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

std::string Clock(int seconds)
{
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}
}

void MediaCard::Wire(const Parts& parts)
{
    m_Title = parts.Get<Deki2D::TextComponent>("Media title");
    m_Artist = parts.Get<Deki2D::TextComponent>("Media artist");
    m_Elapsed = parts.Get<Deki2D::TextComponent>("Media elapsed");
    m_Length = parts.Get<Deki2D::TextComponent>("Media length");
    m_PlayIcon = parts.Find("Media play icon");
    m_PauseIcon = parts.Find("Media pause icon");
    m_Fill = parts.Get<Deki2D::ShapeComponent>("Media fill");
    if (m_Fill)
    {
        m_FillWidth = m_Fill->width;
        m_FillLeft = m_Fill->GetOwner()->GetX() - m_FillWidth * 0.5f;
    }
    for (size_t i = 0; i < m_Levels.size(); ++i)
    {
        m_Levels[i] = parts.Get<Deki2D::ShapeComponent>(std::format("Media level {}", i));
        m_LevelBase[i] = m_Levels[i] ? m_Levels[i]->GetOwner()->GetY() : 0.0f;
    }
    m_PlainCover = parts.Find("Media cover none");
    m_OwnCover = parts.Get<Deki2D::SpriteComponent>("Media cover own");
    m_Controls = parts.Find("Media controls");
    m_Back = parts.Find("Media prev");
    m_Skip = parts.Find("Media next");
    m_Speaker = parts.Get<Deki2D::TextComponent>("Media speaker");
    parts.Button("Media play", [this] { Play(!m_Playing); });
    parts.Button("Media next", [this] { m_Command("media_next_track"); });
    parts.Button("Media prev", [this] { m_Command("media_previous_track"); });
}

void MediaCard::Load(std::function<void(std::string_view)> command)
{
    m_Command = std::move(command);
    SetTrack({});
}

void MediaCard::SetTrack(const Track& track)
{
    m_Playing = track.playing;
    m_Seconds = track.length.value_or(0.0f);
    m_At = track.at.value_or(0.0f);
    SetShown(m_Controls, track.known && track.plays);
    SetShown(m_Back, track.back);
    SetShown(m_Skip, track.skips);
    for (Deki2D::ShapeComponent* level : m_Levels)
    {
        SetShown(ObjectOf(level), track.known);
    }
    const bool idle = track.title.empty();
    SetTextFit(m_Title, !track.known ? "No answer" : !idle ? track.title : track.playing ? "Playing" : "Nothing playing");
    SetTextFit(m_Artist, track.artist);
    SetTextFit(m_Speaker, track.player);
    SetText(m_Length, m_Seconds > 0.0f ? Clock(static_cast<int>(m_Seconds)) : std::string());
    ShowPlaying();
    ShowProgress(true);
}

void MediaCard::SetCover(std::unique_ptr<Deki2D::Sprite> cover)
{
    if (!m_OwnCover)
    {
        return;
    }
    m_OwnCover->sprite = cover.get();
    // The old one goes only now that nothing draws it
    m_Cover = std::move(cover);
    SetShown(ObjectOf(m_OwnCover), m_Cover != nullptr);
}

void MediaCard::Play(bool play)
{
    m_Command(play ? "media_play" : "media_pause");
    m_Playing = play;
    ShowPlaying();
}

void MediaCard::ShowPlaying()
{
    if (m_PlayIcon)
    {
        m_PlayIcon->SetActive(!m_Playing);
    }
    if (m_PauseIcon)
    {
        m_PauseIcon->SetActive(m_Playing);
    }
}

void MediaCard::ShowProgress(bool force)
{
    const int second = static_cast<int>(m_At);
    if (force || second != m_ShownSecond)
    {
        m_ShownSecond = second;
        SetText(m_Elapsed, m_Seconds > 0.0f ? Clock(second) : std::string());
    }
    if (!m_Fill)
    {
        return;
    }
    // Whole pixels: the bar moves a pixel every second or so, not every frame.
    const float share = m_Seconds > 0.0f ? std::clamp(m_At / m_Seconds, 0.0f, 1.0f) : 0.0f;
    const int pixels = std::max(1, static_cast<int>(share * m_FillWidth * PixelsPerMeter()));
    if (force || pixels != m_ShownPixels)
    {
        m_ShownPixels = pixels;
        m_Fill->width = pixels / PixelsPerMeter();
        Deki::Object* o = m_Fill->GetOwner();
        o->SetLocalPosition(m_FillLeft + m_Fill->width * 0.5f, o->GetY());
    }
}

void MediaCard::Update(float seconds)
{
    if (m_Cover && m_OwnCover->sprite.Get() != m_Cover.get())
    {
        // Deki lets go of what is not from a file when it clears its own
        m_OwnCover->sprite = m_Cover.get();
    }
    if (m_Playing)
    {
        // The player says what comes next
        m_At = std::min(m_At + seconds, m_Seconds);
        ShowProgress(false);
    }
    // The level meter by the speaker's name, moving while it plays.
    // Kept small: sinf is slow on large angles
    m_LevelTime = std::fmod(m_LevelTime + seconds, 60.0f * kTwoPi);
    for (size_t i = 0; i < m_Levels.size(); ++i)
    {
        const float wave = m_Playing ? std::fabs(std::sin(m_LevelTime * (5.1f + 1.7f * i) + i * 1.3f)) : 0.0f;
        const float height = WholePixels((3.0f + 9.0f * wave) * OnePixel());
        if (m_Levels[i] && m_Levels[i]->height != height)
        {
            PlaceUp(m_Levels[i], m_LevelBase[i], height);
        }
    }
}

}
