#include "cards/MediaCard.h"

#include "InputCollider.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
// Every song has a sound of its own, always the same
uint32_t SeedOf(std::string_view title)
{
    uint32_t seed = 2166136261u;
    for (const char c : title)
    {
        seed = (seed ^ static_cast<uint8_t>(c)) * 16777619u;
    }
    return seed;
}
}

void MediaCard::Wire(const Parts& parts, int which, std::function<void(std::string_view)> command)
{
    m_Command = std::move(command);
    const std::string name = std::format("Music {} ", which);
    m_Title = parts.Get<Deki2D::TextComponent>(name + "title");
    m_Artist = parts.Get<Deki2D::TextComponent>(name + "artist");
    m_Speaker = parts.Get<Deki2D::TextComponent>(name + "speaker");
    m_PlayIcon = parts.Find(name + "play icon");
    m_PauseIcon = parts.Find(name + "pause icon");
    m_SideIcons = { parts.Get<Deki2D::SpriteComponent>(name + "prev icon"),
                    parts.Get<Deki2D::SpriteComponent>(name + "next icon") };
    m_Wave = parts.Get<TicksComponent>(name + "wave");
    m_PlainCover = parts.Get<Deki2D::ShapeComponent>(name + "cover none");
    m_OwnCover = parts.Get<Deki2D::SpriteComponent>(name + "cover own");
    m_Controls = parts.Find(name + "controls");
    m_Back = ObjectOf(parts.HomeButton(name + "prev", [this] { m_Command("media_previous_track"); }));
    m_PlayButton = ObjectOf(parts.HomeButton(name + "play", [this] { Play(!m_Playing); }));
    m_Skip = ObjectOf(parts.HomeButton(name + "next", [this] { m_Command("media_next_track"); }));
    const std::array buttons{ m_Back, m_PlayButton, m_Skip };
    for (size_t i = 0; i < buttons.size(); ++i)
    {
        m_Hits[i] = buttons[i] ? buttons[i]->GetComponent<DekiInput::InputCollider>() : nullptr;
    }
    SetTrack({});
}

// Beside each other on a wide tile; one under the other on a tall one; and on
// the largest the buttons are under the rest.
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
    const bool tall = big && w < 300.0f;
    const float edge = big ? 18.0f : 15.0f;
    const float side = EvenPixels(tall ? std::min(h - 168.0f, w - 2.0f * edge) : big ? h - 142.0f : h - 2.0f * edge);
    const float coverX = tall ? w * 0.5f : edge + side * 0.5f;
    const float coverY = edge + side * 0.5f;
    if (m_PlainCover)
    {
        m_PlainCover->width = m_PlainCover->height = side * OnePixel();
        frame.Put(m_PlainCover->GetOwner(), coverX, coverY);
    }
    frame.Put(ObjectOf(m_OwnCover), coverX, coverY);
    // One of another size stays until the new one is there (LiveFaces)
    m_CoverSide = static_cast<int>(side);

    // The buttons, by their middle
    const float buttonsX = big ? w * 0.5f : w - 57.0f;
    const float buttonsY = big ? h - 46.0f : h * 0.5f;
    const float step = tall ? 64.0f : 82.0f;
    frame.Put(m_Back, buttonsX - step, buttonsY);
    frame.Put(m_PlayButton, buttonsX, buttonsY);
    frame.Put(m_Skip, buttonsX + step, buttonsY);

    const float left = tall ? edge : edge + side + 20.0f;
    const float right = big ? w - edge : buttonsX - 50.0f;
    const float titleY = tall ? coverY + side * 0.5f + 20.0f : big ? coverY - 22.0f : h * 0.5f - 30.0f;
    frame.Put(m_Title, left, right, titleY);
    frame.Put(m_Artist, left, right, titleY + 28.0f);
    frame.Put(m_Speaker, left, right, titleY + 54.0f);
    if (m_Wave)
    {
        const float from = big ? edge : left;
        const float wide = EvenPixels(right - from);
        m_Wave->width = std::max(16.0f, wide) * OnePixel();
        m_Wave->height = (tall ? 30.0f : 44.0f) * OnePixel();
        frame.Put(m_Wave->GetOwner(), from + wide * 0.5f, big ? h - (tall ? 100.0f : 102.0f) : h * 0.5f + 20.0f);
    }
    ShowParts();
    ShowProgress();
}

void MediaCard::ShowParts()
{
    const bool works = m_Track.known && m_Track.plays && !m_Frame.rests;
    SetShown(m_Controls, works);
    // One button where there is room for one
    const bool big = m_Frame.IsBig();
    SetShown(m_Back, big && m_Track.back);
    SetShown(m_Skip, big && m_Track.skips);
    const bool beside = big && m_Frame.width > 300.0f;
    SetShown(ObjectOf(m_Artist), beside);
    SetShown(ObjectOf(m_Speaker), beside);
    if (m_Wave)
    {
        m_Wave->seed = SeedOf(m_Track.title);
    }
    const bool idle = m_Track.title.empty();
    SetTextFit(m_Title, !m_Track.heard    ? std::string()
                        : !m_Track.known  ? std::string("No answer")
                        : !idle           ? m_Track.title
                        : m_Track.playing ? std::string("Playing")
                                          : std::string("Nothing playing"));
    SetTextFit(m_Artist, m_Track.artist);
    SetTextFit(m_Speaker, m_Track.player);
}

void MediaCard::SetTrack(const Track& track)
{
    m_Track = track;
    m_Playing = track.playing;
    // Without where it is there is nothing to show of its length
    m_Seconds = track.at ? track.length.value_or(0.0f) : 0.0f;
    m_At = track.at.value_or(0.0f);
    ShowParts();
    ShowPlaying();
    ShowProgress();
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

void MediaCard::Rest(bool rests)
{
    if (auto* play = m_PlayButton ? m_PlayButton->GetComponent<Deki2D::ShapeComponent>() : nullptr)
    {
        play->color = rests ? kTrack : kAccent;
    }
    for (Deki::Object* o : { m_PlayIcon, m_PauseIcon })
    {
        if (auto* icon = o ? o->GetComponent<Deki2D::SpriteComponent>() : nullptr)
        {
            icon->tintColor = rests ? kDim : kDarkText;
        }
    }
    for (Deki2D::SpriteComponent* icon : m_SideIcons)
    {
        if (icon)
        {
            icon->tintColor = rests ? kDim : kText;
        }
    }
    if (m_Wave)
    {
        m_Wave->away = rests;
    }
    if (m_Title)
    {
        m_Title->SetColor(rests ? kDim : kText);
    }
}

void MediaCard::ShowPlaying()
{
    SetShown(m_PlayIcon, !m_Playing);
    SetShown(m_PauseIcon, m_Playing);
}

// It is drawn anew only when one more stroke is lit.
void MediaCard::ShowProgress()
{
    if (m_Wave)
    {
        // What nobody knows the length of plays all the time
        m_Wave->share = m_Seconds > 0.0f ? m_At / m_Seconds : m_Playing ? 1.0f : 0.0f;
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
    ShowProgress();
}

}
