#include "cards/Inspector.h"

#include "ArcComponent.h"
#include "InputCollider.h"
#include "SliderComponent.h"
#include "SwitchComponent.h"
#include "art/OpeningArt.h"
#include "cards/TileLook.h"
#include "common/Fingers.h"
#include "screen/TouchFeedback.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <span>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
// In pixels, on the screen the scene is laid out for (gen_scene.py): from the
// middle of the panel, which the parts are placed from
constexpr float kPanelMiddle = 334.0f;
constexpr float kFirst = 172.0f;
constexpr float kLast = 568.0f;
constexpr float kSpace = 12.0f;
constexpr float kWide = 324.0f;
// Room around the pills of a row to pick from, and between the keys of one
constexpr float kPillPad = 5.0f;
constexpr float kKeyGap = 10.0f;
constexpr float kKeyTall = 84.0f;
constexpr float kKeyLow = 64.0f;
constexpr float kBarTall = 98.0f;
constexpr float kPillsTall = 52.0f;
// A drawing of less than this says nothing
constexpr float kLeastDrawing = 90.0f;
constexpr int kPictureWidth = static_cast<int>(kWide);
constexpr int kPictureHeight = 192;
constexpr float kPictureRound = 16.0f;

struct Face
{
    Act act;
    std::string_view icon;
    std::string_view name;
};
constexpr std::array<Face, 17> kFaces{ { { Act::Open, "up", "Open" },
                                         { Act::Sound, "bell", "Sound it" },
                                         { Act::Silence, "stop", "Silence" },
                                         { Act::Install, "down", "Install" },
                                         { Act::Skip, "close", "Skip" },
                                         { Act::Stop, "stop", "Stop" },
                                         { Act::Close, "down", "Close" },
                                         { Act::Back, "prev", "" },
                                         { Act::Play, "play", "" },
                                         { Act::Pause, "pause", "" },
                                         { Act::Next, "next", "" },
                                         { Act::Clean, "play", "Clean" },
                                         { Act::Rest, "pause", "Pause" },
                                         { Act::GoHome, "house", "Go home" },
                                         { Act::Lock, "lock", "Lock" },
                                         { Act::Unlock, "unlock", "Unlock" },
                                         { Act::Run, "play", "Run" } } };

const Face& FaceOf(Act act)
{
    return *std::ranges::find(kFaces, act, &Face::act);
}

std::string_view NameOf(Level level)
{
    switch (level)
    {
        case Level::Light: return "Brightness";
        case Level::Speed: return "Speed";
        case Level::Open: return "Open";
        case Level::Tilt: return "Slats";
        case Level::Number: return "Set to";
        case Level::Humidity: return "Keep the air at";
        default: return "Volume";
    }
}
}

