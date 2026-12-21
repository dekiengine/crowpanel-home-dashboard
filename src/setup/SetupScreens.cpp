#include "setup/SetupScreens.h"

#include "KeyboardComponent.h"
#include "TextareaComponent.h"
#include "common/Style.h"
#include "ha/Words.h"

#include <format>
#include <memory>
#include <utility>

namespace Home
{

namespace
{
constexpr float kSureSeconds = 4.0f;
constexpr size_t kMaxTyped = 40;

// The rooms' pictures to pick from, as their page has them.
constexpr std::string_view RoomPictureAt(size_t at)
{
    return at == 0 ? std::string_view() : at == 1 ? kNoPicture : kRoomPictures[at - 2];
}

std::string Trimmed(const std::string& text)
{
    const size_t from = text.find_first_not_of(' ');
    return from == std::string::npos ? std::string() : text.substr(from, text.find_last_not_of(' ') + 1 - from);
}
}

std::string Counted(size_t n, std::string_view one, std::string_view many)
{
    return std::format("{} {}", n, n == 1 ? one : many);
}

void SetupScreens::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, Hooks hooks)
{
    m_Hooks = std::move(hooks);
    m_List.Wire(parts, art, touch);
    m_Title = parts.Get<Deki2D::TextComponent>("Setup title");
    m_Note = parts.Get<Deki2D::TextComponent>("Setup note");
    m_TitleX = m_Title ? m_Title->GetOwner()->GetX() : 0.0f;
    m_Back = ObjectOf(parts.Button("Setup back", [this] { AtFirst() ? m_Hooks.close() : Pop(); }));
    for (size_t a = 0; a < m_ActionTexts.size(); ++a)
    {
        const std::string name = std::format("Setup action {}", a);
        parts.Button(name,
                     [this, a]
                     {
                         // A copy: what it does can take this screen away
                         if (const std::function<void()> run = m_View.actions[a].run)
                         {
                             run();
                         }
                     });
        m_ActionTexts[a] = parts.Get<Deki2D::TextComponent>(name + " text");
    }
    m_Search = ObjectOf(parts.Button("Setup search",
                                     [this]
                                     {
                                         if (const auto open = m_View.search ? m_View.search->open : nullptr)
                                         {
                                             open();
                                         }
                                     }));
    m_SearchClear = ObjectOf(parts.Button("Setup search clear",
                                          [this]
                                          {
                                              if (const auto clear = m_View.search ? m_View.search->clear : nullptr)
                                              {
                                                  clear();
                                              }
                                          }));
    m_SearchText = parts.Get<Deki2D::TextComponent>("Setup search text");
    m_ListPart = parts.Find("Setup list");
    m_MessagePart = parts.Find("Setup message");
    m_IconPart = parts.Find("Setup icons");
    m_TypingPart = parts.Find("Setup typing");
    for (size_t i = 0; i < m_Icons.size(); ++i)
    {
        const std::string name = std::format("Setup icon {}", i);
        parts.Button(name,
                     [this, i]
                     {
                         if (const auto pick = m_View.pickIcon)
                         {
                             pick(std::string(IconArt::NameOf(i)));
                             Pop();
                         }
                     });
        m_Icons[i] = parts.Get<Deki2D::ShapeComponent>(name);
    }
    m_RoomPicturePart = parts.Find("Setup rooms");
    for (size_t i = 0; i < m_RoomPictures.size(); ++i)
    {
        const std::string name = std::format("Setup room {}", i);
        parts.Button(name,
                     [this, i]
                     {
                         if (const auto pick = m_View.pickIcon)
                         {
                             pick(std::string(RoomPictureAt(i)));
                             Pop();
                         }
                     });
        m_RoomPictures[i] = parts.Get<Deki2D::ShapeComponent>(name);
    }

    m_Text = parts.Get<Deki2D::TextareaComponent>("Setup text");
    m_Keys = parts.Get<Deki2D::KeyboardComponent>("Setup keys");
    m_ShowText = parts.Get<Deki2D::TextComponent>("Setup show text");
    m_NextText = parts.Get<Deki2D::TextComponent>("Setup next text");
    m_ShowSecret = ObjectOf(parts.Button("Setup show",
                                         [this]
                                         {
                                             if (m_Text)
                                             {
                                                 m_Text->password = !m_Text->password;
                                                 SetText(m_ShowText, m_Text->password ? "Show" : "Hide");
                                             }
                                         }));
    parts.Button("Setup next", [this] { TakeTyped(); });
    if (m_Text)
    {
        m_Text->AddOnSubmitCallback([this](const std::string&) { TakeTyped(); });
        // A press on the keyboard on screen takes the focus off the box
        m_Text->AddOnTextChangedCallback(
            [this](const std::string& text)
            {
                m_Hooks.typed();
                FocusText();
                if (m_View.kind == SetupView::Kind::Typing && m_View.typing.says)
                {
                    SetText(m_Note, Drawable(m_View.typing.says(text)));
                }
            });
    }
}

