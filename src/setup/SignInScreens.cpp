#include "setup/SignInScreens.h"

#include "DekiQr.h"
#include "common/Style.h"
#include "ha/Places.h"
#include "ha/Words.h"

#include <deki/providers/Memory.h>

#include <algorithm>
#include <optional>
#include <utility>

namespace Home
{

namespace
{
// "Setup phone code" in the scene
constexpr int kSide = 300;
// The white a reader needs around a code, in its squares
constexpr int kQuiet = 4;

std::unique_ptr<Deki2D::Sprite> DrawCode(const DekiQr::Code& code)
{
    const int square = kSide / (code.Size() + 2 * kQuiet);
    auto sprite = std::make_unique<Deki2D::Sprite>();
    sprite->width = kSide;
    sprite->height = kSide;
    sprite->format = Deki::Texture2D::TextureFormat::RGB565;
    sprite->hasTransparency = false;
    sprite->hasAlpha = false;
    sprite->data = static_cast<uint8_t*>(
        Deki::Memory::Allocate(static_cast<size_t>(kSide) * kSide * sizeof(uint16_t), Deki::Memory::External));
#ifdef DEKI_EDITOR
    sprite->allocatedWithBackend = true;
#endif
    if (!sprite->data || square == 0)
    {
        return nullptr;
    }
    const int edge = (kSide - square * code.Size()) / 2;
    const int end = edge + square * code.Size();
    auto* out = reinterpret_cast<uint16_t*>(sprite->data);
    for (int y = 0; y < kSide; ++y)
    {
        for (int x = 0; x < kSide; ++x)
        {
            const bool inside = std::min(x, y) >= edge && std::max(x, y) < end;
            *out++ = inside && code.IsDark((x - edge) / square, (y - edge) / square) ? 0x0000 : 0xFFFF;
        }
    }
    return sprite;
}
}

void SignInScreens::Ask(SetupJob job)
{
    job.id = ++m_LastJob;
    m_Job = job.id;
    m_JobKind = job.kind;
    m_PhoneOpen = job.kind == SetupJob::Kind::Phone;
    m_Link->Ask(std::move(job));
}

void SignInScreens::Rename(std::string entity, std::string name, std::function<bool(const std::string&)> done)
{
    m_Renamed = std::move(done);
    m_Screens.Trouble().clear();
    Ask({ .kind = SetupJob::Kind::Rename,
          .server = m_State.draft.server,
          .name = std::move(name),
          .secret = m_State.draft.token,
          .entity = std::move(entity) });
}

void SignInScreens::ReadHome()
{
    Ask({ .kind = SetupJob::Kind::List, .server = m_State.draft.server, .secret = m_State.draft.token });
}

void SignInScreens::Find()
{
    // Without a server set up the link does not run until somebody looks here
    if (!std::exchange(m_Looking, true) && !m_State.kept.Configured())
    {
        m_Link->Start({});
    }
    m_Homes.clear();
    Ask({ .kind = SetupJob::Kind::Find });
    m_Screens.Restart([this](SetupView& view) { ShowHomes(view); });
}

void SignInScreens::ShowHomes(SetupView& view)
{
    view.title = "Connect your home";
    if (!m_Network)
    {
        view.kind = SetupView::Kind::Message;
        view.note = [] { return std::string("First join your Wi-Fi: go back, and pick it from the list."); };
        return;
    }
    if (m_Job != 0)
    {
        view.kind = SetupView::Kind::Message;
        view.note = [] { return std::string("Looking for Home Assistant in your home..."); };
        return;
    }
    view.warns = !m_Screens.Trouble().empty();
    view.note = [this]
    {
        return !m_Screens.Trouble().empty() ? m_Screens.Trouble()
               : m_Homes.empty() ? std::string("It was not found by itself. Type the address you open it with.")
                                 : std::string("Found it. Tap yours to sign in.");
    };
    std::vector<SetupLine> lines;
    for (const FoundHome& home : m_Homes)
    {
        lines.push_back(
            { .row = { .icon = "house", .name = home.name, .note = home.server, .end = SetupRow::End::Open },
              .tap = [this, server = home.server](RowTap) { SignInTo(server); } });
    }
    lines.push_back({ .row = { .icon = "plus", .name = "Type the address", .end = SetupRow::End::Open },
                      .tap = [this](RowTap) { AskAddress(); } });
    lines.push_back({ .row = { .icon = "wifi", .name = "Look again" }, .tap = [this](RowTap) { Find(); } });
    m_Screens.LinesOf(view, std::move(lines));
}

void SignInScreens::AskAddress()
{
    m_Screens.Trouble().clear();
    m_Screens.Type("Address of Home Assistant", "The one you open it with, such as 192.168.1.20",
                   { .placeholder = "192.168.1.20",
                     .text = m_Server,
                     .numbers = true,
                     .done = [this](const std::string& typed)
                     {
                         std::string why;
                         if (const std::optional<ServerAddress> address = ReadAddress(typed, why))
                         {
                             m_Server = address->Url();
                             SignInTo(m_Server);
                             return;
                         }
                         m_Screens.Trouble() = why;
                         m_Server = typed;
                         // With what was typed, to be put right
                         m_Screens.Pop();
                         const std::string trouble = why;
                         AskAddress();
                         m_Screens.Trouble() = trouble;
                         m_Screens.Redraw();
                     } });
}

void SignInScreens::AskName(const std::string& server)
{
    m_Server = server;
    m_Screens.Trouble().clear();
    m_Screens.Type("Who are you in Home Assistant?", "The name you sign in with there",
                   { .placeholder = "Name",
                     .text = m_Name,
                     .done = [this](const std::string& typed)
                     {
                         m_Name = typed;
                         AskPassword();
                     } });
}

void SignInScreens::AskPassword()
{
    m_Screens.Type("Your password there", "It is used once to sign in, and not kept on the panel",
                   { .placeholder = "Password",
                     .secret = true,
                     .next = "Sign in",
                     .done = [this](const std::string& typed)
                     {
                         Ask({ .kind = SetupJob::Kind::SignIn, .server = m_Server, .name = m_Name, .secret = typed });
                         m_Screens.Wait("Signing in...", m_Server);
                     } });
}

void SignInScreens::AskCode()
{
    m_Screens.Type("The code from your phone", "Home Assistant asks for a second step: open your authenticator app",
                   { .placeholder = "123456",
                     .numbers = true,
                     .next = "Sign in",
                     .done = [this](const std::string& typed)
                     {
                         Ask({ .kind = SetupJob::Kind::Code, .server = m_Server, .secret = typed });
                         m_Screens.Wait("Signing in...", m_Server);
                     } });
}

void SignInScreens::Take(SetupAnswer answer)
{
    // Nobody waits for it any more
    if (answer.id != m_Job || m_Job == 0)
    {
        return;
    }
    if (!answer.page.empty() || answer.phoneBack)
    {
        // There is more to come
        TakePhone(answer);
        return;
    }
    m_Job = 0;
    switch (m_JobKind)
    {
        case SetupJob::Kind::EndPhone: break;
        case SetupJob::Kind::Phone:
            m_PhoneOpen = false;
            // Not away from somebody who types after all, unless it is done
            if (!answer.signIn.token.empty() || m_Screens.Shown().kind != SetupView::Kind::Typing)
            {
                TakeSignIn(answer);
            }
            m_PhoneBack = false;
            break;
        case SetupJob::Kind::Find:
            m_Homes = std::move(answer.homes);
            m_Screens.Redraw();
            break;
        case SetupJob::Kind::SignIn:
        case SetupJob::Kind::Code: TakeSignIn(answer); break;
        case SetupJob::Kind::Rename:
            if (const auto done = std::exchange(m_Renamed, nullptr); done && done(answer.error) && answer.error.empty())
            {
                // With its new name
                ReadHome();
            }
            break;
        case SetupJob::Kind::List:
            // One answer can get lost in the air: that is nothing to tell
            m_Again = answer.list.empty() && !m_Again;
            if (m_Again)
            {
                ReadHome();
                break;
            }
            m_Screens.Trouble() = answer.error;
            if (!answer.list.empty())
            {
                m_State.Read(std::move(answer.list));
            }
            // Not under somebody's fingers while they type
            if (m_Screens.Shown().kind == SetupView::Kind::List || m_Screens.Shown().kind == SetupView::Kind::Message)
            {
                m_Screens.Redraw();
            }
            break;
    }
}

void SignInScreens::TakeSignIn(SetupAnswer& answer)
{
    const SignIn::Result& in = answer.signIn;
    if (!in.token.empty())
    {
        m_State.draft.server = m_Server;
        m_State.draft.token = in.token;
        m_Screens.Trouble() = answer.error;
        if (!answer.list.empty())
        {
            m_State.Read(std::move(answer.list));
            if (m_State.draft.rooms.empty())
            {
                HomeSetup first = Suggest(m_State.home);
                // Beside the rooms, one page to begin with
                AddOverview(first);
                first.server = m_State.draft.server;
                first.token = m_State.draft.token;
                m_State.draft = std::move(first);
            }
        }
        m_SignedIn();
        return;
    }
    if (in.wantsCode)
    {
        // In the place of "Signing in..."
        m_Screens.Pop();
        AskCode();
        return;
    }
    // Back to what was typed
    m_Screens.Pop();
    m_Screens.Trouble() = !in.wrong ? in.error
                          : m_JobKind == SetupJob::Kind::Code
                              ? "That code is not right. Wait for a new one and try again."
                              : "That name or password is not right. Try again.";
    m_Screens.Redraw();
}

void SignInScreens::Wire(const Parts& parts, HomeLink& link, std::function<void()> signedIn)
{
    m_Link = &link;
    m_SignedIn = std::move(signedIn);
    m_PhonePart = parts.Find("Setup phone");
    m_PhoneArt = parts.Get<Deki2D::SpriteComponent>("Setup phone code");
    m_PhoneType = parts.Get<Deki2D::TextComponent>("Setup phone address");
    m_PhoneWho = parts.Get<Deki2D::TextComponent>("Setup phone who");
    parts.Button("Setup phone type", [this] { AskName(m_Server); });
}

void SignInScreens::SignInTo(const std::string& server)
{
    m_Server = server;
    m_Screens.Trouble().clear();
    m_Screens.Push([this](SetupView& view) { ShowPhone(view); });
}

void SignInScreens::ShowPhone(SetupView& view)
{
    if (!m_PhoneOpen && !m_PhoneBack)
    {
        // Also when somebody comes back to it from typing
        m_PhonePage.clear();
        Ask({ .kind = SetupJob::Kind::Phone, .server = m_Server });
    }
    view.title = m_PhoneBack ? "Signing in..." : "Sign in with your phone";
    view.note = [this] { return m_Server; };
    view.kind = m_PhoneBack || m_PhonePage.empty() ? SetupView::Kind::Message : SetupView::Kind::Phone;
}

void SignInScreens::TakePhone(SetupAnswer& answer)
{
    m_PhonePage = std::move(answer.page);
    m_PhoneBack = answer.phoneBack;
    // Not under the fingers of somebody who types after all
    if (m_Screens.Shown().kind == SetupView::Kind::Message || m_Screens.Shown().kind == SetupView::Kind::Phone)
    {
        m_Screens.Redraw();
    }
}

void SignInScreens::PutPhoneCode()
{
    const std::string own = m_PhonePage.substr(0, m_PhonePage.rfind('/'));
    // With its "http://": a browser left to itself tries https, which is not there
    SetText(m_PhoneType, "Or type " + own + " in your phone's browser.");
    // Its page warns that this address wants to come in
    SetText(m_PhoneWho, "Home Assistant will name " + own + ": that is this panel.");
    const std::optional<DekiQr::Code> code = DekiQr::Make(m_PhonePage);
    std::unique_ptr<Deki2D::Sprite> drawn = code ? DrawCode(*code) : nullptr;
    if (m_PhoneArt)
    {
        m_PhoneArt->sprite = drawn.get();
        // The old one goes only now that nothing draws it
        m_PhoneCode = std::move(drawn);
    }
}

void SignInScreens::EndPhone()
{
    m_PhoneBack = false;
    m_PhonePage.clear();
    if (std::exchange(m_PhoneOpen, false))
    {
        m_Link->Ask({ .kind = SetupJob::Kind::EndPhone });
    }
    if (m_PhoneArt && m_PhoneCode)
    {
        m_PhoneArt->sprite = nullptr;
        m_PhoneCode.reset();
    }
}

void SignInScreens::Shows(SetupView::Kind kind)
{
    SetShown(m_PhonePart, kind == SetupView::Kind::Phone);
    if (kind == SetupView::Kind::Phone)
    {
        PutPhoneCode();
    }
    // The list of the home did not come: a screen that waits for it asks once more
    if (kind == SetupView::Kind::Message && m_State.home.Empty() && m_State.draft.Configured() && !Busy() &&
        m_Screens.Trouble().empty())
    {
        ReadHome();
    }
}

void SignInScreens::Popped()
{
    // What it waited for went with the screen, but the list of the home
    m_Job = m_JobKind == SetupJob::Kind::List ? m_Job : 0;
    EndPhone();
}

void SignInScreens::Stop()
{
    m_Job = 0;
    m_Again = false;
    EndPhone();
}

}
