#pragma once

// What a large tile shows of a music player: the cover of what plays, its title
// and the buttons, and on the largest how far it is (LiveFaces).

#include "cards/FaceFrame.h"
#include "common/Parts.h"
#include "common/Style.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace DekiInput
{
class InputCollider;
}

namespace Home
{

class MediaCard
{
public:
    // What the player is doing.
    struct Track
    {
        // Home Assistant said something of it
        bool heard = false;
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

    // `which` of the faces in the scene; `command`: "media_play",
    // "media_next_track"...
    void Wire(const Parts& parts, int which, std::function<void(std::string_view command)> command);
    void Place(const FaceFrame& frame);
    void SetTrack(const Track& track);
    // Of what is playing; nothing for the plain one.
    void SetCover(std::unique_ptr<Deki2D::Sprite> cover);
    // The side of the cover, in pixels, as there is room for it
    int CoverSide() const { return m_CoverSide; }
    void Update(float seconds);
    // What takes a touch on it
    const std::array<DekiInput::InputCollider*, 3>& Hits() const { return m_Hits; }

private:
    void Play(bool play);
    void ShowPlaying();
    void ShowProgress(bool force);
    void ShowParts();

    FaceFrame m_Frame;
    Track m_Track;
    int m_CoverSide = 0;

    Deki2D::TextComponent* m_Title = nullptr;
    Deki2D::TextComponent* m_Artist = nullptr;
    Deki2D::TextComponent* m_Speaker = nullptr;
    Deki2D::TextComponent* m_Elapsed = nullptr;
    Deki2D::TextComponent* m_Length = nullptr;
    Deki::Object* m_PlayIcon = nullptr;
    Deki::Object* m_PauseIcon = nullptr;
    Deki::Object* m_Progress = nullptr;
    Deki2D::ShapeComponent* m_Groove = nullptr;
    Deki2D::ShapeComponent* m_Fill = nullptr;
    // The groove's left end and width, in pixels
    float m_FillLeft = 0.0f;
    float m_FillWidth = 0.0f;
    float m_FillAt = 0.0f;
    std::array<Deki2D::ShapeComponent*, 3> m_Levels{};
    float m_LevelBase = 0.0f;

    Deki2D::ShapeComponent* m_PlainCover = nullptr;
    Deki2D::SpriteComponent* m_OwnCover = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_Cover;
    Deki::Object* m_Controls = nullptr;
    Deki::Object* m_Back = nullptr;
    Deki::Object* m_Skip = nullptr;
    Deki::Object* m_PlayButton = nullptr;
    std::array<DekiInput::InputCollider*, 3> m_Hits{};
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
