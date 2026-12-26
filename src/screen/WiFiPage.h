#pragma once

#include "net/LinkWatch.h"
#include "net/Router.h"
#include "common/Style.h"
#include "common/Parts.h"
#include "common/TypeBox.h"
#include "screen/CodeScan.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace DekiWifi
{
class IDekiWiFi;
enum class WiFiStatus : uint8_t;
}

namespace Home
{

// The Wi-Fi page: the networks nearby, the password typed on the screen's
// keyboard, and how joining went. The network joined is saved on the board
// (DekiWifi::SavedNetwork) and joined again at the next start, and the
// board's clock is set from the internet once it is on (HomeClock).
class WiFiPage
{
public:
    // How the header's Wi-Fi chip shows the connection.
    enum class Signal
    {
        // No WiFi on this device, or none set up
        None,
        // Set up, not on
        Off,
        Connecting,
        Low,
        Mid,
        Full,
    };

    void Wire(const Home::Parts& parts);

    // Joins the saved network and has the clock set from the internet.
    void Start();

    // Each frame, while the page is shown or not: joining goes on behind it.
    // `home`: Home Assistant answers.
    void Update(float seconds, bool home);

    // The page is about to be shown: it searches for networks.
    void Opened();

    Signal GetSignal() const;

    // How the Wi-Fi is, in a line.
    std::string Says() const;
    // The network it is in, or is joining
    std::string NetworkName() const { return !m_Joining.empty() ? m_Joining : m_Saved.value_or(""); }
    // The page is open on a network that has just been joined.
    bool HasJoined() const;

    // In a network that something gets through. A computer is in one by itself.
    bool IsOnline() const;
    // In a network by what the radio says, which may be one where nothing
    // answers: whoever wants something from it goes on trying.
    bool IsJoined() const;

    // True when this device has a WiFi radio at all.
    bool HasWiFi() const { return m_WiFi != nullptr; }

private:
    enum class Side
    {
        // Nothing picked: the way to Home Assistant (SetupPage)
        Hint,
        // Typing the password of the network picked
        Password,
        // Joining, or how it went
        Joining,
        // The camera looks for the code a phone shows to share its network
        Scan,
    };

    struct Row
    {
        Deki2D::ButtonComponent* button = nullptr;
        Deki2D::TextComponent* name = nullptr;
        Deki2D::TextComponent* state = nullptr;
        // Low, mid, full: the one shown
        std::array<Deki::Object*, 3> bars{};
        Deki::Object* lock = nullptr;
    };

    struct Network
    {
        std::string ssid;
        int rssi = -100;
        bool secured = true;
    };

    void Pick(size_t row);
    // With the password typed, or read from a code
    void Join();
    void Join(std::string password);
    void BeginCode();
    void LookForCode(float seconds);
    void ShowSide(Side side);
    void ShowRows();
    void ShowStatus();
    // Joins the saved network again some time after it could not be joined
    void RetrySaved(float seconds);
    // Joins it again when it says it is connected and nothing gets through
    void WatchLink(float seconds, bool home);
    // Connected, and something gets through
    bool Works() const;
    void Scan();
    static int Bars(int rssi);

    DekiWifi::IDekiWiFi* m_WiFi = nullptr;
    LinkWatch m_Watch;
    Router m_Router;
    bool m_ShownDead = false;
    // The saved network's name
    std::optional<std::string> m_Saved;

    Deki2D::TextComponent* m_Status = nullptr;
    Deki2D::TextComponent* m_Searching = nullptr;
    std::vector<Row> m_Rows;
    std::vector<Network> m_Found;
    Deki::Object* m_Forget = nullptr;

    std::array<Deki::Object*, 4> m_Sides{};
    // The hint side's two: how to join, and once on Wi-Fi the way to the home
    Deki::Object* m_OfflineHint = nullptr;
    Deki::Object* m_HomeHint = nullptr;
    // In the first of them, on a panel with a camera
    Deki::Object* m_ScanOffer = nullptr;
    CodeScan m_Codes;
    Deki2D::TextComponent* m_ScanNote = nullptr;
    // For how long the camera has looked, and what it says is still to show
    float m_ScanFor = 0.0f;
    float m_ScanNoteFor = 0.0f;
    Deki2D::TextComponent* m_JoinTitle = nullptr;
    TypeBox m_Password;
    Deki2D::TextComponent* m_ShowText = nullptr;
    Deki2D::TextComponent* m_Message = nullptr;
    Deki2D::TextComponent* m_Progress = nullptr;
    Deki2D::TextComponent* m_ProgressDetail = nullptr;
    Deki2D::SpriteComponent* m_ProgressIcon = nullptr;

    Side m_Side = Side::Hint;
    Network m_Picked;
    // The network joined last here
    std::string m_Joining;
    // Its password, until it is in and saved, or was turned down. Nothing to
    // save when a network joined before drops and comes back.
    std::optional<std::string> m_JoiningPassword;
    std::optional<DekiWifi::WiFiStatus> m_ShownStatus;
    bool m_Scanning = false;
    // The "…" of "Searching…" and "Joining…"
    float m_Dots = 0.0f;
    float m_RescanIn = 0.0f;
    // For how long nothing has tried the saved network since it failed
    float m_FailedFor = 0.0f;
};

}