void Inspector::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, Events events)
{
    m_Art = &art;
    m_Touch = &touch;
    m_Events = std::move(events);
    const auto button = [&parts](const std::string& name, std::function<void()> run)
    {
        parts.HomeButton(name, std::move(run));
        Deki::Object* o = parts.Find(name);
        Deki::Object* icon = o ? o->FindChildByName(name + " icon") : nullptr;
        Deki::Object* text = o ? o->FindChildByName(name + " text") : nullptr;
        return Button{ .shape = parts.Get<Deki2D::ShapeComponent>(name),
                       .icon = icon ? icon->GetComponent<Deki2D::SpriteComponent>() : nullptr,
                       .text = text ? text->GetComponent<Deki2D::TextComponent>() : nullptr };
    };
    if (auto* veil = parts.Get<Deki2D::ShapeComponent>("Insp veil"))
    {
        m_Veil = veil->GetOwner();
    }
    m_Name = parts.Get<Deki2D::TextComponent>("Insp name");
    m_Info = parts.Get<Deki2D::TextComponent>("Insp info");
    m_Note = parts.Get<Deki2D::TextComponent>("Insp note");
    m_Close = ObjectOf(parts.Button("Insp close", [this] { m_Events.close(); }));
    m_ValuePart = parts.Find("Insp value part");
    m_Value = parts.Get<Deki2D::TextComponent>("Insp value");
    m_Under = parts.Get<Deki2D::TextComponent>("Insp under");
    m_PicturePart = parts.Find("Insp picture part");
    m_Picture = parts.Get<Deki2D::SpriteComponent>("Insp picture");
    m_PictureNote = parts.Get<Deki2D::TextComponent>("Insp picture note");
    m_Large = ObjectOf(parts.Button("Insp large", [this] { m_Events.large(); }));
    m_OpeningPart = parts.Find("Insp opening part");
    m_Opening.Wire(parts);
    m_Switch = parts.Get<Deki2D::SwitchComponent>("Insp switch");
    parts.AtGate(m_Switch);
    if (m_Switch)
    {
        m_Switch->AddOnToggledCallback(
            [this](bool on)
            {
                if (!m_Moving)
                {
                    m_Events.turn(on);
                }
            });
    }

    m_DialPart = parts.Find("Insp dial part");
    m_Dial = parts.Get<Deki2D::ArcComponent>("Dial");
    m_Indicator = parts.Get<Deki2D::ShapeComponent>("Indicator");
    m_Target = parts.Get<Deki2D::TextComponent>("Target");
    m_Status = parts.Get<Deki2D::TextComponent>("Climate status");
    parts.AtGate(m_Dial);
    if (m_Dial)
    {
        if (auto* hit = m_Dial->GetOwner()->GetComponent<DekiInput::InputCollider>())
        {
            TurnsToTouch(*m_Dial, *hit);
        }
        m_Dial->AddOnValueChangedCallback(
            [this](float value)
            {
                if (m_Moving)
                {
                    return;
                }
                m_DialShown = value;
                ShowTarget(value);
                m_Events.target(value);
            });
    }
    m_Nudges = { button("Cooler", [this] { Nudge(-1.0f); }), button("Warmer", [this] { Nudge(1.0f); }) };
    m_ModePart = parts.Find("Insp modes");
    for (int i = 0; i < kModes; ++i)
    {
        m_Modes[i] = button(std::format("Insp mode {}", i),
                            [this, i]
                            {
                                if (m_Details.choice && static_cast<size_t>(i) < m_Details.choice->options.size())
                                {
                                    m_Events.mode(m_Details.choice->options[i]);
                                }
                            });
    }

    m_ActPart = parts.Find("Insp acts");
    for (int i = 0; i < kActs; ++i)
    {
        m_Acts[i] = button(std::format("Insp act {}", i),
                           [this, i]
                           {
                               if (static_cast<size_t>(i) < m_Details.acts.size())
                               {
                                   Press(m_Details.acts[i]);
                               }
                           });
    }
    m_Go = button("Insp go",
                  [this]
                  {
                      if (OnlySwitches())
                      {
                          m_Events.turn(!m_Details.on);
                      }
                      else if (!m_Details.acts.empty())
                      {
                          Press(m_Details.acts.front());
                      }
                  });

    for (int i = 0; i < kBars; ++i)
    {
        Bar& bar = m_Bars[i];
        bar.root = parts.Find(std::format("Insp bar {}", i));
        bar.label = parts.Get<Deki2D::TextComponent>(std::format("Insp bar label {}", i));
        bar.value = parts.Get<Deki2D::TextComponent>(std::format("Insp bar value {}", i));
        bar.slider = parts.Get<Deki2D::SliderComponent>(std::format("Insp slider {}", i));
        Deki::Object* slider = ObjectOf(bar.slider);
        Deki::Object* fill = slider ? slider->FindChildByName("Fill") : nullptr;
        Deki::Object* knob = slider ? slider->FindChildByName("Knob") : nullptr;
        bar.fill = fill ? fill->GetComponent<Deki2D::ShapeComponent>() : nullptr;
        bar.knob = knob ? knob->GetComponent<Deki2D::ShapeComponent>() : nullptr;
        bar.dot = parts.Get<Deki2D::ShapeComponent>(std::format("Insp bar dot {}", i));
        bar.end = parts.Get<Deki2D::ShapeComponent>(std::format("Insp bar end {}", i));
        bar.mark = parts.Find(std::format("Insp bar mark {}", i));
        parts.AtGate(bar.slider);
        if (bar.slider)
        {
            bar.slider->AddOnValueChangedCallback(
                [this, i](float value)
                {
                    if (!m_Moving && static_cast<size_t>(i) < m_Details.bars.size())
                    {
                        const Details::Bar& shown = m_Details.bars[i];
                        m_Events.level(shown.level, std::max(value, shown.least));
                    }
                });
            bar.slider->AddOnValueCommittedCallback([this](float) { m_Events.settle(); });
        }
    }
    m_TonePart = parts.Find("Insp tones");
    for (int t = 0; t < kTones; ++t)
    {
        m_Tones[t] = button(std::format("Insp tone {}", t), [this, t] { m_Events.tone(t); });
    }
    m_List.Wire(parts, art, [this](int at) { TapRow(at); }, [this](int at) { m_Events.remove(at); });
    m_Colours.Wire(parts, [this](const Swatch& colour) { m_Events.tint(colour); });
    // As tall as it is for most lamps, beside their brightness, their colours and
    // their whites: painted now, it does not keep a finger waiting
    m_Colours.SetTall(static_cast<int>(kLast - kFirst - kBarTall - 2.0f * kPillsTall - 3.0f * kSpace));
    m_SwatchPart = parts.Find("Insp swatches");
    for (int i = 0; i < kSwatchCount; ++i)
    {
        m_Swatches[i] = button(std::format("Insp swatch {}", i), [this, i] { m_Events.tint(kSwatches[i]); });
        m_Rings[i] = parts.Get<Deki2D::ShapeComponent>(std::format("Insp swatch ring {}", i));
        if (m_Swatches[i].shape)
        {
            m_Swatches[i].shape->color = SwatchColour(kSwatches[i]);
        }
    }
}

