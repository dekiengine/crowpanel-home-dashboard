#include "common/Bounce.h"

#include "TweenComponent.h"

#include <cstdint>
#include <deki/Object.h>
#include <deki/Time.h>

namespace Home
{

namespace
{
// How much larger it grows
constexpr float kGrow = 1.14f;
// Seconds to grow, and as many to come back
constexpr float kBeat = 0.8f;
// A turn too small to turn anything. A picture that is scaled is drawn a
// whole number of pixels wide, a pixel more on one side and then on the
// other as it grows, so the icon would shake in its circle. Turned, it is
// drawn at its exact size about its middle.
constexpr float kNoTurn = 1e-30f;

// The pencil's icon, and whatever else it carries
void TurnParts(const Deki::Object* pencil, float turn)
{
    for (Deki::Object* part : pencil->GetChildren())
    {
        part->SetRotation(turn);
    }
}
}

void Bounce(Deki::Object* pencil, bool on)
{
    if (!pencil)
    {
        return;
    }
    auto* tween = pencil->GetComponent<DekiTween::TweenComponent>();
    if (!on)
    {
        if (tween && tween->IsPlaying())
        {
            tween->Stop();
        }
        pencil->SetScale(1.0f, 1.0f);
        TurnParts(pencil, 0.0f);
        return;
    }
    if (tween && tween->IsPlaying())
    {
        return;
    }
    if (!tween)
    {
        tween = pencil->AddComponent<DekiTween::TweenComponent>();
        // Started here, not when it comes alive
        tween->autoPlay = false;
    }
    // The whole pencil, its circle and icon together
    pencil->SetScale(1.0f, 1.0f);
    TurnParts(pencil, kNoTurn);
    tween->targetType = DekiTween::TweenTargetType::Scale;
    tween->endValue = Deki::Vector3(kGrow, kGrow, 0.0f);
    tween->relative = false;
    tween->duration = kBeat;
    // In step with the others, however late it starts: each grows from the
    // next even beat of the clock
    constexpr auto kTwoBeatsMs = static_cast<uint32_t>(2.0f * kBeat * 1000.0f);
    tween->delay = static_cast<float>(kTwoBeatsMs - Deki::Time::GetTime() % kTwoBeatsMs) / 1000.0f;
    tween->easeType = DekiTween::EaseType::SineInOut;
    tween->loops = -1;
    tween->pingPong = true;
    tween->Play();
}

}
