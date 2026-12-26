#include "art/ArtScreen.h"

#include <deki/Time.h>

#include <algorithm>
#include <format>
#include <utility>
#include <vector>

namespace Home
{

namespace
{
constexpr float kFadeSeconds = 0.8f;
// So many photos of Home Assistant in a row that do not come: it is away
constexpr int kAway = 3;
// The name comes a little after its photo
constexpr float kCreditAfter = 1.2f;
constexpr float kCreditFade = 2.0f;
constexpr float kLiftSeconds = 0.42f;
// As much as it moves in one frame, in seconds: the first after it is slow,
// with the whole panel to draw
constexpr float kLiftStep = 0.03f;
// In pixels
constexpr int kWidth = 1024;
constexpr int kHeight = 600;
// The mat is as wide on all four sides, as in a frame: the photo fills the
// window cut in it
constexpr int kMat = 64;
constexpr int kMatWidth = kWidth - 2 * kMat;
constexpr int kMatHeight = kHeight - 2 * kMat;
constexpr float kEdge = 4.0f;
constexpr float kShadowTall = 42.0f;
// The middle of what is written on the mat, under the picture
constexpr float kMatLine = static_cast<float>(kHeight - kMat / 2);
// The time on a photo: as far from its corner as the name is from the other
constexpr float kTimeLeft = 28.0f;
constexpr float kTimeY = 570.0f;

const Deki::Color kBlack(0, 0, 0);
const Deki::Color kWhiteMat(240, 236, 228);
const Deki::Color kWhiteEdge(206, 200, 188);
const Deki::Color kDarkMat(27, 28, 31);
const Deki::Color kDarkEdge(58, 59, 63);
// What is written on the white one
const Deki::Color kOnWhite(120, 114, 104);

Deki::Color ColorOf(const Tint& t)
{
    return { static_cast<uint8_t>(t.r), static_cast<uint8_t>(t.g), static_cast<uint8_t>(t.b) };
}
}

void ArtScreen::Wire(const Parts& parts, Gallery& gallery)
{
    m_Gallery = &gallery;
    m_Root = parts.Find("Page art");
    m_Back = parts.Get<Deki2D::ShapeComponent>("Wall back");
    m_Edge = parts.Get<Deki2D::ShapeComponent>("Wall edge");
    m_Picture = parts.Get<Deki2D::SpriteComponent>("Wall picture");
    m_Time = { parts.Get<Deki2D::TextComponent>("Wall time"), parts.Get<Deki2D::SpriteComponent>("Wall time haze") };
    m_Credit = { parts.Get<Deki2D::TextComponent>("Wall credit"), parts.Get<Deki2D::SpriteComponent>("Wall credit haze") };
    if (Deki::Object* credit = ObjectOf(m_Credit.text))
    {
        m_CreditX = credit->GetX();
        m_CreditY = credit->GetY();
    }
    m_Veil = parts.Get<Deki2D::ShapeComponent>("Wall veil");
    m_Shadows = { parts.Find("Wall shadow left"), parts.Find("Wall shadow right") };
    if (m_Root)
    {
        m_RootX = m_Root->GetX();
        m_RootY = m_Root->GetY();
    }
    m_BackTall = m_Back ? m_Back->height : 0.0f;
    m_Panel = { parts.Find("Header backdrop"), parts.Find("Group header"), parts.Find("Rail"),
                parts.Find("Page home"),       parts.Find("Page wifi"),    parts.Find("Page setup") };
    m_Random.seed(Deki::Time::GetTime() + 1);
}

void ArtScreen::SetPanel(bool shown)
{
    for (size_t i = 0; i < m_Panel.size(); ++i)
    {
        if (m_Panel[i])
        {
            if (!shown)
            {
                m_WasOn[i] = m_Panel[i]->IsActive();
            }
            SetShown(m_Panel[i], shown && m_WasOn[i]);
        }
    }
}

void ArtScreen::Drop()
{
    m_Lifted.reset();
    SetShown(m_Root, false);
    if (m_Root)
    {
        m_Root->SetLocalPosition(m_RootX, m_RootY);
    }
    if (m_Back)
    {
        m_Back->height = m_BackTall;
    }
    for (Deki::Object* shadow : m_Shadows)
    {
        SetShown(shadow, false);
    }
    // A screen's worth of memory
    if (m_Picture)
    {
        m_Picture->sprite = nullptr;
    }
    m_Shown = {};
}

void ArtScreen::Lift()
{
    // A picture that was to follow does not
    Gallery::Ready shown = std::move(m_Shown);
    Close();
    m_Shown = std::move(shown);
    m_Picture->sprite = m_Shown.sprite.get();
    m_Picture->SetFrameRect(m_Shown.x, m_Shown.y, m_Shown.width, m_Shown.height);
    if (m_Back)
    {
        // To the screen's edge and no further, or it hangs out under the photo
        m_Back->height = static_cast<float>(kHeight) * OnePixel();
    }
    for (Deki::Object* part : { ObjectOf(m_Veil), ObjectOf(m_Time.text), ObjectOf(m_Time.haze), ObjectOf(m_Credit.text),
                                ObjectOf(m_Credit.haze) })
    {
        SetShown(part, false);
    }
    for (Deki::Object* shadow : m_Shadows)
    {
        SetShown(shadow, true);
    }
    SetShown(m_Root, true);
    m_Lifted = 0.0f;
}

void ArtScreen::Lifting(float seconds)
{
    *m_Lifted += std::min(seconds, kLiftStep) / kLiftSeconds;
    if (*m_Lifted >= 1.0f)
    {
        Drop();
        return;
    }
    // Off at once under the finger, and slower towards the end
    const float left = 1.0f - *m_Lifted;
    const float up = (1.0f - left * left) * (static_cast<float>(kHeight) + kShadowTall);
    m_Root->SetLocalPosition(m_RootX, m_RootY + WholePixels(up * OnePixel()));
}

void ArtScreen::Close()
{
    m_Now = false;
    m_Failed = 0;
    if (m_Ticket != 0)
    {
        m_Gallery->Forget(m_Ticket);
        m_Ticket = 0;
    }
    m_Next.reset();
    m_Dark = 0.0f;
    m_Off = false;
    Drop();
    if (std::exchange(m_Up, false))
    {
        SetPanel(true);
    }
}

void ArtScreen::GoDark()
{
    Close();
    m_Off = true;
    m_Up = true;
    SetPanel(false);
    // Black, and nothing on it
    if (m_Back)
    {
        m_Back->color = kBlack;
    }
    for (Deki::Object* part : { ObjectOf(m_Edge), ObjectOf(m_Picture), ObjectOf(m_Veil), ObjectOf(m_Time.text),
                                ObjectOf(m_Time.haze), ObjectOf(m_Credit.text), ObjectOf(m_Credit.haze) })
    {
        SetShown(part, false);
    }
    SetShown(ObjectOf(m_Back), true);
    SetShown(m_Root, true);
}

// Any of those picked but the last.
void ArtScreen::AskNext(const ArtSettings& settings, const std::string& picture)
{
    if (m_Gallery->Panel().empty())
    {
        m_Gallery->Look();
    }
    // The panel's own hang in for Home Assistant's while it is away
    const std::vector<std::string>& ids = m_Failed >= kAway ? m_Gallery->Panel() : m_Gallery->Ids();
    std::vector<const std::string*> choice;
    for (const std::string& id : ids)
    {
        if (settings.Shows(id) && id != m_Last && (picture.empty() || id == picture))
        {
            choice.push_back(&id);
        }
    }
    const bool again = choice.empty() && !m_Last.empty() && settings.Shows(m_Last);
    if (choice.empty() && (!again || m_Up))
    {
        // The only one stays; with none there is nothing to show
        m_Seconds = 0.0f;
        m_Failed = m_Up ? 0 : m_Failed;
        return;
    }
    if (!again)
    {
        m_Last = *choice[m_Random() % choice.size()];
    }
    const bool mat = settings.mat != ArtSettings::Mat::None;
    m_Ticket = m_Gallery->Ask(m_Last, { .width = mat ? kMatWidth : kWidth, .height = mat ? kMatHeight : kHeight });
}

bool ArtScreen::Due(const ArtSettings& settings, std::string& picture)
{
    bool due = settings.everyMinutes > 0 && m_Seconds >= static_cast<float>(settings.everyMinutes) * 60.0f;
    if (m_Seen != m_Gallery->Changes())
    {
        m_Seen = m_Gallery->Changes();
        picture = m_Gallery->TakeNew();
        due = due || !picture.empty() || !std::ranges::contains(m_Gallery->Ids(), m_ShownId);
    }
    return due;
}

void ArtScreen::Update(float seconds, float idle, const ArtSettings& settings, const std::string& time, bool dark)
{
    if (!m_Root || !m_Picture || !m_Veil)
    {
        return;
    }
    if (dark != m_Off)
    {
        dark ? GoDark() : Close();
    }
    if (dark)
    {
        return;
    }
    const bool wanted = m_Now || (settings.on && idle >= static_cast<float>(settings.afterMinutes) * 60.0f);
    if (!wanted)
    {
        if (m_Lifted)
        {
            Lifting(seconds);
        }
        else if (m_Up && m_Shown.sprite)
        {
            Lift();
        }
        else if (m_Up || m_Ticket != 0 || m_Next)
        {
            Close();
        }
        return;
    }
    if (m_Lifted)
    {
        Drop();
    }
    m_Seconds += seconds;
    if (m_Ticket == 0 && !m_Next)
    {
        const int most = kAway + static_cast<int>(m_Gallery->Panel().size());
        std::string picture;
        if (!m_Up && m_Failed <= most)
        {
            // One that came since the last time goes first
            m_Seen = m_Gallery->Changes();
            picture = m_Gallery->TakeNew();
            AskNext(settings, picture);
        }
        else if (m_Up && (Due(settings, picture) || m_Failed > 0))
        {
            AskNext(settings, picture);
        }
    }
    if (m_Ticket != 0)
    {
        if (std::optional<Gallery::Ready> ready = m_Gallery->Take(m_Ticket))
        {
            m_Ticket = 0;
            m_Failed = ready->sprite ? 0 : m_Failed + 1;
            if (m_Up && m_Failed >= kAway)
            {
                // The one on the wall stays, until it is time again
                m_Failed = 0;
                m_Seconds = 0.0f;
            }
            if (ready->sprite)
            {
                m_Next = std::move(ready);
            }
        }
    }

    // Into the dark, where the pictures change, and out of it
    m_Dark = MoveTowards(m_Dark, m_Next ? 1.0f : 0.0f, seconds / kFadeSeconds);
    if (m_Next && m_Dark >= 1.0f)
    {
        if (!std::exchange(m_Up, true))
        {
            SetPanel(false);
        }
        Put(*std::exchange(m_Next, std::nullopt), settings);
        m_Seconds = 0.0f;
    }
    if (m_Up && m_Picture->sprite.Get() != m_Shown.sprite.get())
    {
        // Deki lets go of what is not from a file when it clears its own
        m_Picture->sprite = m_Shown.sprite.get();
    }
    SetShown(m_Root, m_Up || m_Dark > 0.0f);
    for (Deki::Object* part : { ObjectOf(m_Back), ObjectOf(m_Picture) })
    {
        SetShown(part, m_Up);
    }
    SetShown(ObjectOf(m_Edge), m_Up && m_ShownMat != ArtSettings::Mat::None);
    m_Veil->color = WithAlpha(kBlack, EaseInOut(m_Dark));
    SetShown(ObjectOf(m_Veil), m_Dark > 0.0f);
    ShowTime(settings, time);
    ShowCredit();
}

void ArtScreen::Put(Gallery::Ready next, const ArtSettings& settings)
{
    m_Picture->sprite = next.sprite.get();
    m_Picture->SetFrameRect(next.x, next.y, next.width, next.height);
    // The old one goes only now that nothing draws it
    m_Shown = std::move(next);
    m_ShownMat = settings.mat;
    m_ShownId = m_Last;
    const bool dark = settings.mat == ArtSettings::Mat::Dark;
    if (m_Back)
    {
        m_Back->color = settings.mat == ArtSettings::Mat::None ? kBlack : dark ? kDarkMat : kWhiteMat;
    }
    if (m_Edge)
    {
        m_Edge->color = dark ? kDarkEdge : kWhiteEdge;
        m_Edge->width = (static_cast<float>(m_Shown.width) + 2.0f * kEdge) * OnePixel();
        m_Edge->height = (static_cast<float>(m_Shown.height) + 2.0f * kEdge) * OnePixel();
    }
}

void ArtScreen::Write(const Caption& caption, const Blend& blend, float there)
{
    const bool onPhoto = m_ShownMat == ArtSettings::Mat::None;
    SetShown(ObjectOf(caption.text), there > 0.0f);
    if (caption.text)
    {
        const Deki::Color ink = onPhoto                                  ? ColorOf(blend.ink)
                                : m_ShownMat == ArtSettings::Mat::White ? kOnWhite
                                                                         : kDim;
        caption.text->SetColor(WithAlpha(ink, there));
    }
    const float haze = onPhoto ? there * blend.hazeStrength : 0.0f;
    SetShown(ObjectOf(caption.haze), haze > 0.0f);
    if (caption.haze)
    {
        caption.haze->SetTint(WithAlpha(ColorOf(blend.haze), haze));
    }
}

void ArtScreen::ShowCredit()
{
    const std::string_view by = Gallery::By(m_ShownId);
    const bool shown = m_Up && !by.empty();
    if (shown)
    {
        SetText(m_Credit.text, std::format("Photo by {}", by));
    }
    Write(m_Credit, m_Shown.name, shown ? EaseInOut(std::clamp((m_Seconds - kCreditAfter) / kCreditFade, 0.0f, 1.0f)) : 0.0f);
    if (!shown || !m_Credit.text)
    {
        return;
    }
    // A label under the picture, as the time is under its other end
    if (m_ShownMat == ArtSettings::Mat::None)
    {
        ObjectOf(m_Credit.text)->SetLocalPosition(m_CreditX, m_CreditY);
        return;
    }
    const float right = static_cast<float>(kWidth + m_Shown.width) * 0.5f;
    ObjectOf(m_Credit.text)
        ->SetLocalPosition((right - kWidth * 0.5f) * OnePixel() - m_Credit.text->GetWidth() * 0.5f,
                           (kHeight * 0.5f - kMatLine) * OnePixel());
}

void ArtScreen::ShowTime(const ArtSettings& settings, const std::string& time)
{
    const bool shown = m_Up && settings.clock;
    Write(m_Time, m_Shown.time, shown ? 1.0f : 0.0f);
    if (!shown || !m_Time.text)
    {
        return;
    }
    SetText(m_Time.text, time);
    // In the corner, or under the left end of the picture
    const bool onPhoto = m_ShownMat == ArtSettings::Mat::None;
    const float left = onPhoto ? kTimeLeft : static_cast<float>(kWidth - m_Shown.width) * 0.5f;
    const float y = onPhoto ? kTimeY : kMatLine;
    ObjectOf(m_Time.text)
        ->SetLocalPosition((left - kWidth * 0.5f) * OnePixel() + m_Time.text->GetWidth() * 0.5f,
                           (kHeight * 0.5f - y) * OnePixel());
}

}
