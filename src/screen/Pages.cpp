#include "screen/Pages.h"

#include "CameraComponent.h"

#include <utility>

namespace Home
{

namespace
{
// A page sliding in or out
constexpr float kSlideSeconds = 0.32f;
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
    m_Home = home ? tiles : welcome;
    m_Rail = home ? rail : nullptr;
    // Off what the camera shows, whatever the screen's size and shape
    const Deki::Engine& engine = Deki::Engine::GetInstance();
    const auto* camera = parts.Get<DekiRendering::CameraComponent>("Camera");
    const float width = camera ? camera->GetVisibleWidth(engine.GetScreenWidth(), engine.GetScreenHeight()) : 0.0f;
    const float height = camera ? camera->GetVisibleHeight(engine.GetScreenWidth(), engine.GetScreenHeight()) : 0.0f;
    // In place at once: its cards settle in, as the tiles do
    Place(m_More, parts.Find("Page more"), 0.0f, 0.0f);
    Place(m_Wifi, parts.Find("Page wifi"), 0.0f, -height);
    Place(m_Setup, parts.Find("Page setup"), 0.0f, -height);
    parts.Button("Wifi done", [this] { ShowWifi(false); });
}

// The sheet waits off screen, switched off, until it is shown.
void Pages::Place(Sheet& sheet, Deki::Object* root, float awayX, float awayY)
{
    sheet.root = root;
    if (!root)
    {
        return;
    }
    sheet.homeX = root->GetX();
    sheet.homeY = root->GetY();
    sheet.awayX = awayX;
    sheet.awayY = awayY;
    root->SetLocalPosition(sheet.homeX + awayX, sheet.homeY + awayY);
    root->SetActive(false);
}

void Pages::Show(Sheet& sheet, bool show)
{
    if (!sheet.root || sheet.want == show)
    {
        return;
    }
    sheet.want = show;
    if (sheet.awayX == 0.0f && sheet.awayY == 0.0f)
    {
        // It does not slide: there or not
        sheet.shown = show ? 1.0f : 0.0f;
        if (!show)
        {
            sheet.root->SetActive(false);
        }
    }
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
    if ((wifi || setup) && m_More.want)
    {
        SetShown(m_More.root, true);
    }
}

void Pages::Update(float seconds)
{
    for (Sheet* sheet : { &m_More, &m_Wifi, &m_Setup })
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
        sheet->root->SetLocalPosition(WholePixels(sheet->homeX + sheet->awayX * away),
                                      WholePixels(sheet->homeY + sheet->awayY * away));
        if (sheet->shown == 0.0f)
        {
            sheet->root->SetActive(false);
        }
    }
    const bool over = m_Wifi.Covers() || m_Setup.Covers();
    const bool homeShown = !m_More.Covers() && !over;
    if (m_Home && m_Home->IsActive() != homeShown)
    {
        m_Home->SetActive(homeShown);
    }
    if (over)
    {
        SetShown(m_More.root, false);
    }
    if (m_Setup.Covers())
    {
        SetShown(m_Wifi.root, false);
    }
    SetShown(m_Rail, !over);
}

}
