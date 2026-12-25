#include "cards/MediaCard.h"

#include "InputCollider.h"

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

void MediaCard::Wire(const Parts& parts, int which, std::function<void(std::string_view)> command)
{
    m_Command = std::move(command);
    const std::string name = std::format("Music {} ", which);
    m_Title = parts.Get<Deki2D::TextComponent>(name + "title");
    m_Artist = parts.Get<Deki2D::TextComponent>(name + "artist");
    m_Speaker = parts.Get<Deki2D::TextComponent>(name + "speaker");
    m_Elapsed = parts.Get<Deki2D::TextComponent>(name + "elapsed");
    m_Length = parts.Get<Deki2D::TextComponent>(name + "length");
    m_PlayIcon = parts.Find(name + "play icon");
    m_PauseIcon = parts.Find(name + "pause icon");
    m_Progress = parts.Find(name + "progress");
    m_Groove = parts.Get<Deki2D::ShapeComponent>(name + "track");
    m_Fill = parts.Get<Deki2D::ShapeComponent>(name + "fill");
    for (size_t i = 0; i < m_Levels.size(); ++i)
    {
        m_Levels[i] = parts.Get<Deki2D::ShapeComponent>(std::format("{}level {}", name, i));
    }
    m_PlainCover = parts.Get<Deki2D::ShapeComponent>(name + "cover none");
    m_OwnCover = parts.Get<Deki2D::SpriteComponent>(name + "cover own");
    m_Controls = parts.Find(name + "controls");
    m_Back = ObjectOf(parts.Button(name + "prev", [this] { m_Command("media_previous_track"); }));
    m_PlayButton = ObjectOf(parts.Button(name + "play", [this] { Play(!m_Playing); }));
    m_Skip = ObjectOf(parts.Button(name + "next", [this] { m_Command("media_next_track"); }));
    const std::array buttons{ m_Back, m_PlayButton, m_Skip };
    for (size_t i = 0; i < buttons.size(); ++i)
    {
        m_Hits[i] = buttons[i] ? buttons[i]->GetComponent<DekiInput::InputCollider>() : nullptr;
    }
    SetTrack({});
}

// Beside each other on a wide tile; on a big one the buttons are under the rest.
void MediaCard::Place(const FaceFrame& frame)
{
    if (frame == m_Frame)
    {
        return;
    }
    m_Frame = frame;
    const float w = frame.width;
    const float h = frame.height;
    const bool big = frame.IsBig();
    const float edge = big ? 16.0f : 14.0f;
    const float side = EvenPixels(big ? std::min({ h - 128.0f, w * 0.42f, 200.0f })
                                      : std::min({ h - 2.0f * edge, w * 0.36f, 118.0f }));
    const float coverY = big ? edge + side * 0.5f : h * 0.5f;
    const float coverX = edge + side * 0.5f;
    if (m_PlainCover)
    {
        m_PlainCover->width = m_PlainCover->height = side * OnePixel();
        frame.Put(m_PlainCover->GetOwner(), coverX, coverY);
    }
    frame.Put(ObjectOf(m_OwnCover), coverX, coverY);
    // One of another size stays until the new one is there (LiveFaces)
    m_CoverSide = static_cast<int>(side);

    const float left = edge + side + edge;
    const float right = w - 16.0f;
    const float middle = big ? coverY - 26.0f : h * 0.5f - 38.0f;
    frame.Put(m_Title, left, right, middle);
    frame.Put(m_Artist, left, right, middle + (big ? 28.0f : 24.0f));
    frame.Put(m_Speaker, left, right - 26.0f, middle + 54.0f);

    // The buttons, by their middle
    const float buttonsX = big ? w * 0.5f : left + 74.0f;
    const float buttonsY = big ? h - 36.0f : h * 0.5f + 34.0f;
    frame.Put(m_Back, buttonsX - 54.0f, buttonsY);
    frame.Put(m_PlayButton, buttonsX, buttonsY);
    frame.Put(m_Skip, buttonsX + 54.0f, buttonsY);
    const float levelsY = big ? middle + 60.0f : buttonsY + 6.0f;
    for (size_t i = 0; i < m_Levels.size(); ++i)
    {
        frame.Put(ObjectOf(m_Levels[i]), right - 14.5f + 6.0f * static_cast<float>(i), levelsY);
    }
    m_LevelBase = (h * 0.5f - levelsY) * OnePixel();

    if (m_Groove)
    {
        m_FillLeft = edge;
        m_FillWidth = EvenPixels(w - 2.0f * edge);
        m_FillAt = h - 98.0f;
        // The fill lies in it, with a wall all round
        m_Groove->width = (m_FillWidth + 6.0f) * OnePixel();
        frame.Put(m_Groove->GetOwner(), m_FillLeft + m_FillWidth * 0.5f, m_FillAt);
    }
    frame.Put(m_Elapsed, edge, edge + 68.0f, m_FillAt + 16.0f);
    frame.Put(m_Length, w - edge - 68.0f, w - edge, m_FillAt + 16.0f);
    ShowParts();
    ShowProgress(true);
}

