#include "screen/Welcome.h"

#include <format>
#include <utility>

namespace Home
{

void Welcome::Wire(const Parts& parts, std::function<void()> wifi, std::function<void()> home)
{
    for (int s = 0; s < kSteps; ++s)
    {
        Step& step = m_Steps[s];
        step.number = parts.Find(std::format("Welcome number {}", s));
        step.check = parts.Find(std::format("Welcome check {}", s));
        step.note = parts.Get<Deki2D::TextComponent>(std::format("Welcome note {}", s));
        step.go = parts.Get<Deki2D::ShapeComponent>(std::format("Welcome go {}", s));
        step.goText = parts.Get<Deki2D::TextComponent>(std::format("Welcome go {} text", s));
    }
    parts.Button("Welcome go 0", std::move(wifi));
    parts.Button("Welcome go 1", std::move(home));
}

void Welcome::Show(const Step& step, bool done, bool next, const std::string& note, const std::string& go)
{
    SetShown(step.number, !done);
    SetShown(step.check, done);
    SetTextFit(step.note, note);
    SetShown(ObjectOf(step.go), !go.empty());
    SetText(step.goText, go);
    if (step.go && step.goText)
    {
        step.go->color = next ? kAccent : kChip;
        step.goText->SetColor(next ? kDarkText : kDim);
    }
}

void Welcome::Update(const WiFiPage& wifi)
{
    const bool online = wifi.IsOnline();
    Show(m_Steps[kWifi], online, !online,
         !wifi.HasWiFi() ? std::string("This computer's own network")
         : online        ? std::format("Connected to {}", wifi.NetworkName())
                         : wifi.Says(),
         !wifi.HasWiFi() ? "" : online ? "Change" : "Choose Wi-Fi");
    Show(m_Steps[kHome], false, online,
         online ? "The panel looks for it, and you sign in" : "First join your Wi-Fi", online ? "Connect" : "");
}

}