void Inspector::Show(const ThingState& thing, const Details& details, bool closes)
{
    m_Closes = closes;
    m_InstallLeft = 0.0f;
    m_Thing = thing;
    m_Details = details;
    // At once for another device: it glides only as the same one changes
    m_DialShown = details.heat ? details.heat->target.value_or(0.0f) : 0.0f;
    m_Opening.Show(details.opening, true);
    m_Looked.clear();
    m_LookNote.clear();
    m_List.Restart();
    Fill();
}

void Inspector::Refresh(const ThingState& thing, const Details& details)
{
    if (std::exchange(m_Renew, false) || thing != m_Thing || details != m_Details)
    {
        m_Thing = thing;
        m_Details = details;
        m_Opening.Show(details.opening, false);
        Fill();
    }
}

void Inspector::Fill()
{
    ShowHead();
    DimHead();
    SetText(m_Value, m_Details.value);
    SetText(m_Under, m_Details.under);
    if (m_Value)
    {
        m_Value->GetOwner()->SetLocalPosition(0.0f, (m_Details.under.empty() ? 0.0f : 12.0f) * OnePixel());
    }
    ShowBars();
    ShowHeat();
    ShowActs();
    ShowTones();
    ShowSwatches();
    ShowChoice();
    Place();
    ShowList();
}

void Inspector::ShowHead()
{
    const float px = OnePixel();
    // The large button does it already
    const bool switches = m_Details.switches && !OnlySwitches();
    SetShown(m_Close, m_Closes);
    SetShown(ObjectOf(m_Switch), switches);
    if (m_Switch)
    {
        // The cross has its place
        Deki::Object* o = m_Switch->GetOwner();
        o->SetLocalPosition((m_Closes ? 80.0f : 134.0f) * px, o->GetY());
        const ScopedFlag moving(m_Moving);
        m_Switch->SetOn(m_Details.on, false);
    }
    const float wide = kWide - (m_Closes ? 54.0f : 0.0f) - (switches ? 70.0f : 0.0f);
    for (Deki2D::TextComponent* line : { m_Name, m_Info })
    {
        if (line)
        {
            line->width = wide * px;
            line->GetOwner()->SetLocalPosition((wide - kWide) * 0.5f * px, line->GetOwner()->GetY());
        }
    }
    SetTextFit(m_Name, m_Thing.name);
    // What it is goes here, not into its name
    const std::string kind(m_Details.kind);
    // Nobody can answer while the home cannot be reached
    const std::string says = m_Details.rests && !m_Thing.known ? std::string() : m_Thing.says;
    SetTextFit(m_Info, kind.empty() || kind == says ? says : says.empty() ? kind : kind + " · " + says);
}

