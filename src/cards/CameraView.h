#pragma once

// What one camera sees, over the whole page of tiles.

#include "common/Parts.h"
#include "common/Style.h"
#include "live/LiveStills.h"

#include <functional>
#include <optional>
#include <string>

namespace Home
{

class CameraView
{
public:
    void Wire(const Parts& parts, std::function<void()> close);
    void Open(const std::string& camera, const std::string& name);
    void Close();
    bool IsOpen() const { return m_Want.has_value(); }

    const std::optional<LiveStills::Want>& Wants() const { return m_Want; }
    void ShowPicture(const LiveStills& stills);

private:
    std::optional<LiveStills::Want> m_Want;
    Deki::Object* m_Root = nullptr;
    Deki2D::SpriteComponent* m_Picture = nullptr;
    Deki2D::TextComponent* m_Name = nullptr;
    Deki2D::TextComponent* m_Note = nullptr;
};

}
