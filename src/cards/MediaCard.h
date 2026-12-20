#pragma once

#include "common/Parts.h"
#include "common/Style.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

// The music player, which Home Assistant works (LiveHome).
class MediaCard
{
public:
    // What the player is doing.
    struct Track
    {
        bool known = false;
        bool playing = false;
        // It can be told to play or to pause
        bool plays = true;
        // The player's own name
        std::string player;
        std::string title;
        std::string artist;
        // Seconds; nothing for a radio, say
        std::optional<float> length;
        std::optional<float> at;
        // It has one before, and one after
        bool back = true;
        bool skips = true;

        bool operator==(const Track&) const = default;
    };

    // `command`: "media_play", "media_next_track"...
    void Load(std::function<void(std::string_view command)> command);
    void SetTrack(const Track& track);
    // Of what is playing; nothing for the plain one.
    void SetCover(std::unique_ptr<Deki2D::Sprite> cover);

    void Wire(const Parts& parts);
    void Update(float seconds);

private:
    void Play(bool play);
    void ShowPlaying();
    void ShowProgress(bool force);

    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Artist = nullptr;
    Deki2D::TextComponent* m_Elapsed = nullptr;
    Deki2D::TextComponent* m_Length = nullptr;
    Deki::Object* m_PlayIcon = nullptr;
    Deki::Object* m_PauseIcon = nullptr;
    Deki2D::ShapeComponent* m_Fill = nullptr;
    float m_FillLeft = 0.0f;
    // The track's whole width
    float m_FillWidth = 0.0f;
    std::array<Deki2D::ShapeComponent*, 3> m_Levels{};
    std::array<float, 3> m_LevelBase{};

    Deki::Object* m_PlainCover = nullptr;
    Deki2D::SpriteComponent* m_OwnCover = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_Cover;
    Deki::Object* m_Controls = nullptr;
    Deki::Object* m_Back = nullptr;
    Deki::Object* m_Skip = nullptr;
    Deki2D::TextComponent* m_Speaker = nullptr;
    std::function<void(std::string_view)> m_Command;

    // The track's length in seconds, 0 when nobody says
    float m_Seconds = 0.0f;
    // Seconds into the track
    float m_At = 0.0f;
    bool m_Playing = false;
    int m_ShownSecond = -1;
    int m_ShownPixels = -1;
    float m_LevelTime = 0.0f;
};

}
