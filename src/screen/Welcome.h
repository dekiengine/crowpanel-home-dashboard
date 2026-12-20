#pragma once

// What a new panel shows: the two steps to somebody's home, joining the Wi-Fi
// and signing in to Home Assistant. It takes the place of the tiles until
// there is a home to show.

#include "common/Parts.h"
#include "common/Style.h"
#include "screen/WiFiPage.h"

#include <array>
#include <functional>
#include <string>

namespace Home
{

class Welcome
{
public:
    // Each opens the page where that step is done.
    void Wire(const Parts& parts, std::function<void()> wifi, std::function<void()> home);
    void Update(const WiFiPage& wifi);

private:
    enum : int
    {
        kWifi,
        kHome,
        kSteps,
    };
    struct Step
    {
        Deki::Object* number = nullptr;
        Deki::Object* check = nullptr;
        Deki2D::TextComponent* note = nullptr;
        Deki2D::ShapeComponent* go = nullptr;
        Deki2D::TextComponent* goText = nullptr;
    };
    // `next`: the one to do now
    static void Show(const Step& step, bool done, bool next, const std::string& note, const std::string& go);

    std::array<Step, kSteps> m_Steps{};
};

}
