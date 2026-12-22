#pragma once

// How the panel looks while nobody uses it: whether art shows, after how long,
// where the pictures come from and which, how they are framed, and who took
// them. It is changed as it is set, without a "Done".

#include "art/ArtSettings.h"
#include "art/Gallery.h"
#include "common/Parts.h"
#include "live/HomePhotos.h"
#include "setup/SetupScreens.h"

#include <array>
#include <functional>
#include <string>

namespace Home
{

class ArtScreens
{
public:
    explicit ArtScreens(SetupScreens& screens)
        : m_Screens(screens)
    {
    }

    // `showNow`: the picture, at once.
    void Wire(const Parts& parts, Gallery& gallery, ArtSettings& settings, HomePhotos& photos,
              std::function<void()> showNow);

    void ShowArt(SetupView& view);
    // A screen of this kind shows now.
    void Shows(SetupView::Kind kind);
    // Each frame while the setup is open.
    void Update();
    // "After 5 minutes", or "Off"
    std::string Summary() const;

private:
    void ShowPhotographers(SetupView& view);
    void ShowFrom(SetupView& view);
    // The folders of Home Assistant's Media, in one of them
    void ShowFolders(SetupView& view, const MediaItem& folder);
    // They come from there now
    void SetFrom(std::string from, std::string name);
    // This screen says what there is in Home Assistant
    void Follow(const SetupView& view);
    void ShowPictures(SetupView& view);
    void AskPictures();
    void DropPictures();
    void UpdatePictures();
    void PutTicks();

    SetupScreens& m_Screens;
    Gallery* m_Gallery = nullptr;
    ArtSettings* m_ArtSettings = nullptr;
    HomePhotos* m_Photos = nullptr;
    // What the photos were when the screen was made, and how deep that one is:
    // it is made again when they change
    int m_Changes = 0;
    size_t m_Depth = 0;
    std::string m_Title;
    // How deep "Photos from" is: back there once a folder is picked
    size_t m_FromDepth = 0;
    // A folder was asked for since that showed
    bool m_Browsing = false;
    std::function<void()> m_ShowNow;

    static constexpr size_t kPictures = 12;
    struct Thumb
    {
        Deki::Object* tile = nullptr;
        Deki2D::SpriteComponent* art = nullptr;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::ShapeComponent* tick = nullptr;
        Deki::Object* check = nullptr;
        // Of the gallery; 0 once it is there
        int ticket = 0;
        Gallery::Ready picture{};
    };
    Deki::Object* m_PicturePart = nullptr;
    std::array<Thumb, kPictures> m_Thumbs{};
    // The first of them that shows
    size_t m_FirstPicture = 0;
};

}
