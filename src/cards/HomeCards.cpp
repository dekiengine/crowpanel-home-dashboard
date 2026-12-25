#include "cards/HomeCards.h"

#include "InputCollider.h"
#include "InputDispatch.h"
#include "SliderComponent.h"
#include "cards/SceneBar.h"
#include "cards/TileLook.h"
#include "ha/Forecast.h"
#include "ha/Words.h"
#include "screen/TouchFeedback.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace Home
{

namespace
{
// The colours a lamp's tile has room for, of kSwatches: yellow, red and blue
constexpr std::array<int, 3> kLampColours{ 2, 0, 5 };

void SetSize(Deki2D::ShapeComponent* shape, float width, float height)
{
    if (shape)
    {
        shape->width = width * OnePixel();
        shape->height = height * OnePixel();
    }
}

void Tint(Deki2D::SpriteComponent* sprite, const Deki::Color& colour)
{
    if (sprite)
    {
        sprite->tintColor = colour;
    }
}

void Paint(Deki2D::ShapeComponent* shape, const Deki::Color& colour)
{
    if (shape)
    {
        shape->color = colour;
    }
}

// In letters as large as there is room for, up to `most`; what is still longer
// slides past.
void Fit(Deki2D::TextComponent* text, std::string_view value, int most)
{
    constexpr int kLeast = 13;
    if (!text)
    {
        return;
    }
    SetTextFit(text, value);
    const float room = text->width * PixelsPerMeter();
    int size = most;
    text->SetFontSize(size);
    while (size > kLeast && static_cast<float>(text->GetTextWidth()) > room)
    {
        text->SetFontSize(--size);
    }
}

void Size(Deki2D::TextComponent* text, int pixels)
{
    if (text)
    {
        text->SetFontSize(pixels);
        text->height = static_cast<float>(pixels) * 1.4f * OnePixel();
    }
}
}  // namespace

// ---------------------------------------------------------------------------

void HomeCard::Start(const Parts& parts, const IconArt& art, TouchFeedback& touch, const std::string& name,
                     OnFaceAct act)
{
    m_Art = &art;
    m_Touch = &touch;
    m_Name = name;
    m_Act = std::move(act);
    Wire(parts);
}

void HomeCard::Act(FaceAct::What what, float value) const
{
    m_Act({ .what = what, .id = id, .value = value });
}

void HomeCard::Resize(Deki2D::ShapeComponent* shape, float width, float height) const
{
    if (!shape)
    {
        return;
    }
    const float px = OnePixel();
    // It gives when pressed, and has this size again after
    m_Touch->SetSize(shape, width * px, height * px);
    if (auto* hit = shape->GetOwner()->GetComponent<DekiInput::InputCollider>())
    {
        hit->width = width * px;
        hit->height = height * px;
    }
}

Deki2D::ShapeComponent* HomeCard::Button(const Parts& parts, const std::string& part, std::function<void()> tap)
{
    auto* button = parts.Button(m_Name + part,
                                [this, tap = std::move(tap)]
                                {
                                    if (!m_Rests)
                                    {
                                        tap();
                                    }
                                });
    if (!button)
    {
        return nullptr;
    }
    m_Hits.push_back(button->GetOwner()->GetComponent<DekiInput::InputCollider>());
    return button->GetOwner()->GetComponent<Deki2D::ShapeComponent>();
}

// ---------------------------------------------------------------------------
// The time and the weather

void ClockCard::Wire(const Parts& parts)
{
    m_Time = Get<Deki2D::TextComponent>(parts, "time");
    m_Date = Get<Deki2D::TextComponent>(parts, "date");
    m_Degrees = Get<Deki2D::TextComponent>(parts, "degrees");
    m_Sky = Get<Deki2D::SpriteComponent>(parts, "sky");
}

void ClockCard::Place(const FaceFrame& frame)
{
    const float w = frame.width;
    const float h = frame.height;
    const bool wide = w > 300.0f;
    const bool tall = frame.IsBig();
    Size(m_Time, wide ? tall ? 112 : 72 : 58);
    // On a wide one the weather is beside the time, else under it
    const bool beside = wide && !tall;
    const float timeY = tall ? h * 0.32f : beside ? h * 0.43f : h * 0.33f;
    frame.Put(m_Time, 24.0f, beside ? w - 140.0f : w - 8.0f, timeY);
    const float dateY = tall ? timeY + (wide ? 74.0f : 48.0f) : h - (beside ? 26.0f : 50.0f);
    frame.Put(m_Date, 26.0f, beside ? w - 140.0f : w - 12.0f, dateY);
    const float skyX = beside ? w - 112.0f : 42.0f;
    const float skyY = beside ? h * 0.5f : h - (tall ? 40.0f : 24.0f);
    frame.Put(ObjectOf(m_Sky), skyX, skyY);
    frame.Put(m_Degrees, skyX + 26.0f, skyX + 100.0f, skyY);
}

void ClockCard::Tell(const std::string& time, const std::string& date, const Entity* weather)
{
    SetText(m_Time, time);
    SetText(m_Date, date);
    const bool known = weather && weather->Available();
    SetShown(ObjectOf(m_Sky), known);
    SetText(m_Degrees, known && weather->target ? std::format("{}°", std::lround(*weather->target)) : std::string());
    if (known)
    {
        const std::string_view icon = SkyIcon(weather->state);
        m_Art->Put(m_Sky, icon);
        Tint(m_Sky, icon == "sun" || icon == "bolt" ? kWarm : icon == "rain" ? kCool : kDim);
    }
}

// ---------------------------------------------------------------------------
// The heating

void DialCard::Wire(const Parts& parts)
{
    m_Ticks = Get<TicksComponent>(parts, "ticks");
    m_Target = Get<Deki2D::TextComponent>(parts, "target");
    m_Now = Get<Deki2D::TextComponent>(parts, "now");
    m_Thermo = Get<Deki2D::SpriteComponent>(parts, "thermo");
    m_Title = Get<Deki2D::TextComponent>(parts, "title");
    m_Buttons = { Button(parts, "less", [this] { Step(-1.0f); }), Button(parts, "more", [this] { Step(1.0f); }) };
    m_Signs = { Get<Deki2D::SpriteComponent>(parts, "less icon"), Get<Deki2D::SpriteComponent>(parts, "more icon") };
}

void DialCard::Step(float by)
{
    if (m_Heat && m_Heat->target)
    {
        Act(FaceAct::What::Target, std::clamp(*m_Heat->target + by * m_Heat->step, m_Heat->least, m_Heat->most));
    }
}

void DialCard::Place(const FaceFrame& frame)
{
    const float w = frame.width;
    const float h = frame.height;
    const bool wide = w > 300.0f;
    const bool tall = frame.IsBig();
    SetShown(ObjectOf(m_Ticks), tall);
    // Beside the buttons on a wide one, over them on a narrow one
    const float side = EvenPixels(wide ? std::min(h - 28.0f, w * 0.54f) : std::min(w - 48.0f, h - 106.0f));
    const float x = tall && !wide ? w * 0.5f : 16.0f + (tall ? side * 0.5f : w * 0.2f);
    const float y = tall ? (wide ? h * 0.5f + 8.0f : 14.0f + side * 0.5f) : h * 0.36f;
    if (m_Ticks)
    {
        m_Ticks->width = m_Ticks->height = side * OnePixel();
        frame.Put(m_Ticks->GetOwner(), x, y);
    }
    Size(m_Target, tall && wide ? 58 : 38);
    frame.Put(m_Target, x - 80.0f, x + 80.0f, y);
    const float nowY = tall ? y + side * 0.36f : y + 36.0f;
    frame.Put(ObjectOf(m_Thermo), x - 26.0f, nowY);
    frame.Put(m_Now, x - 14.0f, x + 50.0f, nowY);
    const float right = w - 18.0f;
    const float left = tall && wide ? x + side * 0.5f + 20.0f : 18.0f;
    // One over the other where there is room for that
    const bool stacked = tall && wide;
    const float buttonW = stacked ? right - left : wide ? 86.0f : EvenPixels((w - 48.0f) * 0.5f);
    const float buttonH = stacked ? 72.0f : wide ? 64.0f : 54.0f;
    const float buttonY = wide && !tall ? h * 0.5f : h - 18.0f - buttonH * 0.5f;
    if (wide && !tall)
    {
        frame.Put(m_Title, 18.0f, w * 0.52f, h - 24.0f);
    }
    else
    {
        frame.Put(m_Title, left, right, stacked ? 34.0f : buttonY - buttonH * 0.5f - 16.0f);
    }
    for (size_t i = 0; i < m_Buttons.size(); ++i)
    {
        const float back = static_cast<float>(1 - i) * ((stacked ? buttonH : buttonW) + 12.0f);
        Resize(m_Buttons[i], EvenPixels(buttonW), buttonH);
        frame.Put(ObjectOf(m_Buttons[i]), right - buttonW * 0.5f - (stacked ? 0.0f : back),
                  // Warmer is the upper one
                  buttonY - (stacked ? static_cast<float>(i) * (buttonH + 12.0f) : 0.0f));
    }
}

void DialCard::Show(const ThingState& thing, const Details& details)
{
    m_Heat = details.heat;
    const bool on = thing.known && details.on && m_Heat && m_Heat->target;
    const bool cools = m_Heat && m_Heat->air == Air::Cooling;
    if (m_Ticks)
    {
        m_Ticks->share = on ? (*m_Heat->target - m_Heat->least) / std::max(1.0f, m_Heat->most - m_Heat->least) : 0.0f;
        m_Ticks->cool = cools;
    }
    SetText(m_Target, !thing.known ? std::string("-") : on ? Degrees(*m_Heat->target) : std::string("Off"));
    Fit(m_Title, thing.name, 16);
    SetText(m_Now, thing.corner);
    SetShown(ObjectOf(m_Thermo), !thing.corner.empty());
    Tint(m_Thermo, cools ? kCool : m_Heat && m_Heat->air == Air::Heating ? kAccent : kDim);
    for (size_t i = 0; i < m_Buttons.size(); ++i)
    {
        SetShown(ObjectOf(m_Buttons[i]), on && !m_Rests);
        Paint(m_Buttons[i], i == 0 ? kTrack : kAccent);
        Tint(m_Signs[i], i == 0 ? kText : kDarkText);
    }
}

// ---------------------------------------------------------------------------
// A lamp, a blind

void LevelCard::Wire(const Parts& parts)
{
    m_Badge = Button(parts, "badge", [this] { Act(FaceAct::What::Switch); });
    m_Icon = Get<Deki2D::SpriteComponent>(parts, "icon");
    m_Title = Get<Deki2D::TextComponent>(parts, "title");
    m_Says = Get<Deki2D::TextComponent>(parts, "says");
    m_Groove = Get<Deki2D::ShapeComponent>(parts, "groove");
    m_Slider = Get<Deki2D::SliderComponent>(parts, "slider");
    Deki::Object* slider = ObjectOf(m_Slider);
    m_Fill = In<Deki2D::ShapeComponent>(slider, "Fill");
    m_Handle = slider ? slider->FindChildByName("Handle") : nullptr;
    if (m_Slider)
    {
        m_Bar = slider->GetComponent<DekiInput::InputCollider>();
        m_Hits.push_back(m_Bar);
        if (m_Bar)
        {
            // The finger is the bar's alone: the page would scroll with it. A
            // collider that takes all for itself gets nothing under a claim.
            m_Bar->consumeInput = false;
            m_Bar->onPointerDown.push_back([this](float, float) { DekiInput::InputDispatch::ClaimGesture(this); });
        }
        m_Slider->AddOnValueChangedCallback(
            [this](float value)
            {
                PlaceHandle();
                if (!m_Moving && !m_Rests)
                {
                    Act(FaceAct::What::Level, std::max(value, m_Least));
                }
            });
        m_Slider->AddOnValueCommittedCallback(
            [this](float)
            {
                if (!m_Rests)
                {
                    Act(FaceAct::What::Settle);
                }
            });
    }
    for (int i = 0; i < kColours; ++i)
    {
        const auto at = static_cast<size_t>(i);
        const std::string name = std::format("colour {}", i);
        m_Swatches[at] =
            Button(parts, name, [this, at] { Act(FaceAct::What::Tint, static_cast<float>(kLampColours[at])); });
        m_Rings[at] = Get<Deki2D::ShapeComponent>(parts, name + " ring");
    }
}

void LevelCard::LetGo()
{
    if (DekiInput::InputDispatch::IsGestureClaimedBy(this))
    {
        DekiInput::InputDispatch::ReleaseGesture();
    }
}

void LevelCard::Update()
{
    if (!m_Bar || !m_Bar->IsPressed())
    {
        LetGo();
    }
}

void LevelCard::Place(const FaceFrame& frame)
{
    const float w = frame.width;
    const float h = frame.height;
    const bool wide = w > 300.0f;
    const float barW = EvenPixels(wide ? 130.0f : std::min(96.0f, w * 0.41f));
    const float barH = EvenPixels(h - 40.0f);
    const float barX = w - 20.0f - barW * 0.5f;
    frame.Put(ObjectOf(m_Badge), 42.0f, 42.0f);
    SetSize(m_Groove, barW, barH);
    frame.Put(ObjectOf(m_Groove), barX, h * 0.5f);
    if (m_Slider)
    {
        m_Slider->width = (barW - 6.0f) * OnePixel();
        m_Slider->height = (barH - 6.0f) * OnePixel();
        frame.Put(m_Slider->GetOwner(), barX, h * 0.5f);
        PlaceHandle();
    }
    const float right = barX - barW * 0.5f - 6.0f;
    frame.Put(m_Title, 16.0f, right, h - 30.0f);
    SetShown(ObjectOf(m_Says), wide);
    frame.Put(m_Says, 100.0f, right, h * 0.5f);
    for (int i = 0; i < kColours; ++i)
    {
        frame.Put(ObjectOf(m_Swatches[static_cast<size_t>(i)]), 42.0f,
                  h * 0.5f - 32.0f + 42.0f * static_cast<float>(i));
    }
}

// On the fill, or over it while that is too low for it.
void LevelCard::PlaceHandle()
{
    if (m_Handle && m_Slider)
    {
        const float tall = m_Slider->height * PixelsPerMeter();
        const float top = tall * std::clamp(m_Slider->value / 100.0f, 0.0f, 1.0f);
        m_Handle->SetLocalPosition(0.0f,
                                   WholePixels((top - tall * 0.5f + (top < 26.0f ? 14.0f : -14.0f)) * OnePixel()));
    }
}

void LevelCard::Show(const ThingState& thing, const Details& details)
{
    const TileLook look = LookOf(thing);
    const Details::Bar* bar = details.bars.empty() ? nullptr : &details.bars.front();
    const bool on = thing.known && look.fills;
    Paint(m_Badge, on ? kAccent : kTrack);
    m_Art->Put(m_Icon, look.icon);
    Tint(m_Icon, on ? kDarkText : kDim);
    Fit(m_Title, thing.name, 17);
    SetText(m_Says, bar ? std::string_view(bar->says) : std::string_view());
    if (m_Slider && bar)
    {
        m_Least = bar->least;
        m_Moving = true;
        m_Slider->SetValue(bar->value);
        m_Moving = false;
        PlaceHandle();
    }
    Paint(m_Fill, details.tint ? SwatchColour(*details.tint) : kAccent);
    const std::optional<int> has = details.tint ? SwatchOf(*details.tint) : std::nullopt;
    for (size_t i = 0; i < m_Swatches.size(); ++i)
    {
        SetShown(ObjectOf(m_Swatches[i]), details.tints);
        Paint(m_Swatches[i], SwatchColour(kSwatches[kLampColours[i]]));
        Paint(m_Rings[i], WithAlpha(kText, has == kLampColours[i] ? 1.0f : 0.0f));
    }
}

// ---------------------------------------------------------------------------
// A to-do list

void TodoCard::Wire(const Parts& parts)
{
    for (int i = 0; i < kRows; ++i)
    {
        Line& line = m_Lines[static_cast<size_t>(i)];
        const std::string name = std::format("row {} ", i);
        line.box =
            Button(parts, name + "box", [this, &line] { Act(FaceAct::What::Tick, static_cast<float>(line.row)); });
        line.on = Get<Deki2D::ShapeComponent>(parts, name + "on");
        line.text = Get<Deki2D::TextComponent>(parts, name + "text");
        line.strike = Get<Deki2D::ShapeComponent>(parts, name + "strike");
    }
    m_Note = Get<Deki2D::TextComponent>(parts, "note");
}

void TodoCard::Place(const FaceFrame& frame)
{
    m_Frame = frame;
    Write();
}

void TodoCard::Tell(const std::vector<Row>& rows, const std::string& note)
{
    if (m_Told != rows || m_Empty != note)
    {
        m_Told = rows;
        m_Empty = note;
        Write();
    }
}

void TodoCard::Write()
{
    const std::vector<Row> none;
    const std::vector<Row>& rows = m_Told ? *m_Told : none;
    const size_t fit = m_Frame.IsBig() ? kRows : kRows / 2;
    // What is done makes room for what is not
    std::vector<int> shown;
    size_t over = rows.size() > fit ? rows.size() - fit : 0;
    for (size_t i = 0; i < rows.size() && shown.size() < fit; ++i)
    {
        if (rows[i].marked && over > 0)
        {
            --over;
            continue;
        }
        shown.push_back(static_cast<int>(i));
    }
    const float step = m_Frame.IsBig() ? 61.0f : 52.0f;
    const float first = m_Frame.height * 0.5f - step * static_cast<float>(fit - 1) * 0.5f;
    for (size_t i = 0; i < m_Lines.size(); ++i)
    {
        Line& line = m_Lines[i];
        const bool used = i < shown.size();
        line.row = used ? shown[i] : -1;
        SetShown(ObjectOf(line.box), used);
        SetShown(ObjectOf(line.text), used);
        SetShown(ObjectOf(line.strike), used && rows[static_cast<size_t>(line.row)].marked);
        if (!used || !line.text || !line.strike)
        {
            continue;
        }
        const Row& row = rows[static_cast<size_t>(line.row)];
        const float y = first + step * static_cast<float>(i);
        m_Frame.Put(ObjectOf(line.box), 40.0f, y);
        SetShown(ObjectOf(line.on), row.marked);
        m_Frame.Put(line.text, 70.0f, m_Frame.width - 12.0f, y);
        SetTextFit(line.text, row.text);
        line.text->SetColor(row.marked ? kDim : kText);
        Paint(line.on, kAccent);
        const float wide =
            EvenPixels(std::min(static_cast<float>(line.text->GetTextWidth()), m_Frame.width - 82.0f)) + 4.0f;
        SetSize(line.strike, wide, 2.0f);
        m_Frame.Put(ObjectOf(line.strike), 68.0f + wide * 0.5f, y + 1.0f);
        Paint(line.strike, kDim);
    }
    m_Frame.Put(m_Note, 12.0f, m_Frame.width - 12.0f, m_Frame.height * 0.5f);
    SetText(m_Note, shown.empty() ? std::string_view(m_Empty) : std::string_view());
}

// ---------------------------------------------------------------------------
// The scenes

void ScenesCard::Wire(const Parts& parts)
{
    for (int i = 0; i < kScenes; ++i)
    {
        const std::string name = std::format("button {}", i);
        m_Scenes[static_cast<size_t>(i)] = {
            .shape = Button(parts, name, [this, i] { Act(FaceAct::What::Scene, static_cast<float>(i)); }),
            .icon = Get<Deki2D::SpriteComponent>(parts, name + " icon"),
            .name = Get<Deki2D::TextComponent>(parts, name + " name"),
        };
    }
}

void ScenesCard::Load(const std::vector<std::string>& names)
{
    m_Names = names;
    for (size_t i = 0; i < m_Scenes.size() && i < names.size(); ++i)
    {
        m_Art->Put(m_Scenes[i].icon, SceneIcon(names[i]));
    }
    Mark(m_Lit);
    Place(m_Frame);
}

// As one square of buttons, or in a row on a wide tile. With fewer they are
// larger.
void ScenesCard::Place(const FaceFrame& frame)
{
    m_Frame = frame;
    const size_t count = std::clamp<size_t>(m_Names.size(), 1, m_Scenes.size());
    const bool row = frame.width > 300.0f && !frame.IsBig();
    const size_t across = row ? count : count > 2 ? 2 : 1;
    const size_t down = (count + across - 1) / across;
    constexpr float kGap = 12.0f;
    const auto share = [](float all, size_t parts)
    { return EvenPixels((all - kGap * static_cast<float>(parts - 1)) / static_cast<float>(parts)); };
    const float w = share(frame.width, across);
    const float h = share(frame.height, down);
    for (size_t i = 0; i < m_Scenes.size(); ++i)
    {
        const Scene& scene = m_Scenes[i];
        SetShown(ObjectOf(scene.shape), i < m_Names.size());
        Resize(scene.shape, w, h);
        frame.Put(ObjectOf(scene.shape), w * 0.5f + static_cast<float>(i % across) * (w + kGap),
                  h * 0.5f + static_cast<float>(i / across) * (h + kGap));
        // Low ones have the icon alone
        const bool named = h > 90.0f;
        SetShown(ObjectOf(scene.name), named);
        if (scene.icon && scene.name)
        {
            scene.icon->GetOwner()->SetLocalPosition(0.0f, (named ? 20.0f : 0.0f) * OnePixel());
            scene.name->width = (w - 10.0f) * OnePixel();
            Fit(scene.name, i < m_Names.size() ? std::string_view(m_Names[i]) : std::string_view(), 16);
        }
    }
}

void ScenesCard::Mark(std::optional<int> button)
{
    m_Lit = button;
    for (size_t i = 0; i < m_Scenes.size(); ++i)
    {
        const bool lit = button == static_cast<int>(i);
        Paint(m_Scenes[i].shape, lit ? kAccent : kChip);
        Tint(m_Scenes[i].icon, lit ? kDarkText : m_Rests ? kDim : kAccent);
        if (m_Scenes[i].name)
        {
            m_Scenes[i].name->SetColor(lit ? kDarkText : m_Rests ? kDim : kText);
        }
    }
}

// ---------------------------------------------------------------------------
// The lock at the front door

void LockCard::Wire(const Parts& parts)
{
    m_Button = Button(parts, "button", [this] { Act(FaceAct::What::Lock); });
    m_Icon = Get<Deki2D::SpriteComponent>(parts, "icon");
    m_Ask = Get<Deki2D::TextComponent>(parts, "ask");
}

void LockCard::Place(const FaceFrame& frame)
{
    frame.Put(ObjectOf(m_Button), frame.width - 54.0f, frame.height - 54.0f);
    frame.Put(m_Ask, 26.0f, frame.width - 96.0f, frame.height - 62.0f);
}

void LockCard::Tell(const Entity* lock, bool asks)
{
    const bool known = lock && lock->Available();
    SetShown(ObjectOf(m_Button), known && !m_Rests);
    const bool locked = known && (lock->state == "locked" || lock->state == "locking");
    m_Art->Put(m_Icon, locked && !asks ? "lock" : "unlock");
    Paint(m_Button, locked && !asks ? kAccent : kRed);
    SetText(m_Ask, asks ? "Tap again to open" : "");
}

}  // namespace Home
