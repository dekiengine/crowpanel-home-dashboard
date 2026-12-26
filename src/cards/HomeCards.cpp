#include "cards/HomeCards.h"

#include "InputCollider.h"
#include "InputDispatch.h"
#include "SliderComponent.h"
#include "cards/SceneBar.h"
#include "cards/Sizing.h"
#include "cards/TileLook.h"
#include "common/Fingers.h"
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
// How far down the shade goes at the end of what fills a bar, in pixels
constexpr float kBrow = 32.0f;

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
    if (text)
    {
        SetTextFit(text, value);
        Shrink(text, most);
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
    m_Act({ .what = what, .ids = ids, .value = value });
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
    auto* button = parts.HomeButton(m_Name + part,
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
    SetLetters(m_Time, wide ? tall ? 128 : 72 : 58);
    SetLetters(m_Date, wide && tall ? 24 : 16);
    SetLetters(m_Degrees, wide && tall ? 48 : 34);
    SetIcon(m_Sky, wide && tall ? 56.0f : 40.0f);
    // On a wide one the weather is beside the time, else under it
    const bool beside = wide && !tall;
    const float timeY = tall ? h * 0.32f : beside ? h * 0.43f : h * 0.33f;
    // Clear of the pencil, where there is room for that
    frame.Put(m_Time, frame.rests && wide ? 76.0f : 24.0f, beside ? w - 140.0f : w - 8.0f, timeY);
    const float dateY = tall ? timeY + (wide ? 84.0f : 48.0f) : h - (beside ? 26.0f : 50.0f);
    frame.Put(m_Date, 26.0f, beside ? w - 140.0f : w - 12.0f, dateY);
    const float skyX = beside ? w - 112.0f : tall && wide ? 54.0f : 42.0f;
    const float skyY = beside ? h * 0.5f : h - (tall ? wide ? 46.0f : 40.0f : 24.0f);
    frame.Put(ObjectOf(m_Sky), skyX, skyY);
    const float apart = tall && wide ? 40.0f : 26.0f;
    frame.Put(m_Degrees, skyX + apart, skyX + apart + (tall && wide ? 130.0f : 74.0f), skyY);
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
    SetLetters(m_Target, tall && wide ? 58 : 38);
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
        m_Ticks->away = m_Away;
        m_Ticks->share = on ? (*m_Heat->target - m_Heat->least) / std::max(1.0f, m_Heat->most - m_Heat->least) : 0.0f;
        m_Ticks->cool = cools;
    }
    SetText(m_Target, !thing.known ? std::string("-") : on ? Degrees(*m_Heat->target) : std::string("Off"));
    Fit(m_Title, thing.name, 16);
    SetText(m_Now, thing.corner);
    SetShown(ObjectOf(m_Thermo), !thing.corner.empty());
    for (Deki2D::TextComponent* text : { m_Target, m_Title })
    {
        if (text)
        {
            text->SetColor(m_Away ? kDim : kText);
        }
    }
    Tint(m_Thermo, m_Away ? kDim : cools ? kCool : m_Heat && m_Heat->air == Air::Heating ? kAccent : kDim);
    for (size_t i = 0; i < m_Buttons.size(); ++i)
    {
        SetShown(ObjectOf(m_Buttons[i]), on && (m_Away || !m_Rests));
        Paint(m_Buttons[i], m_Away ? kTrack : i == 0 ? kTrack : kAccent);
        Tint(m_Signs[i], m_Away ? kDim : i == 0 ? kText : kDarkText);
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
    m_Walls = Get<Deki2D::ShapeComponent>(parts, "walls");
    m_Slider = Get<Deki2D::SliderComponent>(parts, "slider");
    Deki::Object* slider = ObjectOf(m_Slider);
    m_Fill = In<Deki2D::ShapeComponent>(slider, "Fill");
    m_Brow = In<Deki2D::ShapeComponent>(slider, "Brow");
    m_Handle = In<Deki2D::ShapeComponent>(slider, "Handle");
    if (m_Slider)
    {
        m_Bar = slider->GetComponent<DekiInput::InputCollider>();
        m_Hits.push_back(m_Bar);
        parts.AtGate(m_Slider);
        if (m_Bar)
        {
            // The finger is the bar's alone: the page would scroll with it. A
            // collider that takes all for itself gets nothing under a claim.
            m_Bar->consumeInput = false;
            m_Bar->onPointerDown.push_back([this](float, float) { ClaimOn(*m_Bar, this); });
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
    m_Frame = frame;
    frame.IsBig() ? PlaceStanding(frame) : PlaceLying(frame);
}

// On a wide one: its name and how it is over a bar that lies.
void LevelCard::PlaceLying(const FaceFrame& frame)
{
    const float w = frame.width;
    const float h = frame.height;
    constexpr float kTopY = 38.0f;
    if (m_Slider)
    {
        m_Slider->orientation = Deki2D::BarOrientation::Horizontal;
    }
    Resize(m_Badge, 48.0f, 48.0f);
    SetIcon(m_Icon, 28.0f);
    frame.Put(ObjectOf(m_Badge), 40.0f, kTopY);
    const float barTop = kTopY + 36.0f;
    const float barH = EvenPixels(h - barTop - 16.0f);
    PlaceBar(w * 0.5f, barTop + barH * 0.5f, EvenPixels(w - 32.0f), barH);
    SetShown(ObjectOf(m_Says), true);
    SetLetters(m_Says, 26);
    if (m_Says)
    {
        m_Says->SetAlign(Deki2D::TextAlign::Right);
    }
    frame.Put(m_Says, w - 118.0f, w - 20.0f, kTopY);
    m_TitlePixels = 20;
    m_HasColours = w > 420.0f;
    frame.Put(m_Title, 78.0f, w - (m_HasColours ? 252.0f : 124.0f), kTopY);
    for (int i = 0; i < kColours; ++i)
    {
        Deki::Object* o = ObjectOf(m_Swatches[static_cast<size_t>(i)]);
        frame.Put(o, w - 226.0f + 44.0f * static_cast<float>(i), kTopY);
        Resize(m_Swatches[static_cast<size_t>(i)], 30.0f, 30.0f);
        SetSize(m_Rings[static_cast<size_t>(i)], 40.0f, 40.0f);
    }
}

// On a tall one the bar is as tall as the tile, beside the rest.
void LevelCard::PlaceStanding(const FaceFrame& frame)
{
    const float w = frame.width;
    const float h = frame.height;
    const bool wide = w > 300.0f;
    if (m_Slider)
    {
        m_Slider->orientation = Deki2D::BarOrientation::Vertical;
    }
    const float badge = wide ? 72.0f : 48.0f;
    Resize(m_Badge, badge, badge);
    SetIcon(m_Icon, wide ? 42.0f : 28.0f);
    const float badgeAt = 18.0f + badge * 0.5f;
    frame.Put(ObjectOf(m_Badge), badgeAt, badgeAt);
    const float barW = EvenPixels(wide ? w * 0.32f : std::min(96.0f, w * 0.41f));
    const float barX = w - 20.0f - barW * 0.5f;
    PlaceBar(barX, h * 0.5f, barW, EvenPixels(h - 40.0f));
    const float right = barX - barW * 0.5f - 8.0f;
    m_TitlePixels = wide ? 22 : 17;
    m_HasColours = true;
    frame.Put(m_Title, wide ? 20.0f : 16.0f, right, h - (wide ? 36.0f : 30.0f));
    SetShown(ObjectOf(m_Says), wide);
    // As large as "100%" has room for, so that it stays as it is while it changes
    constexpr float kLettersWide = 2.8f;
    const float saysX = 18.0f + badge + 14.0f;
    SetLetters(m_Says, static_cast<int>(std::clamp((right - saysX) / kLettersWide, 20.0f, 46.0f)));
    if (m_Says)
    {
        m_Says->SetAlign(Deki2D::TextAlign::Left);
    }
    // How much beside its button, and the colours in a row under both
    frame.Put(m_Says, saysX, right, badgeAt);
    const float step = wide ? 54.0f : 42.0f;
    const float under = 18.0f + badge;
    const float rowY = under + (h - 52.0f - under) * 0.5f;
    for (int i = 0; i < kColours; ++i)
    {
        Deki::Object* o = ObjectOf(m_Swatches[static_cast<size_t>(i)]);
        const float along = step * static_cast<float>(i);
        frame.Put(o, wide ? 38.0f + along : badgeAt, wide ? rowY : h * 0.5f - 32.0f + along);
        Resize(m_Swatches[static_cast<size_t>(i)], wide ? 34.0f : 30.0f, wide ? 34.0f : 30.0f);
        SetSize(m_Rings[static_cast<size_t>(i)], wide ? 46.0f : 40.0f, wide ? 46.0f : 40.0f);
    }
}

// The least that fills a bar: its grip, 24 across, with as much around it on
// every side
constexpr float kLeastFill = 40.0f;

void LevelCard::PlaceBar(float x, float y, float width, float height)
{
    for (Deki2D::ShapeComponent* part : { m_Groove, m_Walls })
    {
        SetSize(part, width, height);
        m_Frame.Put(ObjectOf(part), x, y);
    }
    if (!m_Slider)
    {
        return;
    }
    m_Slider->width = width * OnePixel();
    m_Slider->height = height * OnePixel();
    if (m_Bar)
    {
        // The slider does so too, but not before its value changes for the first
        // time: what the scene has stands, and would take touches beside a bar
        // that lies
        m_Bar->width = m_Slider->width;
        m_Bar->height = m_Slider->height;
    }
    m_Frame.Put(m_Slider->GetOwner(), x, y);
    // What fills it has room for the grip, however little that is: a value of 0
    // is where that ends
    const bool lies = m_Slider->orientation == Deki2D::BarOrientation::Horizontal;
    const float length = lies ? width : height;
    m_Slider->minValue = -std::ceil(100.0f * kLeastFill / std::max(1.0f, length - kLeastFill));
    const float across = lies ? height : width;
    const float grip = std::clamp(across * 0.6f, 24.0f, 84.0f);
    SetSize(m_Handle, lies ? 24.0f : EvenPixels(grip), lies ? EvenPixels(grip) : 24.0f);
    SetSize(m_Brow, width, kBrow);
    PlaceHandle();
}

// Always in the fill, and where that would begin while there is none: the grip
// moves with the finger all the way from 0.
void LevelCard::PlaceHandle()
{
    if (!m_Handle || !m_Slider || !m_Fill)
    {
        return;
    }
    // There is nothing in it at 0
    SetShown(ObjectOf(m_Fill), m_Slider->value > 0.0f);
    const bool lies = m_Slider->orientation == Deki2D::BarOrientation::Horizontal;
    const float length = (lies ? m_Slider->width : m_Slider->height) * PixelsPerMeter();
    const float share = (m_Slider->value - m_Slider->minValue) / (m_Slider->maxValue - m_Slider->minValue);
    const float end = m_Slider->value > 0.0f ? length * std::clamp(share, 0.0f, 1.0f) : 0.0f;
    SetShown(ObjectOf(m_Brow), !lies && m_Slider->value > 0.0f);
    if (m_Brow)
    {
        m_Brow->GetOwner()->SetLocalPosition(0.0f, WholePixels((end - length * 0.5f - kBrow * 0.5f) * OnePixel()));
    }
    const float at = WholePixels((std::max(end, kLeastFill) - (length + kLeastFill) * 0.5f) * OnePixel());
    m_Handle->GetOwner()->SetLocalPosition(lies ? at : 0.0f, lies ? 0.0f : at);
}

void LevelCard::Show(const ThingState& thing, const Details& details)
{
    const TileLook look = LookOf(thing);
    const Details::Bar* bar = details.bars.empty() ? nullptr : &details.bars.front();
    const bool on = thing.known && look.fills && !m_Away;
    const Deki::Color colour = LitColour(look);
    // The pencil has its place while the page is changed
    SetShown(ObjectOf(m_Badge), !m_Frame.rests);
    Paint(m_Badge, on ? colour : kTrack);
    m_Art->Put(m_Icon, look.icon);
    Tint(m_Icon, on ? InkOn(colour) : kDim);
    Fit(m_Title, thing.name, m_TitlePixels);
    for (Deki2D::TextComponent* text : { m_Title, m_Says })
    {
        if (text)
        {
            text->SetColor(m_Away ? kDim : kText);
        }
    }
    SetText(m_Says, bar ? std::string_view(bar->says) : std::string_view());
    if (m_Slider && bar)
    {
        m_Least = bar->least;
        m_Moving = true;
        m_Slider->SetValue(bar->value);
        m_Moving = false;
        PlaceHandle();
    }
    Paint(m_Handle, m_Away ? kTrack : kChip);
    Paint(m_Groove, kGroove);
    Paint(m_Fill, m_Away ? Asleep(colour) : colour);
    const std::optional<int> has = details.tint ? SwatchOf(*details.tint) : std::nullopt;
    for (size_t i = 0; i < m_Swatches.size(); ++i)
    {
        SetShown(ObjectOf(m_Swatches[i]), details.tints && m_HasColours);
        const Deki::Color own = SwatchColour(kSwatches[kLampColours[i]]);
        Paint(m_Swatches[i], m_Away ? Asleep(own) : own);
        Paint(m_Rings[i], WithAlpha(m_Away ? kDim : kText, has == kLampColours[i] ? 1.0f : 0.0f));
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
        line.check = Get<Deki2D::SpriteComponent>(parts, name + "check");
        line.text = Get<Deki2D::TextComponent>(parts, name + "text");
        line.strike = Get<Deki2D::ShapeComponent>(parts, name + "strike");
        line.remove =
            Button(parts, name + "remove", [this, &line] { Act(FaceAct::What::Remove, static_cast<float>(line.row)); });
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
    const bool tall = m_Frame.IsBig();
    const bool wide = m_Frame.width > 300.0f;
    // On a wide one they are two and two, on a big one large
    const bool large = tall && wide;
    const size_t across = !tall && wide ? 2 : 1;
    const size_t down = tall ? kRows : kRows / 2;
    const size_t fit = across * down;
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
    const float step = tall ? std::floor((m_Frame.height - 32.0f) / static_cast<float>(down)) : 52.0f;
    const float first = m_Frame.height * 0.5f - step * static_cast<float>(down - 1) * 0.5f;
    const float column = m_Frame.width / static_cast<float>(across);
    const float side = large ? 44.0f : 34.0f;
    for (size_t i = 0; i < m_Lines.size(); ++i)
    {
        Line& line = m_Lines[i];
        const bool used = i < shown.size();
        line.row = used ? shown[i] : -1;
        // Under the pencil there is none
        SetShown(ObjectOf(line.box), used && !(m_Frame.rests && i == 0));
        SetShown(ObjectOf(line.text), used);
        const bool removes = used && rows[static_cast<size_t>(line.row)].marked &&
                             rows[static_cast<size_t>(line.row)].removes && !m_Rests;
        SetShown(ObjectOf(line.remove), removes);
        SetShown(ObjectOf(line.strike), used && rows[static_cast<size_t>(line.row)].marked);
        if (!used || !line.text || !line.strike)
        {
            continue;
        }
        const Row& row = rows[static_cast<size_t>(line.row)];
        const float y = first + step * static_cast<float>(i % down);
        const float x = column * static_cast<float>(i / down);
        const float left = x + (large ? 88.0f : 66.0f);
        const float right = x + column - (removes ? 44.0f : 12.0f);
        m_Frame.Put(ObjectOf(line.remove), x + column - 25.0f, y);
        Resize(line.box, side, side);
        SetSize(line.on, side, side);
        SetIcon(line.check, side * 0.65f);
        SetLetters(line.text, large ? 25 : removes ? 17 : 19);
        m_Frame.Put(ObjectOf(line.box), x + (large ? 46.0f : 40.0f), y);
        SetShown(ObjectOf(line.on), row.marked);
        m_Frame.Put(line.text, left, right, y);
        SetTextFit(line.text, row.text);
        line.text->SetColor(m_Away ? kDim : row.marked ? kDim : kText);
        Paint(line.on, m_Away ? Asleep(kAccent) : kAccent);
        const float strike =
            EvenPixels(std::min(static_cast<float>(line.text->GetTextWidth()), right - left)) + 4.0f;
        SetSize(line.strike, strike, 2.0f);
        m_Frame.Put(ObjectOf(line.strike), left - 2.0f + strike * 0.5f, y + 1.0f);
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
        // Under the pencil there is none
        SetShown(ObjectOf(scene.icon), !(frame.rests && i == 0));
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
        Tint(m_Scenes[i].icon, lit ? kDarkText : m_Away ? kDim : kAccent);
        if (m_Scenes[i].name)
        {
            m_Scenes[i].name->SetColor(lit ? kDarkText : m_Away ? kDim : kText);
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
    SetShown(ObjectOf(m_Button), known && (m_Away || !m_Rests));
    const bool locked = known && (lock->state == "locked" || lock->state == "locking");
    m_Art->Put(m_Icon, locked && !asks ? "lock" : "unlock");
    Paint(m_Button, m_Away ? kTrack : locked && !asks ? kAccent : kRed);
    Tint(m_Icon, m_Away ? kDim : kDarkText);
    SetText(m_Ask, asks ? "Tap again to open" : "");
}

}  // namespace Home
