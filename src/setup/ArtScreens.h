#pragma once

// How the panel looks while nobody uses it: whether art shows, after how long,
// which pictures, how they are framed, and who took them. It is changed as it
// is set, without a "Done".

#include "art/ArtSettings.h"
#include "art/Gallery.h"
#include "common/Parts.h"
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
    void Wire(const Parts& parts, Gallery& gallery, ArtSettings& settings, std::function<void()> showNow);

    void ShowArt(SetupView& view);
    // A screen of this kind shows now.
    void Shows(SetupView::Kind kind);
    // Each frame while the setup is open.
    void Update();
    // "After 5 minutes", or "Off"
    std::string Summary() const;

private:
    void ShowPhotographers(SetupView& view);
    void ShowPictures(SetupView& view);
    void AskPictures();
    void DropPictures();
    void UpdatePictures();
    void PutTicks();

    SetupScreens& m_Screens;
    Gallery* m_Gallery = nullptr;
    ArtSettings* m_ArtSettings = nullptr;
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