void SetupScreens::Push(Fill fill)
{
    if (!m_Steps.empty())
    {
        m_Steps.back().offset = m_View.kind == SetupView::Kind::List ? m_List.Offset() : 0.0f;
    }
    m_Steps.push_back({ .fill = std::move(fill) });
    m_Sure = -1;
    Render();
}

void SetupScreens::Restart(Fill fill)
{
    m_Steps.clear();
    Push(std::move(fill));
}

void SetupScreens::Pop()
{
    if (m_Steps.size() > 1)
    {
        m_Steps.pop_back();
        m_Trouble.clear();
        m_Hooks.popped();
        m_Sure = -1;
        Render();
    }
}

void SetupScreens::PopTo(size_t screens)
{
    if (m_Steps.size() > screens)
    {
        m_Steps.resize(screens + 1);
        Pop();
    }
}

void SetupScreens::Swap(Fill fill)
{
    if (AtFirst())
    {
        Restart(std::move(fill));
        return;
    }
    Pop();
    Push(std::move(fill));
}

void SetupScreens::Redraw()
{
    if (!m_Steps.empty())
    {
        m_Steps.back().offset = m_View.kind == SetupView::Kind::List ? m_List.Offset() : 0.0f;
        Render();
    }
}

void SetupScreens::RedrawFromTop()
{
    if (!m_Steps.empty())
    {
        m_Steps.back().offset = 0.0f;
        Render();
    }
}

void SetupScreens::Clear()
{
    m_Steps.clear();
    m_Trouble.clear();
    m_Sure = -1;
    m_View = {};
    m_Hooks.shows(m_View.kind);
    if (m_Text)
    {
        m_Text->SetText("");
    }
    FocusText();
}

void SetupScreens::Leave()
{
    AtFirst() ? m_Hooks.save() : Pop();
}

void SetupScreens::LeaveTo(size_t screens)
{
    screens == 0 ? m_Hooks.save() : PopTo(screens);
}

void SetupScreens::Render()
{
    using Kind = SetupView::Kind;
    // A copy: filling can be what replaces it
    const Step step = m_Steps.back();
    SetupView view;
    step.fill(view);
    m_Hooks.dress(view);
    m_View = std::move(view);

    SetTextFit(m_Title, Drawable(m_View.title));
    RefreshNote();
    // At the bottom of a set-up home there are "Done" and "Cancel" instead
    const bool back = m_Steps.size() > 1 || m_View.leaves || !m_Hooks.configured();
    SetShown(m_Back, back);
    for (Deki::Object* o : { ObjectOf(m_Title), ObjectOf(m_Note) })
    {
        if (o)
        {
            o->SetLocalPosition(m_TitleX - (back ? 0.0f : 52.0f * OnePixel()), o->GetY());
        }
    }
    for (size_t a = 0; a < m_ActionTexts.size(); ++a)
    {
        Deki::Object* label = ObjectOf(m_ActionTexts[a]);
        SetShown(label ? label->GetParent() : nullptr, static_cast<bool>(m_View.actions[a].run));
        SetTextFit(m_ActionTexts[a], Drawable(m_View.actions[a].text));
    }
    SetShown(m_Search, m_View.search.has_value());
    SetShown(m_SearchClear, m_View.search && !m_View.search->text.empty());
    if (m_View.search && m_SearchText)
    {
        const bool empty = m_View.search->text.empty();
        SetTextFit(m_SearchText, Drawable(empty ? m_View.search->hint : m_View.search->text));
        m_SearchText->SetColor(empty ? kDim : kText);
    }
    SetShown(m_ListPart, m_View.kind == Kind::List);
    SetShown(m_MessagePart, m_View.kind == Kind::Message);
    SetShown(m_IconPart, m_View.kind == Kind::Icons);
    SetShown(m_RoomPicturePart, m_View.kind == Kind::RoomPictures);
    SetShown(m_TypingPart, m_View.kind == Kind::Typing);
    m_Hooks.shows(m_View.kind);
    FocusText();
    switch (m_View.kind)
    {
        case Kind::List: m_List.Show(m_View.count, m_View.row, m_View.tap, step.offset); break;
        case Kind::RoomPictures:
            for (size_t i = 0; i < m_RoomPictures.size(); ++i)
            {
                if (m_RoomPictures[i])
                {
                    m_RoomPictures[i]->color = RoomPictureAt(i) == m_View.icon ? kChipOn : kChip;
                }
            }
            break;
        case Kind::Icons:
            for (size_t i = 0; i < m_Icons.size(); ++i)
            {
                if (m_Icons[i])
                {
                    m_Icons[i]->color = IconArt::NameOf(i) == m_View.icon ? kChipOn : kChip;
                }
            }
            break;
        case Kind::Typing:
        {
            const SetupTyping& typing = m_View.typing;
            if (m_Text)
            {
                m_Text->placeholder = typing.placeholder;
                m_Text->password = typing.secret;
                m_Text->maxLength = static_cast<int32_t>(typing.secret ? 128 : typing.capital ? kMaxTyped : 80);
                m_Text->SetText(typing.text);
            }
            SetShown(m_ShowSecret, typing.secret);
            SetText(m_ShowText, "Show");
            SetText(m_NextText, typing.next);
            m_FirstLetter = typing.capital && typing.text.empty();
            if (m_Keys)
            {
                m_Keys->mode = m_FirstLetter    ? Deki2D::KeyboardMode::Upper
                               : typing.numbers ? Deki2D::KeyboardMode::Symbols
                                                : Deki2D::KeyboardMode::Lower;
            }
            break;
        }
        default: break;
    }
}

