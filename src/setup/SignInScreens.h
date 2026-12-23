#pragma once

// Getting in: finding Home Assistant in the home network, or its address
// typed, and signing in to it with a phone (the QR code it opens) or with the
// name and password typed here. Then the home's devices, as it lists them.

#include "common/Parts.h"
#include "ha/HomeLink.h"
#include "setup/SetupScreens.h"
#include "setup/SetupState.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Home
{

class SignInScreens
{
public:
    SignInScreens(SetupScreens& screens, SetupState& state)
        : m_Screens(screens),
          m_State(state)
    {
    }

    // `signedIn`: there is a token, and maybe the home's list, in the setup.
    void Wire(const Parts& parts, HomeLink& link, std::function<void()> signedIn);

    // This device is in a network.
    void SetNetwork(bool network) { m_Network = network; }
    bool Network() const { return m_Network; }
    // It waits for the link.
    bool Busy() const { return m_Job != 0; }

    // The home's devices, of the setup's server.
    void ReadHome();
    // Looks for Home Assistant, on a screen of its own.
    void Find();
    void SignInTo(const std::string& server);
    // An answer to what it asked of the link.
    void Take(SetupAnswer answer);
    // Names a device in Home Assistant, and reads the home anew
    // `done`: with why not, or nothing when it is named; whether the page
    // is still there
    void Rename(std::string entity, std::string name, std::function<bool(const std::string&)> done);

    // A screen of this kind shows now.
    void Shows(SetupView::Kind kind);
    // A screen went: what it waited for goes with it, but the home's list.
    void Popped();
    // Waits for nothing any more: the setup closes or opens anew.
    void Stop();

private:
    void Ask(SetupJob job);
    void ShowHomes(SetupView& view);
    void AskAddress();
    void AskName(const std::string& server);
    void AskPassword();
    void AskCode();
    void TakeSignIn(SetupAnswer& answer);
    void ShowPhone(SetupView& view);
    void TakePhone(SetupAnswer& answer);
    void PutPhoneCode();
    // No phone can sign in any more
    void EndPhone();

    SetupScreens& m_Screens;
    SetupState& m_State;
    HomeLink* m_Link = nullptr;
    std::function<void()> m_SignedIn;
    bool m_Network = false;
    // The link was started to look around, with no server set up
    bool m_Looking = false;

    // What it waits for from the link; 0 for nothing
    int m_Job = 0;
    std::function<bool(const std::string&)> m_Renamed;
    int m_LastJob = 0;
    // The home's list did not come, and was asked for once more
    bool m_Again = false;
    SetupJob::Kind m_JobKind = SetupJob::Kind::Find;
    std::vector<FoundHome> m_Homes;
    std::string m_Server;
    std::string m_Name;

    // The page a phone signs in with, once it is there
    std::string m_PhonePage;
    // The link lets a phone in: it does until it is told something else
    bool m_PhoneOpen = false;
    // It is back, and the panel signing in
    bool m_PhoneBack = false;
    Deki::Object* m_PhonePart = nullptr;
    Deki2D::SpriteComponent* m_PhoneArt = nullptr;
    Deki2D::TextComponent* m_PhoneType = nullptr;
    Deki2D::TextComponent* m_PhoneWho = nullptr;
    std::unique_ptr<Deki2D::Sprite> m_PhoneCode;
};

}
