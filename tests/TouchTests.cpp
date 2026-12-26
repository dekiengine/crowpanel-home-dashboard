// Whose a finger is, where a popup lies over a page (common/Fingers.h), with
// Deki's own scroll, slider and dial. See tests/CMakeLists.txt for how to build it.

#include <gtest/gtest.h>

#include "ClipComponent.h"
#include "ScrollComponent.h"
#include "ScrollElement.h"
#include "SliderComponent.h"
#include "common/Fingers.h"

#include <deki/reflection/ComponentFactory.h>

#include <cmath>
#include <string>
#include <vector>

namespace
{

using Deki2D::FocusSystem;
using DekiInput::InputCollider;
using DekiInput::InputDispatch;

constexpr float kWide = 60.0f;
constexpr float kTall = 34.0f;

// Those that have an Update of their own, without the tables a real build has
template <typename T>
T* Put(Deki::Object& on)
{
    static const Deki::ComponentTypeInfo kInfo = Deki::MakeHandWrittenTypeInfo<T>(/*declaresUpdate=*/true);
    auto* made = new T();
    made->SetTypeInfo(&kInfo);
    Deki::Internal::AttachComponent(on, made);
    return made;
}

class Touch : public ::testing::Test
{
protected:
    void SetUp() override
    {
        InputDispatch::ReleaseGesture();

        m_Drags = page.AddComponent<InputCollider>();
        m_Drags->width = kWide;
        m_Drags->height = kTall;
        auto* window = new Deki::Object("Clip");
        page.AddChild(window);
        auto* clip = window->AddComponent<Deki2D::ClipComponent>();
        clip->width = kWide;
        clip->height = kTall;
        for (int i = 0; i < 6; ++i)
        {
            auto* row = new Deki::Object("Row" + std::to_string(i));
            window->AddChild(row);
            auto* element = row->AddComponent<Deki2D::ScrollElement>();
            element->width = kWide;
            element->height = 10.0f;
        }
        m_Scroll = Put<Deki2D::ScrollComponent>(page);
        m_Scroll->inputCollider.Set(&page);
        m_Scroll->Start();

        auto* bar = new Deki::Object("Slider");
        popup.AddChild(bar);
        m_BarHit = bar->AddComponent<InputCollider>();
        m_Slider = Put<Deki2D::SliderComponent>(*bar);
        m_Slider->width = 20.0f;
        m_Slider->height = 3.0f;
        m_Slider->minValue = 0.0f;
        m_Slider->maxValue = 100.0f;
        m_Slider->value = 50.0f;
        m_Slider->inputCollider.Set(bar);
        m_Slider->Start();
        m_BarHit->width = 20.0f;
        m_BarHit->height = 3.0f;

        auto* dial = new Deki::Object("Dial");
        popup.AddChild(dial);
        m_DialHit = dial->AddComponent<InputCollider>();
        m_Dial = Put<Deki2D::ArcComponent>(*dial);
        m_Dial->size = 11.0f;
        m_Dial->minValue = 7.0f;
        m_Dial->maxValue = 35.0f;
        m_Dial->step = 0.5f;
        m_Dial->value = 29.0f;
        m_Dial->inputCollider.Set(dial);
        m_DialHit->width = m_DialHit->height = m_Dial->size;
    }

    void TearDown() override
    {
        FocusSystem::PopScope(&popup);
        InputDispatch::ReleaseGesture();
    }

    // As the panel does: a touch reaches all that is under it
    void Send(InputCollider& on, float x, float y, bool down, bool move, bool up)
    {
        m_Drags->ProcessInput(x, y, down, move, up);
        on.ProcessInput(x, y, down, move, up);
    }

    // Along the slider to its end, and `drift` down on the way
    float SlideRight(float drift)
    {
        Send(*m_BarHit, -9.0f, 0.0f, true, false, false);
        for (int i = 1; i <= 36; ++i)
        {
            const float share = static_cast<float>(i) / 36.0f;
            Send(*m_BarHit, -9.0f + 19.0f * share, -drift * share, false, true, false);
        }
        const float value = m_Slider->value;
        Send(*m_BarHit, 10.0f, -drift, false, false, true);
        return value;
    }

