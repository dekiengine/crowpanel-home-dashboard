#pragma once

// The panel as a picture on the wall, while nobody uses it. It comes up out of
// the dark over everything, goes on to the next picture now and then, and with
// the first touch it lifts off the panel, as a blind goes up.

#include "art/ArtSettings.h"
#include "art/Gallery.h"
#include "common/Parts.h"
#include "common/Style.h"

#include <array>
#include <optional>
#include <random>
#include <string>

namespace Home
{

class ArtScreen
{
public:
    void Wire(const Parts& parts, Gallery& gallery);
    // `idle`: seconds since the last touch. `time`: what the clock on it says.
    // `dark`: the screen is off, and there is no picture to see.
    void Update(float seconds, float idle, const ArtSettings& settings, const std::string& time, bool dark);
    // At once, whatever the settings say about when.
    void ShowNow() { m_Now = true; }
    // The panel is wanted back; with the next Update, so that this touch is
    // not one on what is under the picture.
    void Touched() { m_Now = false; }
    // It has the whole screen: the panel under it is switched off.
    bool IsUp() const { return m_Up; }
    // The same with the screen off, so that the touch that wakes it is on nothing
    bool IsDark() const { return m_Off; }

private:
    // Something written on the picture
    struct Caption
    {
        Deki2D::TextComponent* text = nullptr;
        // Behind it, where the photo is busy
        Deki2D::SpriteComponent* haze = nullptr;
    };

    // The panel is there again, and the picture lifts off it; Close is at once.
    void Lift();
    void Lifting(float seconds);
    // The picture goes, and its memory
    void Drop();
    void Close();
    void GoDark();
    // `picture`: that one, or any when it is empty.
    void AskNext(const ArtSettings& settings, const std::string& picture);
    // Whether it is time for another one: the time is up, a photo came to Home
    // Assistant, or the one on the wall is gone from it. That new one, if any,
    // in `picture`.
    bool Due(const ArtSettings& settings, std::string& picture);
    void Put(Gallery::Ready next, const ArtSettings& settings);
    // `there`: how much of it has come up, 0 to 1.
    void Write(const Caption& caption, const Blend& blend, float there);
    // The photographer's name: in the top right corner of a photo, under the
    // right end of one on a mat.
    void ShowCredit();
    void ShowTime(const ArtSettings& settings, const std::string& time);
    void SetPanel(bool shown);

    Gallery* m_Gallery = nullptr;
    Deki::Object* m_Root = nullptr;
    Deki2D::ShapeComponent* m_Back = nullptr;
    Deki2D::ShapeComponent* m_Edge = nullptr;
    Deki2D::SpriteComponent* m_Picture = nullptr;
    Caption m_Time;
    Caption m_Credit;
    // Where the scene puts the name, on a photo with no mat
    float m_CreditX = 0.0f;
    float m_CreditY = 0.0f;
    Deki2D::ShapeComponent* m_Veil = nullptr;
    // What is under it, and which of those were on
    std::array<Deki::Object*, 7> m_Panel{};
    std::array<bool, 7> m_WasOn{};

    // Under the picture's lower edge as it lifts
    std::array<Deki::Object*, 2> m_Shadows{};
    float m_RootX = 0.0f;
    float m_RootY = 0.0f;
    float m_BackTall = 0.0f;
    // How far it has lifted, 0 to 1; nothing while it does not
    std::optional<float> m_Lifted;

    bool m_Now = false;
    bool m_Up = false;
    bool m_Off = false;
    // The one on the wall, and the one to follow
    Gallery::Ready m_Shown;
    std::optional<Gallery::Ready> m_Next;
    ArtSettings::Mat m_ShownMat = ArtSettings::Mat::None;
    int m_Ticket = 0;
    std::string m_Last;
    std::string m_ShownId;
    // What the gallery had when it was last looked at
    int m_Seen = 0;
    // Those in a row that could not be read
    int m_Failed = 0;
    // How dark, 0 to 1
    float m_Dark = 0.0f;
    float m_Seconds = 0.0f;
    std::minstd_rand m_Random;
};

}
