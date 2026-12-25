#include "screen/Pages.h"

#include "CameraComponent.h"

#include <utility>

namespace Home
{

namespace
{
// A page sliding in or out
constexpr float kSlideSeconds = 0.32f;
// In pixels: as wide as the menu
constexpr float kHeaderMoves = -76.0f;
}

void Pages::Wire(const Parts& parts, bool home, std::function<void()> wifiOpened)
{
    m_WifiOpened = std::move(wifiOpened);
    Deki::Object* const tiles = parts.Find("Page home");
    Deki::Object* const welcome = parts.Find("Page welcome");
    Deki::Object* const rail = parts.Find("Rail");
    SetShown(tiles, home);
    SetShown(rail, home);
    SetShown(welcome, !home);
    m_HeaderLeft = parts.Find("Header left");
    m_Home = home ? tiles : welcome;
    m_Rail = home ? rail : nullptr;
    // Off what the camera shows, whatever the screen's size and shape
    const Deki::Engine& engine = Deki::Engine::GetInstance();
    const auto* camera = parts.Get<DekiRendering::CameraComponent>("Camera");
    const float height = camera ? camera->GetVisibleHeight(engine.GetScreenWidth(), engine.GetScreenHeight()) : 0.0f;
    Place(m_Wifi, parts.Find("Page wifi"), height);
    Place(m_Setup, parts.Find("Page setup"), height);
    parts.Button("Wifi back",
                 [this]
                 {
                     const auto back = std::exchange(m_AfterWifi, nullptr);
                     ShowWifi(false);
                     if (back)
                     {
                         back();
                     }
                 });
}

// The sheet waits off screen, switched off, until it is shown.
void Pages::Place(Sheet& sheet, Deki::Object* root, float away)
{
    sheet.root = root;
    if (!root)
    {
        return;
    }
    sheet.homeX = root->GetX();
    sheet.homeY = root->GetY();
    sheet.away = away;
    root->SetLocalPosition(sheet.homeX, sheet.homeY - away);
    root->SetActive(false);
}

void Pages::Show(Sheet& sheet, bool show)
{
    if (!sheet.root || sheet.want == show)
    {
        return;
    }
    sheet.want = show;
    const bool wifi = &sheet == &m_Wifi;
    if (show)
    {
        sheet.root->SetActive(true);
        if (wifi && m_WifiOpened)
        {
            m_WifiOpened();
        }
        return;
    }
    // The pages under it show again as it slides off.
    const bool setup = &sheet == &m_Setup;
    if (setup && m_Wifi.want)
    {
        SetShown(m_Wifi.root, true);
        return;
    }
    SetShown(m_Home, true);
}

void Pages::Update(float seconds)
{
    for (Sheet* sheet : { &m_Wifi, &m_Setup })
    {
        if (!sheet->root)
        {
            continue;
        }
        const float goal = sheet->want ? 1.0f : 0.0f;
        if (sheet->shown == goal)
        {
            continue;
        }
        sheet->shown = MoveTowards(sheet->shown, goal, seconds / kSlideSeconds);
        const float away = 1.0f - EaseInOut(sheet->shown);
        sheet->root->SetLocalPosition(WholePixels(sheet->homeX), WholePixels(sheet->homeY - sheet->away * away));
        if (sheet->shown == 0.0f)
        {
            sheet->root->SetActive(false);
        }
    }
    const bool over = m_Wifi.Covers() || m_Setup.Covers();
    SetShown(m_Home, !over);
    if (m_Setup.Covers())
    {
        SetShown(m_Wifi.root, false);
    }
    SetShown(m_Rail, !over);
    // Without the menu under it the header starts where the page does
    if (m_HeaderLeft)
    {
        const float x = over || !m_Rail ? kHeaderMoves * OnePixel() : 0.0f;
        if (m_HeaderLeft->GetX() != x)
        {
            m_HeaderLeft->SetLocalPosition(x, 0.0f);
        }
    }
}

}
