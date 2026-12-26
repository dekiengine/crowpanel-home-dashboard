#include "screen/WiFiPage.h"

#include "DekiQr.h"
#include "DekiWiFi.h"
#include "TextareaComponent.h"
#include <deki/LogSystem.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>

namespace Home
{

using DekiWifi::WiFiStatus;

namespace
{
const TypeBox::Kind kPassword{ .secret = true, .most = 64, .placeholder = "Password" };
constexpr const char* kTimeServer = "pool.ntp.org";
constexpr size_t kRows = 6;
// The list kept fresh while the page is open
constexpr float kRescanSeconds = 12.0f;
// How long after a try at the saved network failed the next one starts. A
// password that was refused is asked less often, to leave the router alone.
constexpr float kRetrySeconds = 10.0f;
constexpr float kRetryRefusedSeconds = 60.0f;
// The camera goes off by itself when nobody shows it a code
constexpr float kScanSeconds = 90.0f;
constexpr float kScanNoteSeconds = 3.0f;
constexpr std::string_view kScanNote = "Hold your phone in front of the camera";

std::string_view Dots(float t)
{
    static constexpr std::array<std::string_view, 4> kDots{ "", ".", "..", "..." };
    return kDots[static_cast<size_t>(t * 2.5f) % kDots.size()];
}
}

void WiFiPage::Wire(const Parts& parts)
{
    m_WiFi = DekiWifi::DekiWiFi::GetCurrent();
    m_Status = parts.Get<Deki2D::TextComponent>("Wifi status");
    m_Searching = parts.Get<Deki2D::TextComponent>("Wifi searching");
    for (size_t i = 0; i < kRows; ++i)
    {
        Row row;
        row.button = parts.Button(std::format("Wifi row {}", i), [this, i] { Pick(i); });
        row.name = parts.Get<Deki2D::TextComponent>(std::format("Wifi row name {}", i));
        row.state = parts.Get<Deki2D::TextComponent>(std::format("Wifi row state {}", i));
        row.lock = parts.Find(std::format("Wifi row lock {}", i));
        for (int b = 0; b < 3; ++b)
        {
            row.bars[b] = parts.Find(std::format("Wifi row bars {} {}", b + 1, i));
        }
        m_Rows.push_back(row);
    }
    parts.Button("Wifi rescan", [this] { Scan(); });
    m_Forget = parts.Find("Wifi forget");
    parts.Button("Wifi forget",
                 [this]
                 {
                     DekiWifi::SavedNetwork::Forget();
                     m_Saved.reset();
                     m_Joining.clear();
                     m_JoiningPassword.reset();
                     if (m_WiFi)
                     {
                         m_WiFi->Disconnect();
                     }
                     ShowSide(Side::Hint);
                     ShowStatus();
                     ShowRows();
                 });

    m_Sides = { parts.Find("Wifi hint side"), parts.Find("Wifi password side"), parts.Find("Wifi joining side"),
                parts.Find("Wifi scan side") };
    m_OfflineHint = parts.Find("Wifi offline hint");
    m_HomeHint = parts.Find("Wifi home hint");
    m_ScanOffer = parts.Find("Wifi scan offer");
    m_ScanNote = parts.Get<Deki2D::TextComponent>("Wifi scan note");
    m_Codes.Wire(parts);
    parts.Button("Wifi scan", [this] { BeginCode(); });
    parts.Button("Wifi scan cancel", [this] { ShowSide(Side::Hint); });
    m_JoinTitle = parts.Get<Deki2D::TextComponent>("Wifi join title");
    m_Password.Wire(parts, "Wifi password", "Wifi keys");
    m_Password.Start({}, kPassword);
    m_ShowText = parts.Get<Deki2D::TextComponent>("Wifi show text");
    m_Message = parts.Get<Deki2D::TextComponent>("Wifi message");
    m_Progress = parts.Get<Deki2D::TextComponent>("Wifi progress");
    m_ProgressDetail = parts.Get<Deki2D::TextComponent>("Wifi progress detail");
    m_ProgressIcon = parts.Get<Deki2D::SpriteComponent>("Wifi progress icon");
    parts.Button("Wifi show",
                 [this]
                 {
                     m_Password.SetSecret(!m_Password.IsSecret());
                     SetText(m_ShowText, m_Password.IsSecret() ? "Show" : "Hide");
                 });
    parts.Button("Wifi join", [this] { Join(); });
    parts.Button("Wifi cancel", [this] { ShowSide(Side::Hint); });
    parts.Button("Wifi try again", [this] { ShowSide(Side::Password); });
    if (Deki2D::TextareaComponent* box = m_Password.Box())
    {
        box->AddOnSubmitCallback([this](const std::string&) { Join(); });
    }
    ShowSide(Side::Hint);
}

void WiFiPage::Start()
{
    if (!m_WiFi)
    {
        ShowStatus();
        return;
    }
    if (const std::optional<DekiWifi::Network> saved = DekiWifi::SavedNetwork::Load())
    {
        m_Saved = saved->ssid;
    }
    m_WiFi->StartTimeSync(kTimeServer);
    // With a network saved, joining it brings the radio up. Without one, a
    // first scan does, while the app starts: bringing it up takes a few
    // seconds of talking to the WiFi chip, which on the page would freeze it,
    // and the list is there when the page opens.
    // The screen can start anew while it is joined: joining again would drop
    // every connection for seconds.
    const WiFiStatus now = m_WiFi->GetStatus();
    if (now != WiFiStatus::Connected && now != WiFiStatus::Connecting && !DekiWifi::SavedNetwork::Connect())
    {
        m_Scanning = m_WiFi->BeginScan();
    }
    ShowStatus();
}

void WiFiPage::Opened()
{
    // Done with joining: what else there is to set up
    if (m_WiFi && m_Side == Side::Joining && m_WiFi->GetStatus() == WiFiStatus::Connected)
    {
        ShowSide(Side::Hint);
    }
    // The networks found last are shown while a fresh scan looks again.
    ShowRows();
    ShowStatus();
    if (!m_Scanning)
    {
        Scan();
    }
}

void WiFiPage::Scan()
{
    if (!m_WiFi)
    {
        return;
    }
    // A scan cannot run while a network is being joined.
    if (m_WiFi->GetStatus() == WiFiStatus::Connecting)
    {
        m_RescanIn = 2.0f;
        return;
    }
    m_Scanning = m_WiFi->BeginScan();
    m_RescanIn = kRescanSeconds;
}

int WiFiPage::Bars(int rssi)
{
    return rssi >= -60 ? 3 : rssi >= -72 ? 2 : 1;
}

void WiFiPage::Update(float seconds, bool home)
{
    m_Password.Update(seconds);
    m_Dots = std::fmod(m_Dots + seconds, 1000.0f);
    const bool online = IsOnline();
    SetShown(m_OfflineHint, !online);
    SetShown(m_HomeHint, online);
    SetShown(m_ScanOffer, CodeScan::HasCamera());
    LookForCode(seconds);
    if (!m_WiFi)
    {
        return;
    }
    // A scan done: each name once, at its strongest, strongest first, the
    // saved network at the top.
    if (m_Scanning && !m_WiFi->IsScanning())
    {
        m_Scanning = false;
        std::array<DekiWifi::DekiAP, 32> found{};
        const int count = m_WiFi->GetScanResults(found.data(), static_cast<int>(found.size()));
        m_Found.clear();
        for (int i = 0; i < count; ++i)
        {
            const DekiWifi::DekiAP& ap = found[i];
            if (ap.ssid[0] == '\0')
            {
                continue;
            }
            auto same = std::ranges::find(m_Found, std::string(ap.ssid), &Network::ssid);
            if (same == m_Found.end())
            {
                m_Found.push_back({ .ssid = ap.ssid, .rssi = ap.rssi, .secured = ap.secured });
            }
            else
            {
                same->rssi = std::max<int>(same->rssi, ap.rssi);
            }
        }
        std::ranges::stable_sort(m_Found,
                                 [this](const Network& a, const Network& b)
                                 {
                                     const bool aSaved = a.ssid == m_Saved;
                                     const bool bSaved = b.ssid == m_Saved;
                                     return aSaved != bSaved ? aSaved : a.rssi > b.rssi;
                                 });
        ShowRows();
    }
    if (m_Searching)
    {
        SetText(m_Searching, m_Scanning ? std::format("Searching{}", Dots(m_Dots)) : std::string());
    }
    if (m_RescanIn > 0.0f)
    {
        m_RescanIn -= seconds;
        if (m_RescanIn <= 0.0f && m_Sides[0] && m_Sides[0]->IsActiveInHierarchy())
        {
            Scan();
        }
    }

    RetrySaved(seconds);
    WatchLink(seconds, home);

    // How joining goes.
    const WiFiStatus status = m_WiFi->GetStatus();
    if (status != m_ShownStatus || m_Watch.Dead() != m_ShownDead)
    {
        m_ShownStatus = status;
        m_ShownDead = m_Watch.Dead();
        if (m_JoiningPassword && status == WiFiStatus::Connected)
        {
            DekiWifi::SavedNetwork::Save({ .ssid = m_Joining, .password = *std::move(m_JoiningPassword) });
            m_Saved = m_Joining;
            m_JoiningPassword.reset();
            m_Password.SetText({});
        }
        else if (status == WiFiStatus::WrongPassword || status == WiFiStatus::NotFound ||
                 status == WiFiStatus::Failed)
        {
            // The field keeps what was typed, for another try; no other copy stays.
            m_JoiningPassword.reset();
        }
        ShowStatus();
        ShowRows();
    }
    if (m_Side == Side::Joining && m_Progress)
    {
        std::string line;
        std::string detail;
        switch (status)
        {
        case WiFiStatus::Connecting: line = std::format("Joining {}{}", m_Joining, Dots(m_Dots)); break;
        case WiFiStatus::Connected:
            line = m_Watch.Dead() ? std::format("{} does not answer", m_Joining)
                                  : std::format("Connected to {}", m_Joining);
            detail = m_Watch.Dead() ? "The panel keeps trying to join it again." : "";
            break;
        case WiFiStatus::WrongPassword:
            line = "Wrong password";
            detail = std::format("{} did not take that password.", m_Joining);
            break;
        case WiFiStatus::NotFound:
            line = "Network not found";
            detail = std::format("{} is out of range or switched off.", m_Joining);
            break;
        case WiFiStatus::Failed:
        case WiFiStatus::Off: line = "Could not join"; break;
        }
        SetText(m_Progress, line);
        SetText(m_ProgressDetail, detail);
        if (m_ProgressIcon)
        {
            const bool ok = Works();
            const bool busy = status == WiFiStatus::Connecting;
            m_ProgressIcon->tintColor = ok ? kGreen : busy ? WithAlpha(kAccent, 0.4f + 0.4f * std::sin(m_Dots * 5.0f))
                                                           : kWarm;
        }
        if (Deki::Object* again = m_Sides[2] ? m_Sides[2]->FindChildByName("Wifi try again") : nullptr)
        {
            const bool failed = status == WiFiStatus::WrongPassword || status == WiFiStatus::NotFound ||
                                status == WiFiStatus::Failed;
            if (again->IsActive() != failed)
            {
                again->SetActive(failed);
            }
        }
    }
}

void WiFiPage::RetrySaved(float seconds)
{
    // After a power cut the panel is up before the router is, and a router can
    // turn down a panel it still has on its list: the first tries fail, and
    // the driver stops. Not while someone picks or joins a network here.
    const WiFiStatus status = m_WiFi->GetStatus();
    const bool refused = status == WiFiStatus::WrongPassword;
    const bool failed = refused || status == WiFiStatus::NotFound || status == WiFiStatus::Failed;
    const Deki::Object* side = m_Sides[static_cast<size_t>(m_Side)];
    const bool busy = m_Side != Side::Hint && side && side->IsActiveInHierarchy();
    if (!failed || !m_Saved || busy || m_Scanning)
    {
        m_FailedFor = 0.0f;
        return;
    }
    m_FailedFor += seconds;
    if (m_FailedFor >= (refused ? kRetryRefusedSeconds : kRetrySeconds))
    {
        m_FailedFor = 0.0f;
        // The saved one is what is joined now, not the last one picked here
        m_Joining.clear();
        DekiWifi::SavedNetwork::Connect();
    }
}

void WiFiPage::WatchLink(float seconds, bool home)
{
    const LinkWatch::Now now{
        .joined = m_WiFi->GetStatus() == WiFiStatus::Connected,
        .home = home,
        .router = m_Router.TakeAnswer(),
        .busy = m_Scanning || !m_Saved || m_Side == Side::Password || m_Side == Side::Scan,
    };
    if (!now.joined || now.home)
    {
        // A socket is only kept while it is needed
        m_Router.Close();
    }
    switch (m_Watch.Update(seconds, now))
    {
        case LinkWatch::Step::Ask: m_Router.Ask(); break;
        case LinkWatch::Step::Rejoin:
            m_Router.Close();
            DEKI_LOG_WARNING("Wi-Fi: joined, but nothing answers. Joining again.");
            DekiWifi::SavedNetwork::Connect();
            break;
        case LinkWatch::Step::None: break;
    }
}

void WiFiPage::Pick(size_t row)
{
    if (row >= m_Found.size())
    {
        return;
    }
    m_Picked = m_Found[row];
    if (m_Picked.ssid == m_Saved)
    {
        if (Works() && NetworkName() == m_Picked.ssid)
        {
            // In it already: the page says so
            m_Joining = m_Picked.ssid;
            ShowSide(Side::Joining);
            return;
        }
        // Its password is kept. Should it have changed since, joining says it
        // is wrong and asks for the new one.
        if (std::optional<DekiWifi::Network> saved = DekiWifi::SavedNetwork::Load();
            saved && saved->ssid == m_Picked.ssid && !(m_Picked.secured && saved->password.empty()))
        {
            m_Password.SetText({});
            Join(std::move(saved->password));
            return;
        }
    }
    if (!m_Picked.secured)
    {
        m_Password.SetText({});
        Join();
        return;
    }
    ShowSide(Side::Password);
}

void WiFiPage::Join()
{
    Join(m_Picked.secured ? m_Password.Text() : std::string());
}

void WiFiPage::Join(std::string password)
{
    if (!m_WiFi || m_Picked.ssid.empty())
    {
        return;
    }
    m_Joining = m_Picked.ssid;
    m_JoiningPassword = std::move(password);
    // Another network, another router
    m_Watch = {};
    m_WiFi->BeginConnect(m_Joining.c_str(), m_JoiningPassword->c_str());
    m_ShownStatus.reset();
    ShowSide(Side::Joining);
}

void WiFiPage::BeginCode()
{
    if (!m_Codes.Start())
    {
        return;
    }
    m_ScanFor = 0.0f;
    m_ScanNoteFor = 0.0f;
    SetText(m_ScanNote, std::string(kScanNote));
    ShowSide(Side::Scan);
}

void WiFiPage::LookForCode(float seconds)
{
    if (m_Side != Side::Scan)
    {
        return;
    }
    m_ScanFor += seconds;
    const Deki::Object* side = m_Sides[static_cast<size_t>(Side::Scan)];
    // The page may be closed with the camera on
    if (m_ScanFor > kScanSeconds || !side || !side->IsActiveInHierarchy())
    {
        ShowSide(Side::Hint);
        return;
    }
    if (m_ScanNoteFor > 0.0f)
    {
        m_ScanNoteFor -= seconds;
        if (m_ScanNoteFor <= 0.0f)
        {
            SetText(m_ScanNote, std::string(kScanNote));
        }
    }
    const std::optional<std::string> text = m_Codes.Update();
    if (!text)
    {
        return;
    }
    const std::optional<DekiQr::WifiNetwork> network = DekiQr::ParseWifi(*text);
    if (!network)
    {
        SetText(m_ScanNote, std::string("That code is not for a Wi-Fi network"));
        m_ScanNoteFor = kScanNoteSeconds;
        return;
    }
    m_Picked = { .ssid = network->ssid, .secured = !network->password.empty() };
    // Where a typed one is, to be put right when it does not work
    m_Password.Start(network->password, kPassword);
    SetText(m_ShowText, "Show");
    Join();
}

void WiFiPage::ShowSide(Side side)
{
    m_Side = side;
    if (side != Side::Scan)
    {
        m_Codes.Stop();
    }
    for (size_t s = 0; s < m_Sides.size(); ++s)
    {
        if (m_Sides[s] && m_Sides[s]->IsActive() != (s == static_cast<size_t>(side)))
        {
            m_Sides[s]->SetActive(s == static_cast<size_t>(side));
        }
    }
    if (side == Side::Password)
    {
        SetText(m_JoinTitle, std::format("Password for {}", m_Picked.ssid));
        const bool wrong = m_ShownStatus == WiFiStatus::WrongPassword && m_Joining == m_Picked.ssid;
        SetText(m_Message, wrong ? "That password did not work. Check it and try again." : std::string());
        m_Password.Start(wrong ? m_Password.Text() : std::string(), kPassword);
        SetText(m_ShowText, "Show");
    }
}

void WiFiPage::ShowRows()
{
    const bool connected = Works();
    for (size_t i = 0; i < m_Rows.size(); ++i)
    {
        const Row& row = m_Rows[i];
        const bool shown = i < m_Found.size();
        if (row.button && row.button->GetOwner()->IsActive() != shown)
        {
            row.button->GetOwner()->SetActive(shown);
        }
        if (!shown)
        {
            continue;
        }
        const Network& n = m_Found[i];
        SetText(row.name, n.ssid);
        std::string state;
        if (connected && n.ssid == NetworkName())
        {
            state = "Connected";
        }
        else if (n.ssid == m_Saved)
        {
            state = "Saved";
        }
        SetText(row.state, state);
        const int bars = Bars(n.rssi);
        for (int b = 0; b < 3; ++b)
        {
            if (row.bars[b] && row.bars[b]->IsActive() != (b + 1 == bars))
            {
                row.bars[b]->SetActive(b + 1 == bars);
            }
        }
        if (row.lock && row.lock->IsActive() != n.secured)
        {
            row.lock->SetActive(n.secured);
        }
    }
    if (m_Forget && m_Forget->IsActive() != m_Saved.has_value())
    {
        m_Forget->SetActive(m_Saved.has_value());
    }
}

void WiFiPage::ShowStatus()
{
    if (!m_Status)
    {
        return;
    }
    if (!m_WiFi)
    {
        SetText(m_Status, "This device has no Wi-Fi.");
        return;
    }
    const std::string name = NetworkName();
    switch (m_WiFi->GetStatus())
    {
    case WiFiStatus::Connected:
        SetText(m_Status, m_Watch.Dead() ? std::format("{} does not answer. Trying again...", name)
                                         : std::format("Connected to {}.", name));
        break;
    case WiFiStatus::Connecting: SetText(m_Status, std::format("Joining {}...", name)); break;
    case WiFiStatus::WrongPassword: SetText(m_Status, std::format("{} did not take the password.", name)); break;
    case WiFiStatus::NotFound: SetText(m_Status, std::format("{} is not in range.", name)); break;
    default: SetText(m_Status, "Not connected. Pick a network to join."); break;
    }
}

bool WiFiPage::Works() const
{
    return m_WiFi && m_WiFi->GetStatus() == WiFiStatus::Connected && !m_Watch.Dead();
}

bool WiFiPage::IsOnline() const
{
    return IsJoined() && !m_Watch.Dead();
}

bool WiFiPage::IsJoined() const
{
#ifdef ESP_PLATFORM
    return m_WiFi && m_WiFi->GetStatus() == WiFiStatus::Connected;
#else
    return true;
#endif
}

WiFiPage::Signal WiFiPage::GetSignal() const
{
    if (!m_WiFi)
    {
        return Signal::None;
    }
    switch (m_WiFi->GetStatus())
    {
    case WiFiStatus::Connecting: return Signal::Connecting;
    case WiFiStatus::Connected:
    {
        if (m_Watch.Dead())
        {
            return Signal::Off;
        }
        const std::string& name = !m_Joining.empty() || !m_Saved ? m_Joining : *m_Saved;
        auto it = std::ranges::find(m_Found, name, &Network::ssid);
        const int bars = it != m_Found.end() ? Bars(it->rssi) : 3;
        return bars == 3 ? Signal::Full : bars == 2 ? Signal::Mid : Signal::Low;
    }
    default: return m_Saved ? Signal::Off : Signal::None;
    }
}

bool WiFiPage::HasJoined() const
{
    return m_WiFi && m_Side == Side::Joining && Works();
}

std::string WiFiPage::Says() const
{
    if (!m_WiFi)
    {
        return "This device has no Wi-Fi";
    }
    switch (m_WiFi->GetStatus())
    {
        case WiFiStatus::Connected:
            return m_Watch.Dead() ? std::format("{} does not answer", NetworkName())
                                  : std::format("Connected to {}", NetworkName());
        case WiFiStatus::Connecting: return "Joining Wi-Fi...";
        default: return m_Saved ? "Wi-Fi not reachable" : "No Wi-Fi yet";
    }
}

}