void SetupScreens::Refresh()
{
    m_List.Refresh();
}

void SetupScreens::RefreshNote()
{
    SetText(m_Note, m_View.note ? Drawable(m_View.note()) : std::string());
    if (m_Note)
    {
        m_Note->SetColor(m_View.warns ? kWarm : kDim);
    }
}

void SetupScreens::LinesOf(SetupView& view, std::vector<SetupLine> lines)
{
    view.count = static_cast<int>(lines.size());
    const auto shared = std::make_shared<const std::vector<SetupLine>>(std::move(lines));
    view.row = [this, shared](int i)
    {
        const SetupLine& line = (*shared)[static_cast<size_t>(i)];
        SetupRow row = line.row;
        if (i == m_Sure && !line.sure.empty())
        {
            row.name = line.sure;
            row.warns = true;
        }
        return row;
    };
    view.tap = [this, shared](int i, RowTap where)
    {
        const SetupLine& line = (*shared)[static_cast<size_t>(i)];
        if (!line.sure.empty() && m_Sure != i)
        {
            m_Sure = i;
            m_SureFor = kSureSeconds;
            m_List.Refresh();
            return;
        }
        m_Sure = -1;
        if (line.tap)
        {
            line.tap(where);
        }
    };
}

void SetupScreens::Type(std::string title, std::string note, SetupTyping typing)
{
    Push(
        [this, title = std::move(title), note = std::move(note), typing = std::move(typing)](SetupView& view)
        {
            view.kind = SetupView::Kind::Typing;
            view.title = title;
            view.leaves = AtFirst();
            view.warns = !m_Trouble.empty();
            view.note = [this, note] { return m_Trouble.empty() ? note : m_Trouble; };
            view.typing = typing;
        });
}

void SetupScreens::Wait(std::string title, std::string note)
{
    Push(
        [title = std::move(title), note = std::move(note)](SetupView& view)
        {
            view.kind = SetupView::Kind::Message;
            view.title = title;
            view.note = [note] { return note; };
        });
}

void SetupScreens::Choose(std::string title, std::vector<std::string> names, size_t now,
                          std::function<void(size_t)> picked)
{
    Push(
        [this, title = std::move(title), names = std::move(names), now, picked = std::move(picked)](SetupView& view)
        {
            view.title = title;
            std::vector<SetupLine> lines;
            for (size_t i = 0; i < names.size(); ++i)
            {
                lines.push_back({ .row = { .name = names[i], .end = SetupRow::End::Tick, .ticked = i == now },
                                  .tap = [this, picked, i](RowTap)
                                  {
                                      picked(i);
                                      Pop();
                                  } });
            }
            LinesOf(view, std::move(lines));
        });
}

// On a computer its own keyboard types into the box, while it is shown.
void SetupScreens::FocusText()
{
    if (!m_Text)
    {
        return;
    }
    if (!m_Steps.empty() && m_View.kind == SetupView::Kind::Typing)
    {
        Deki2D::FocusSystem::SetFocus(m_Text);
    }
    else if (Deki2D::FocusSystem::GetFocused() == m_Text)
    {
        Deki2D::FocusSystem::SetFocus(nullptr);
    }
}

void SetupScreens::TakeTyped()
{
    if (m_Steps.empty() || m_View.kind != SetupView::Kind::Typing || !m_Text)
    {
        return;
    }
    // A password can begin or end with a space
    const std::string text = m_View.typing.secret ? m_Text->text : Trimmed(m_Text->text);
    if (text.empty() && !m_View.typing.mayBeEmpty)
    {
        return;
    }
    const std::function<void(const std::string&)> done = m_View.typing.done;
    if (m_View.typing.secret)
    {
        // Not kept on the screen either
        m_Text->SetText("");
    }
    m_Trouble.clear();
    done(text);
}

void SetupScreens::Update(float seconds)
{
    if (m_Sure >= 0)
    {
        m_SureFor -= seconds;
        if (m_SureFor <= 0.0f)
        {
            m_Sure = -1;
            m_List.Refresh();
        }
    }
    if (m_View.kind == SetupView::Kind::List)
    {
        m_List.Update();
    }
    if (m_View.kind == SetupView::Kind::Typing && m_FirstLetter && m_Text && m_Keys && !m_Text->text.empty())
    {
        m_FirstLetter = false;
        m_Keys->mode = Deki2D::KeyboardMode::Lower;
    }
}

}