void Inspector::DimHead()
{
    SetShown(m_Veil, Away());
    if (m_Switch)
    {
        m_Switch->onColor = Away() ? Asleep(kAccent) : kAccent;
    }
    for (Deki2D::TextComponent* text : { m_Value, m_Target })
    {
        if (text)
        {
            text->SetColor(Away() ? kDim : kText);
        }
    }
    for (const Button& nudge : m_Nudges)
    {
        if (nudge.icon)
        {
            nudge.icon->tintColor = Away() ? kDim : kText;
        }
    }
}

bool Inspector::OnlySwitches() const
{
    const Details& d = m_Details;
    return d.switches && d.bars.empty() && d.acts.empty() && !d.choice && d.list == ListKind::None &&
           (!d.heat || !d.on);
}

bool Inspector::NamesActs() const
{
    const Details& d = m_Details;
    return d.acts.empty() || (!FaceOf(d.acts.front()).name.empty() && !(d.opening && d.bars.size() > 1));
}

void Inspector::Place()
{
    const Details& d = m_Details;
    const bool off = d.heat && !d.on;
    const bool acts = d.acts.size() > 1;
    const bool go = d.acts.size() == 1 || OnlySwitches();
    struct Part
    {
        Deki::Object* o;
        bool shown;
        float height;
    };
    const bool pills = d.choice && !ListsChoice();
    const bool list = ListsChoice() || d.list != ListKind::None;
    std::array<Part, 13> parts{ {
        { m_OpeningPart, d.opening.has_value(), static_cast<float>(kOpeningTall) },
        { m_PicturePart, d.camera, 250.0f },
        { m_ValuePart, !d.value.empty(), 112.0f },
        { m_DialPart, d.heat && d.heat->target && !off, 188.0f },
        { m_ModePart, pills, kPillsTall },
        { m_ActPart, acts, NamesActs() ? kKeyTall : kKeyLow },
        { ObjectOf(m_Go.shape), go, 56.0f },
        { m_Bars[0].root, !d.bars.empty(), kBarTall },
        { m_Bars[1].root, d.bars.size() > 1, kBarTall },
        { m_Colours.Part(), d.tints, static_cast<float>(ColourField::kMostTall) },
        { m_SwatchPart, d.tints, kPillsTall },
        { m_TonePart, d.tone.has_value(), kPillsTall },
        { m_List.Part(), list, 0.0f },
    } };
    // The list takes what the others leave
    if (list)
    {
        float left = kLast - kFirst;
        for (const Part& part : std::span(parts).first(parts.size() - 1))
        {
            left -= part.shown ? part.height + kSpace : 0.0f;
        }
        parts.back().height = std::max(left, InspectorList::kLeastTall);
        m_List.SetTall(parts.back().height);
    }
    // The drawing takes what the others leave, and so do the colours
    const auto fit = [&parts](Deki::Object* o)
    {
        Part& fits = *std::ranges::find(parts, o, &Part::o);
        float left = kLast - kFirst;
        for (const Part& part : parts)
        {
            left -= part.shown && &part != &fits ? part.height + kSpace : 0.0f;
        }
        fits.height = std::min(fits.height, left);
        fits.shown = left >= kLeastDrawing;
        return static_cast<int>(std::max(fits.height, kLeastDrawing) * 0.5f) * 2;
    };
    if (d.opening)
    {
        m_Opening.SetTall(fit(m_OpeningPart));
    }
    if (d.tints)
    {
        m_Colours.SetTall(fit(m_Colours.Part()));
    }
    const float px = OnePixel();
    float y = kFirst;
    bool any = false;
    for (const Part& part : parts)
    {
        SetShown(part.o, part.shown);
        if (part.shown && part.o)
        {
            any = true;
            part.o->SetLocalPosition(part.o->GetX(), (kPanelMiddle - y - part.height * 0.5f) * px);
            y += part.height + kSpace;
        }
    }
    SetShown(ObjectOf(m_Note), !any && !d.camera);
    SetText(m_Note, d.known || d.rests ? "" : "It does not answer");
}

