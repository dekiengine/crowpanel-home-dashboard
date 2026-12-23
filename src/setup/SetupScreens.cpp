#include "setup/SetupScreens.h"

#include "FocusSystem.h"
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
constexpr int kMaxTyped = 40;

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

    m_Ask = parts.Find("Setup ask");
    m_AskTitle = parts.Get<Deki2D::TextComponent>("Setup ask title");
    m_AskText = parts.Get<Deki2D::TextComponent>("Setup ask text");
    m_AskYes = parts.Get<Deki2D::TextComponent>("Setup ask yes text");
    parts.Button("Setup ask shade", [this] { EndConfirm(); });
    parts.Button("Setup ask no", [this] { EndConfirm(); });
    parts.Button("Setup ask yes",
                 [this]
                 {
                     const std::function<void()> run = std::move(m_AskRun);
                     EndConfirm();
                     if (run)
                     {
                         run();
                     }
                 });

    m_Typed.Wire(parts, "Setup text", "Setup keys");
    m_ShowText = parts.Get<Deki2D::TextComponent>("Setup show text");
    m_NextText = parts.Get<Deki2D::TextComponent>("Setup next text");
    m_ShowSecret = ObjectOf(parts.Button("Setup show",
                                         [this]
                                         {
                                             m_Typed.SetSecret(!m_Typed.IsSecret());
                                             SetText(m_ShowText, m_Typed.IsSecret() ? "Show" : "Hide");
                                         }));
    parts.Button("Setup next", [this] { TakeTyped(); });
    if (Deki2D::TextareaComponent* box = m_Typed.Box())
    {
        box->AddOnSubmitCallback([this](const std::string&) { TakeTyped(); });
        box->AddOnTextChangedCallback(
            [this](const std::string& text)
            {
                m_Hooks.typed();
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

std::string SetupScreens::Typed() const
{
    return Trimmed(m_Typed.Text());
}

void SetupScreens::Confirm(const std::string& title, const std::string& text, const std::string& yes,
                           std::function<void()> run)
{
    SetTextFit(m_AskTitle, title);
    SetText(m_AskText, text);
    SetText(m_AskYes, yes);
    m_AskRun = std::move(run);
    SetShown(m_Ask, true);
    // A touch goes to all that is under the finger: not to what is behind this
    Deki2D::FocusSystem::PopScope(m_Ask);
    Deki2D::FocusSystem::PushScope(m_Ask, nullptr);
}

void SetupScreens::EndConfirm()
{
    m_AskRun = nullptr;
    SetShown(m_Ask, false);
    Deki2D::FocusSystem::PopScope(m_Ask);
}

void SetupScreens::Clear()
{
    EndConfirm();
    m_Steps.clear();
    m_Trouble.clear();
    m_Sure = -1;
    m_View = {};
    m_Hooks.shows(m_View.kind);
    m_Typed.SetText("");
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
            m_Typed.Start(typing.text, { .capitals = typing.capital,
                                         .numbers = typing.numbers,
                                         .secret = typing.secret,
                                         .most = typing.most > 0  ? typing.most
                                                 : typing.secret  ? 128
                                                 : typing.capital ? kMaxTyped
                                                                  : 80,
                                         .placeholder = typing.placeholder });
            SetShown(m_ShowSecret, typing.secret);
            SetText(m_ShowText, "Show");
            SetText(m_NextText, typing.next);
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
        m_Note->SetColor(m_View.warns || !m_Trouble.empty() ? kWarm : kDim);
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

void SetupScreens::TakeTyped()
{
    if (m_Steps.empty() || m_View.kind != SetupView::Kind::Typing)
    {
        return;
    }
    // A password can begin or end with a space
    const std::string text = m_View.typing.secret ? m_Typed.Text() : Trimmed(m_Typed.Text());
    if (text.empty() && !m_View.typing.mayBeEmpty)
    {
        return;
    }
    const std::function<void(const std::string&)> done = m_View.typing.done;
    if (m_View.typing.secret)
    {
        // Not kept on the screen either
        m_Typed.SetText("");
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
    m_Typed.Update(seconds);
}

}
