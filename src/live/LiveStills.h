#pragma once

// What the cameras on the screen see now: a picture of each, asked for again
// every few seconds, and for the largest few their moving picture
// (CameraStream) once it comes. One that is off the screen is not asked, and
// its picture let go.

#include "live/CameraStream.h"
#include "live/HomePictures.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace Home
{

class LiveStills
{
public:
    static constexpr size_t kMost = 8;
    struct Want
    {
        std::string camera;
        // In pixels
        int width = 0;
        int height = 0;
        float round = 0.0f;
        int shade = 0;

        bool operator==(const Want&) const = default;
    };

    // Moving pictures at once: each takes a connection, and reading its
    // pictures most of a processor
    static constexpr size_t kMostMoving = 2;

    void Start(HomePictures& pictures, const std::string& server, const std::string& token);
    // Those that show now.
    void Show(const std::vector<Want>& wants);
    // The home cannot be reached: why there is none is known.
    void Rest(bool rests) { m_Rests = rests; }
    // Those there are stay as they are: while a finger moves something, or the
    // panel is changed, the processor and the screen are for that.
    void Hold(bool holds) { m_Holds = holds; }
    // Whether there is a new picture, or word that there is none.
    bool Update(float seconds);
    // Of one that shows; nothing while there is none. It stays until the next
    // Update.
    Deki2D::Sprite* Of(const Want& want) const;
    // Why there is none, for the tile: empty while it is still asked for
    std::string_view Says(const Want& want) const;

private:
    struct Still
    {
        Want want{};
        std::unique_ptr<Deki2D::Sprite> picture{};
        // Seconds it is old
        float age = 0.0f;
        // Until it is asked for again
        float wait = 0.0f;
        // Seconds it is waited for, and how close its moving picture is: a
        // still is drawn as that is, or it would jump where one follows the other
        float waited = 0.0f;
        float closer = 1.0f;
        bool asked = false;
        HomePictures::Trouble trouble = HomePictures::Trouble::None;
        // Of m_Streams, its moving picture; -1 for none
        int stream = -1;
        // Home Assistant has no moving picture of it
        bool onlyStills = false;
    };

    const Still* Find(const Want& want) const;
    // The largest that show get the moving pictures there are.
    void ShareStreams();
    void LetGo(Still& still);

    HomePictures* m_Pictures = nullptr;
    std::array<Still, kMost> m_Stills{};
    std::array<CameraStream, kMostMoving> m_Streams{};
    // Shown until this frame, and until the one before
    std::vector<std::unique_ptr<Deki2D::Sprite>> m_Old;
    std::vector<std::unique_ptr<Deki2D::Sprite>> m_Older;
    bool m_Rests = false;
    bool m_Holds = false;
};

}