void Inspector::ShowBars()
{
    for (size_t i = 0; i < m_Bars.size(); ++i)
    {
        if (i >= m_Details.bars.size())
        {
            continue;
        }
        const Details::Bar& shown = m_Details.bars[i];
        Bar& bar = m_Bars[i];
        SetText(bar.label, NameOf(shown.level));
        SetText(bar.value, shown.says);
        if (bar.slider)
        {
            const ScopedFlag moving(m_Moving);
            bar.slider->SetValue(shown.value);
        }
        SetShown(bar.mark, shown.goal.has_value());
        if (bar.mark && bar.slider && shown.goal)
        {
            // The slider's middle is its 50 percent
            bar.mark->SetLocalPosition((*shown.goal / 100.0f - 0.5f) * bar.slider->width, 0.0f);
        }
        // Grey while it is off, and a lamp's in the colour it shows
        const bool lit = shown.value > 0.0f;
        const Deki::Color full = shown.level == Level::Light ? LitColour(LookOf(m_Thing)) : kAccent;
        for (Deki2D::ShapeComponent* part : { bar.fill, bar.knob, bar.end })
        {
            if (part)
            {
                part->color = !lit ? kGroove : Away() ? Asleep(full) : full;
            }
        }
        if (bar.dot)
        {
            bar.dot->color = Away() ? kTrack : kChip;
        }
        if (bar.value)
        {
            bar.value->SetColor(Away() ? kDim : kText);
        }
    }
}

void Inspector::ShowHeat()
{
    if (!m_Details.heat)
    {
        return;
    }
    const Details::Heat& heat = *m_Details.heat;
    if (m_Dial && heat.target)
    {
        m_Dial->minValue = heat.least;
        m_Dial->maxValue = heat.most;
        m_Dial->step = heat.step;
        if (m_DialShown == *heat.target)
        {
            const ScopedFlag moving(m_Moving);
            m_Dial->SetValue(m_DialShown);
            ShowTarget(m_DialShown);
        }
    }
    const bool heating = heat.air == Air::Heating;
    const bool cooling = heat.air == Air::Cooling;
    const Deki::Color colour = heating ? kWarm : cooling ? kCool : kAccent;
    SetText(m_Status, heating ? "Heating" : cooling ? "Cooling" : heat.air == Air::Idle ? "Holding" : "On");
    if (m_Status)
    {
        m_Status->SetColor(Away() ? kDim : heating || cooling ? colour : kDim);
    }
    if (m_Indicator)
    {
        const Deki::Color own = cooling ? kCool : kAccent;
        m_Indicator->color = Away() ? Asleep(own) : own;
    }
}

bool Inspector::ListsChoice() const
{
    if (!m_Details.choice || m_Details.list != ListKind::None)
    {
        return false;
    }
    const std::vector<std::string>& names = m_Details.choice->names;
    if (static_cast<int>(names.size()) > kModes)
    {
        return true;
    }
    // A name too long for its pill, such as "Ridiculous speed", gets a row
    constexpr float kRowWide = 316.0f;
    constexpr float kLetterWide = 7.0f;
    constexpr float kPillPadding = 12.0f;
    const float pill = kRowWide / static_cast<float>(std::max<size_t>(names.size(), 1));
    const size_t longest = std::ranges::max(names, {}, &std::string::size).size();
    return static_cast<float>(longest) * kLetterWide > pill - kPillPadding;
}