    Deki::Object page{ "Page" };
    Deki::Object popup{ "Popup" };
    InputCollider* m_Drags = nullptr;
    Deki2D::ScrollComponent* m_Scroll = nullptr;
    InputCollider* m_BarHit = nullptr;
    Deki2D::SliderComponent* m_Slider = nullptr;
    InputCollider* m_DialHit = nullptr;
    Deki2D::ArcComponent* m_Dial = nullptr;
};

}  // namespace

// What was wrong: the page under the popup took the finger after ten pixels.
TEST_F(Touch, APageLeftAsItIsTakesTheFingerFromAPopup)
{
    FocusSystem::PushScope(&popup, nullptr);
    EXPECT_LT(SlideRight(1.2f), 70.0f);
}

TEST_F(Touch, ASliderInAPopupKeepsTheFinger)
{
    FocusSystem::PushScope(&popup, nullptr);
    Home::CatchDrags(*m_Drags, kWide);
    EXPECT_FLOAT_EQ(SlideRight(1.2f), 100.0f);
    EXPECT_FALSE(InputDispatch::IsGestureClaimed());
}

TEST_F(Touch, ThePageScrollsAgainOnceThePopupIsGone)
{
    FocusSystem::PushScope(&popup, nullptr);
    Home::CatchDrags(*m_Drags, kWide);
    FocusSystem::PopScope(&popup);
    Home::CatchDrags(*m_Drags, kWide);
    m_Drags->ProcessInput(5.0f, -5.0f, true, false, false);
    m_Drags->ProcessInput(5.0f, -3.0f, false, true, false);
    EXPECT_TRUE(InputDispatch::IsGestureClaimedBy(m_Scroll));
    m_Drags->ProcessInput(5.0f, -3.0f, false, false, true);
}

TEST_F(Touch, ABarUnderAPopupClaimsNothing)
{
    // The slider stands for the bar of a tile here
    Home::ClaimOn(*m_BarHit, this);
    EXPECT_TRUE(InputDispatch::IsGestureClaimedBy(this));
    InputDispatch::ReleaseGesture();
    Deki::Object other{ "Other popup" };
    FocusSystem::PushScope(&other, nullptr);
    Home::ClaimOn(*m_BarHit, this);
    EXPECT_FALSE(InputDispatch::IsGestureClaimed());
    FocusSystem::PopScope(&other);
}

// It came down at the left at 29 degrees and was at 35 until it had gone over
// half of the dial.
TEST_F(Touch, ADialTurnsToWhereItIsTouched)
{
    std::vector<float> told;
    m_Dial->AddOnValueChangedCallback([&told](float value) { told.push_back(value); });
    m_Dial->Start();
    Home::TurnsToTouch(*m_Dial, *m_DialHit);
    const float angle = m_Dial->startAngle - m_Dial->sweepAngle * 0.1f;
    m_DialHit->ProcessInput(4.0f * std::cos(angle), 4.0f * std::sin(angle), true, false, false);
    EXPECT_NEAR(m_Dial->value, 10.0f, 0.5f);
    ASSERT_EQ(told.size(), 1u);
    EXPECT_FLOAT_EQ(told.front(), m_Dial->value);
    // Over the gap at the bottom it stays at the end it is at
    m_DialHit->ProcessInput(1.0f, -4.0f, false, true, false);
    EXPECT_FLOAT_EQ(m_Dial->value, 7.0f);
}

TEST_F(Touch, ADialWiredFirstTurnsTheSame)
{
    Home::TurnsToTouch(*m_Dial, *m_DialHit);
    m_Dial->Start();
    m_DialHit->ProcessInput(-4.0f, 0.0f, true, false, false);
    EXPECT_LT(m_Dial->value, 15.0f);
}
