#include "cards/CameraView.h"

#include "common/CeramicComponent.h"

#include <utility>

namespace Home
{

namespace
{
// In pixels, as in the scene (gen_scene.py)
constexpr int kWidth = 904;
constexpr int kHeight = 488;
constexpr float kRound = 14.0f;
constexpr int kShade = 64;
}

void CameraView::Wire(const Parts& parts, std::function<void()> close)
{
    m_Root = parts.Find("Camera view");
    m_Picture = parts.Get<Deki2D::SpriteComponent>("Camera view picture");
    m_Name = parts.Get<Deki2D::TextComponent>("Camera view name");
    m_Note = parts.Get<Deki2D::TextComponent>("Camera view note");
    parts.Button("Camera view close", std::move(close));
}

void CameraView::Open(const std::string& camera, const std::string& name)
{
    m_Want = LiveStills::Want{ .camera = camera, .width = kWidth, .height = kHeight, .round = kRound, .shade = kShade };
    // A picture this large, and the next one while it is read, need the room
    CeramicComponent::DropKept();
    SetTextFit(m_Name, name);
    SetShown(m_Root, true);
}

void CameraView::Close()
{
    m_Want.reset();
    SetShown(m_Root, false);
}

void CameraView::ShowPicture(const LiveStills& stills)
{
    if (!m_Picture)
    {
        return;
    }
    Deki2D::Sprite* picture = m_Want ? stills.Of(*m_Want) : nullptr;
    if (m_Picture->sprite.Get() != picture)
    {
        m_Picture->sprite = picture;
    }
    SetShown(ObjectOf(m_Picture), picture != nullptr);
    if (m_Want)
    {
        SetText(m_Note, stills.Says(*m_Want));
    }
}

}