void Inspector::ShowChoice()
{
    if (!m_Details.choice || ListsChoice())
    {
        return;
    }
    const Details::Choice& choice = *m_Details.choice;
    const int count = std::min<int>(kModes, static_cast<int>(choice.options.size()));
    const float px = OnePixel();
    const float wide = count > 0 ? (kWide - 2.0f * kPillPad) / static_cast<float>(count) : 0.0f;
    for (int i = 0; i < kModes; ++i)
    {
        const Button& b = m_Modes[i];
        SetShown(ObjectOf(b.shape), i < count);
        if (i >= count || !b.shape || !b.text)
        {
            continue;
        }
        Deki::Object* o = b.shape->GetOwner();
        o->SetLocalPosition(WholePixels((static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * wide * px),
                            0.0f);
        m_Touch->SetSize(b.shape, (wide - 2.0f) * px, b.shape->height);
        if (auto* hit = o->GetComponent<DekiInput::InputCollider>())
        {
            hit->width = wide * px;
        }
        b.text->width = wide * px;
        SetText(b.text, choice.names[i]);
        const bool now = i == choice.picked;
        b.shape->color = WithAlpha(Away() ? kTrack : kChip, now ? 1.0f : 0.0f);
        b.text->SetColor(Away() ? kDim : kText);
    }
}

std::vector<Row> Inspector::RowsNow() const
{
    if (!ListsChoice())
    {
        return m_Looked;
    }
    const Details::Choice& choice = *m_Details.choice;
    std::vector<Row> rows;
    for (size_t i = 0; i < choice.options.size(); ++i)
    {
        rows.push_back({ .text = choice.names[i], .marked = static_cast<int>(i) == choice.picked });
    }
    return rows;
}

void Inspector::ShowRows(std::vector<Row> rows, std::string note)
{
    if (rows == m_Looked && note == m_LookNote)
    {
        return;
    }
    m_Looked = std::move(rows);
    m_LookNote = std::move(note);
    ShowList();
}

void Inspector::TapRow(int at)
{
    if (ListsChoice())
    {
        if (at < static_cast<int>(m_Details.choice->options.size()))
        {
            m_Events.mode(m_Details.choice->options[at]);
        }
        return;
    }
    if (at < static_cast<int>(m_Looked.size()))
    {
        m_Events.row(at);
    }
}

void Inspector::ShowList()
{
    m_List.Show(RowsNow(), m_LookNote, m_Details.list == ListKind::Items, Away());
}

void Inspector::ShowActs()
{
    const std::vector<Act>& acts = m_Details.acts;
    if (OnlySwitches())
    {
        const bool on = m_Details.on;
        SetText(m_Go.text, on ? "Turn off" : "Turn on");
        m_Art->Put(m_Go.icon, "power");
        if (m_Go.shape && m_Go.text && m_Go.icon)
        {
            const Deki::Color ink = Away() ? kDim : on ? kText : kDarkText;
            m_Go.shape->color = Away() ? kTrack : on ? kChip : kAccent;
            m_Go.text->SetColor(ink);
            m_Go.icon->tintColor = ink;
        }
        return;
    }
    if (acts.size() == 1)
    {
        const Face& face = FaceOf(acts.front());
        // It asks before it opens the house, or installs
        const bool installs = acts.front() == Act::Install && m_InstallLeft > 0.0f;
        const bool asks = installs || m_Thing.says.starts_with("Tap again");
        // A script is on while it runs; an automation's on is its switch
        const bool running = acts.front() == Act::Run && m_Thing.on && !m_Details.switches;
        SetText(m_Go.text, installs  ? std::string_view("Tap again to install")
                           : asks    ? std::string_view(m_Thing.says)
                           : running ? std::string_view("Running")
                                     : face.name);
        m_Art->Put(m_Go.icon, face.icon);
        if (m_Go.shape && m_Go.text && m_Go.icon)
        {
            m_Go.shape->color = Away() ? kTrack : asks ? kWarm : kAccent;
            m_Go.text->SetColor(Away() ? kDim : kDarkText);
            m_Go.icon->tintColor = Away() ? kDim : kDarkText;
        }
        return;
    }
    const float px = OnePixel();
    const int count = std::min<int>(kActs, static_cast<int>(acts.size()));
    const bool named = NamesActs();
    const float wide = (kWide - static_cast<float>(count - 1) * kKeyGap) / static_cast<float>(std::max(count, 1));
    const float tall = named ? kKeyTall : kKeyLow;
    for (int i = 0; i < kActs; ++i)
    {
        const Button& b = m_Acts[i];
        SetShown(ObjectOf(b.shape), i < count);
        if (i >= count || !b.shape)
        {
            continue;
        }
        const Face& face = FaceOf(acts[i]);
        Deki::Object* o = b.shape->GetOwner();
        o->SetLocalPosition(
            WholePixels((static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * (wide + kKeyGap) * px), 0.0f);
        m_Touch->SetSize(b.shape, WholePixels(wide * px), tall * px);
        if (auto* hit = o->GetComponent<DekiInput::InputCollider>())
        {
            hit->width = (wide + kKeyGap) * px;
            hit->height = tall * px;
        }
        const bool asks = acts[i] == Act::Install && m_InstallLeft > 0.0f;
        SetText(b.text, !named ? std::string_view() : asks ? std::string_view("Tap again") : face.name);
        m_Art->Put(b.icon, face.icon);
        // Music's large one
        const bool main = acts[i] == Act::Play || acts[i] == Act::Pause;
        b.shape->color = Away() ? kTrack : asks ? kWarm : main ? kAccent : kChip;
        if (b.text)
        {
            b.text->SetColor(Away() ? kDim : asks ? kDarkText : kDim);
        }
        if (b.icon)
        {
            b.icon->GetOwner()->SetLocalPosition(0.0f, (named ? 13.0f : 0.0f) * px);
            b.icon->tintColor = Away() ? kDim : asks || main ? kDarkText : kText;
        }
    }
}

void Inspector::ShowTones()
{
    if (!m_Details.tone)
    {
        return;
    }
    for (int t = 0; t < kTones; ++t)
    {
        const bool picked = m_Details.on && t == *m_Details.tone;
        if (m_Tones[t].shape)
        {
            const Deki::Color own = Away() ? kTrack : kToneChip[t];
            m_Tones[t].shape->color = picked ? own : WithAlpha(kChip, 0.0f);
        }
        if (m_Tones[t].text)
        {
            m_Tones[t].text->SetColor(Away() ? kDim : picked ? InkOn(kToneChip[t]) : kText);
        }
    }
}

void Inspector::ShowSwatches()
{
    if (!m_Details.tints)
    {
        return;
    }
    m_Colours.Show(m_Details.tint);
    m_Colours.Dim(Away());
    const std::optional<int> dot = m_Details.tint ? SwatchOf(*m_Details.tint) : std::nullopt;
    for (int i = 0; i < kSwatchCount; ++i)
    {
        if (m_Rings[i])
        {
            m_Rings[i]->color = WithAlpha(Away() ? kDim : kText, i == dot ? 1.0f : 0.0f);
        }
        if (m_Swatches[i].shape)
        {
            const Deki::Color own = SwatchColour(kSwatches[i]);
            m_Swatches[i].shape->color = Away() ? Asleep(own) : own;
        }
    }
}

void Inspector::ShowTarget(float degrees)
{
    SetText(m_Target, Degrees(degrees));
}

void Inspector::Nudge(float by)
{
    if (!m_Details.heat || !m_Details.heat->target)
    {
        return;
    }
    const Details::Heat& heat = *m_Details.heat;
    // Steps of less than half a degree take too many taps
    m_Events.target(std::clamp(*heat.target + by * std::max(heat.step, 0.5f), heat.least, heat.most));
}

// The dial and its number glide to the thermostat's new value.
void Inspector::Press(Act act)
{
    if (act == Act::Install && m_InstallLeft <= 0.0f)
    {
        m_InstallLeft = kAskSeconds;
        ShowActs();
        return;
    }
    m_InstallLeft = 0.0f;
    m_Events.act(act);
    ShowActs();
}

void Inspector::Update(float seconds)
{
    m_Opening.Update(seconds);
    if (m_InstallLeft > 0.0f)
    {
        m_InstallLeft -= seconds;
        if (m_InstallLeft <= 0.0f)
        {
            m_InstallLeft = 0.0f;
            ShowActs();
        }
    }
    if (!m_Details.heat || !m_Details.heat->target || m_DialShown == *m_Details.heat->target)
    {
        return;
    }
    const float target = *m_Details.heat->target;
    m_DialShown = Approach(m_DialShown, target, 9.0f, seconds);
    if (std::fabs(m_DialShown - target) < 0.02f)
    {
        m_DialShown = target;
    }
    if (m_Dial)
    {
        const ScopedFlag moving(m_Moving);
        m_Dial->SetValue(m_DialShown);
    }
    ShowTarget(m_DialShown);
}

std::optional<LiveStills::Want> Inspector::Wants(const std::string& camera) const
{
    if (!m_Details.camera)
    {
        return std::nullopt;
    }
    return LiveStills::Want{
        .camera = camera, .width = kPictureWidth, .height = kPictureHeight, .round = kPictureRound
    };
}

void Inspector::ShowPicture(Deki2D::Sprite* picture, std::string_view says)
{
    if (!m_Picture)
    {
        return;
    }
    SetShown(ObjectOf(m_Picture), picture != nullptr);
    if (m_Picture->sprite.Get() != picture)
    {
        m_Picture->sprite = picture;
    }
    SetText(m_PictureNote, says);
}

}