void MediaCard::ShowParts()
{
    const bool works = m_Track.known && m_Track.plays && !m_Frame.rests;
    SetShown(m_Controls, works);
    SetShown(m_Back, m_Track.back);
    SetShown(m_Skip, m_Track.skips);
    SetShown(m_Progress, m_Frame.IsBig() && m_Seconds > 0.0f);
    SetShown(ObjectOf(m_Speaker), m_Frame.IsBig());
    for (Deki2D::ShapeComponent* level : m_Levels)
    {
        SetShown(ObjectOf(level), m_Playing);
    }
    const bool idle = m_Track.title.empty();
    SetTextFit(m_Title, !m_Track.heard    ? std::string()
                        : !m_Track.known  ? std::string("No answer")
                        : !idle           ? m_Track.title
                        : m_Track.playing ? std::string("Playing")
                                          : std::string("Nothing playing"));
    // Where there is one line for both, whose music it is comes first
    SetTextFit(m_Artist, m_Track.artist.empty() && !m_Frame.IsBig() ? m_Track.player : m_Track.artist);
    SetTextFit(m_Speaker, m_Track.player);
}

void MediaCard::SetTrack(const Track& track)
{
    m_Track = track;
    m_Playing = track.playing;
    // Without where it is there is nothing to show of its length
    m_Seconds = track.at ? track.length.value_or(0.0f) : 0.0f;
    m_At = track.at.value_or(0.0f);
    SetText(m_Length, m_Seconds > 0.0f ? Clock(static_cast<int>(m_Seconds)) : std::string());
    ShowParts();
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
    SetShown(m_PlayIcon, !m_Playing);
    SetShown(m_PauseIcon, m_Playing);
    for (Deki2D::ShapeComponent* level : m_Levels)
    {
        SetShown(ObjectOf(level), m_Playing);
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
    const int pixels = std::max(1, static_cast<int>(share * m_FillWidth));
    if (force || pixels != m_ShownPixels)
    {
        m_ShownPixels = pixels;
        m_Fill->width = static_cast<float>(pixels) * OnePixel();
        m_Frame.Put(m_Fill->GetOwner(), m_FillLeft + static_cast<float>(pixels) * 0.5f, m_FillAt);
    }
}

void MediaCard::Update(float seconds)
{
    if (m_Cover && m_OwnCover->sprite.Get() != m_Cover.get())
    {
        // Deki lets go of what is not from a file when it clears its own
        m_OwnCover->sprite = m_Cover.get();
    }
    if (!m_Playing)
    {
        return;
    }
    // The player says what comes next
    m_At = std::min(m_At + seconds, m_Seconds);
    ShowProgress(false);
    // The level meter, moving while it plays.
    // Kept small: sinf is slow on large angles
    m_LevelTime = std::fmod(m_LevelTime + seconds, 60.0f * kTwoPi);
    for (size_t i = 0; i < m_Levels.size(); ++i)
    {
        const float turn = static_cast<float>(i);
        const float wave = std::fabs(std::sin(m_LevelTime * (5.1f + 1.7f * turn) + turn * 1.3f));
        const float height = WholePixels((3.0f + 9.0f * wave) * OnePixel());
        if (m_Levels[i] && m_Levels[i]->height != height)
        {
            PlaceUp(m_Levels[i], m_LevelBase, height);
        }
    }
}

}
