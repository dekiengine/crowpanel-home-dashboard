#pragma once

#include "common/HomeClock.h"
#include "common/Parts.h"
#include "common/Style.h"
#include "ha/Cards.h"
#include "live/CameraStream.h"
#include "live/HomePictures.h"
#include "screen/MorePage.h"

#include <string>

namespace Home
{

// The camera at somebody's own front door, on the door's card: its moving
// picture while the card is on the screen, with the time; until there is one,
// why. A camera Home Assistant has no moving picture of gives a new still every
// few seconds. A home without a camera has no picture there.
class LiveCamera
{
public:
    void Wire(const Parts& parts, const HomeSetup& setup, const MorePage& page, HomePictures& pictures);
    // `online`: Home Assistant is there to ask.
    void Update(float seconds, bool online, const HomeClock::Time& now);

private:
    // A still every few seconds
    void Stills(bool showing, bool online, const HomeClock::Time& now);
    void Put(std::unique_ptr<Deki2D::Sprite> sprite, const HomeClock::Time& now);
    // Why there is no picture; empty when there is one.
    void Say(std::string_view note);
    void RoundCorners(Deki2D::Sprite& sprite) const;

    HomePictures* m_Pictures = nullptr;
    CameraStream m_Stream;
    std::string m_Path;
    std::string m_LivePath;
    Deki::Object* m_Card = nullptr;
    // While there is no picture
    Deki::Object* m_Icon = nullptr;
    MorePage::Behind m_Behind;
    Deki2D::SpriteComponent* m_Picture = nullptr;
    Deki::Object* m_TimeBack = nullptr;
    Deki2D::TextComponent* m_Time = nullptr;
    Deki2D::TextComponent* m_Note = nullptr;

    std::unique_ptr<Deki2D::Sprite> m_Shown;
    // Seconds since it came
    float m_Age = 0.0f;
    bool m_Asked = false;
    // Until the next is asked for
    float m_Wait = 0.0f;
};

}
