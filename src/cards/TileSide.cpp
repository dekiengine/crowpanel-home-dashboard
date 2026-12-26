#include "cards/TileSide.h"

#include "FocusSystem.h"
#include "InputCollider.h"

#include <utility>

namespace Home
{

namespace
{
// In pixels: on Home there is no line at the top
constexpr float kPanelUp = 34.0f;
}  // namespace

TileSide::~TileSide()
{
    // The screen can start anew under it
    Deki2D::FocusSystem::PopScope(m_Panel);
}

void TileSide::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch)
{
    m_Panel = parts.Find("Room panel");
    m_Tiles = parts.Find("Group board");
    m_Shade = ObjectOf(parts.Button("Room shade",
                                    [this]
                                    {
                                        if (!m_OnCard)
                                        {
                                            m_Needs.board.Pick(-1);
                                        }
                                    }));
    // A touch reaches all that is under it: what is meant for the card reaches
    // the shade as well, which would close it before the card has the touch
    if (auto* hit = parts.Get<DekiInput::InputCollider>("Room shade"))
    {
        hit->onPointerDown.push_back([this, card = parts.Get<DekiInput::InputCollider>("Room card")](float x, float y)
                                     { m_OnCard = card && card->HitTest(x, y); });
    }
    SetShown(m_Shade, false);
    LiveHome& live = m_Needs.live;
    const auto on = [this](auto run)
    { return [this, run](auto... args) { Picked([&](int tile) { run(tile, args...); }); }; };
    m_Inspector.Wire(
        parts, art, touch,
        { .turn = on([&live](int tile, bool turned) { live.SwitchTile(tile, turned); }),
          .level = on([&live](int tile, Level level, float percent) { live.SetLevel(tile, level, percent); }),
          .settle = on([&live](int tile) { live.Settle(tile); }),
          .tone = on([&live](int tile, int tone) { live.SetTone(tile, tone); }),
          .tint = on([&live](int tile, const Swatch& colour) { live.SetTint(tile, colour); }),
          .target = on([&live](int tile, float degrees) { live.SetTarget(tile, degrees); }),
          .mode = on([&live](int tile, const std::string& mode) { live.SetMode(tile, mode); }),
          .act = on([&live](int tile, Act act) { live.Do(tile, act); }),
          .row = on(
              [this, &live](int tile, int row)
              {
                  if (live.Lists().AddsAt(row))
                  {
                      const size_t at = static_cast<size_t>(tile);
                      m_Needs.addItem(live.Spots()[at].ids.front(), live.Tiles()[at].name);
                      return;
                  }
                  live.Lists().Tap(row);
              }),
          .remove = on([&live](int, int row) { live.Lists().Remove(row); }),
          .large = on([this](int tile) { Watch(tile); }),
          .close = [this] { m_Needs.board.Pick(-1); } });
    m_CameraView.Wire(parts,
                      [this]
                      {
                          m_CameraView.Close();
                          SetShown(m_Tiles, true);
                          Inspect(m_Needs.board.Picked());
                      });
    WireTools(parts);
}

void TileSide::Picked(const std::function<void(int tile)>& run) const
{
    if (const int tile = m_Needs.board.Picked(); tile >= 0)
    {
        run(tile);
    }
}

// Another device for the picked tile, or none. The page becomes somebody's
// own with the first of those.
void TileSide::WireTools(const Parts& parts)
{
    const auto ownPlace = [this](int tile)
    {
        const std::string id = m_Needs.live.Spots()[static_cast<size_t>(tile)].ids.front();
        return m_Needs.menu.OwnPlace(m_Needs.page(), id);
    };
    m_Tools.Wire(parts, { .remove =
                              [this, ownPlace]
                          {
                              Picked(
                                  [&](int tile)
                                  {
                                      const int at = ownPlace(tile);
                                      m_Needs.board.Pick(-1);
                                      if (at < 0)
                                      {
                                          return;
                                      }
                                      ChangeOwn(
                                          [&](MenuPage& page)
                                          {
                                              page.sizes.erase(page.devices[at]);
                                              page.devices.erase(page.devices.begin() + at);
                                          });
                                  });
                          },
                          .replace =
                              [this, ownPlace]
                          {
                              Picked(
                                  [&](int tile)
                                  {
                                      if (const int at = ownPlace(tile); at >= 0)
                                      {
                                          m_Needs.replace(at);
                                      }
                                  });
                          },
                          .rename =
                              [this]
                          {
                              Picked(
                                  [&](int tile)
                                  {
                                      const size_t at = static_cast<size_t>(tile);
                                      m_Needs.rename(m_Needs.live.Spots()[at].ids.front(),
                                                     m_Needs.live.Tiles()[at].name);
                                  });
                          } });
}

void TileSide::ChangeOwn(const std::function<void(MenuPage& page)>& change)
{
    if (m_Needs.menu.Change(m_Needs.page(), change))
    {
        m_Needs.changed();
    }
}

// It is moved up, and what is under it is dimmed and left alone.
void TileSide::LieOver(bool over)
{
    if (over == m_Over || !m_Panel)
    {
        return;
    }
    m_Over = over;
    SetShown(m_Shade, over);
    m_Panel->SetLocalPosition(m_Panel->GetX(), m_Panel->GetY() + (over ? kPanelUp : -kPanelUp) * OnePixel());
    HoldTouch();
}

// While it lies over the tiles all touches are for it: but not while a page
// that opened from it is on the screen, which would not have any.
void TileSide::HoldTouch()
{
    const bool holds = m_Over && m_Panel && m_Panel->IsActiveInHierarchy();
    if (holds != std::exchange(m_Holds, holds))
    {
        holds ? Deki2D::FocusSystem::PushScope(m_Panel, nullptr) : Deki2D::FocusSystem::PopScope(m_Panel);
    }
}

void TileSide::Inspect(int tile)
{
    using View = RoomBoard::View;
    const View view = m_Needs.board.Shown().view;
    const bool own = view == View::Own;
    const bool home = view == View::Home;
    // Every page but the rooms is somebody's to arrange
    const bool arranges = view != View::Rooms && view != View::Room;
    const bool picked = tile >= 0;
    const bool editing = m_Needs.editing();
    m_Tools.Show(arranges && editing, picked && arranges, picked && !IsOurs(m_Needs.live.Spots()[tile].ids.front()));
    const bool inspects = picked && !editing;
    if (inspects)
    {
        m_Inspector.Show(m_Needs.live.Tiles()[tile], m_Needs.live.DetailsFor(tile), own || home);
    }
    ShowPanel(inspects || m_Needs.sceneEditing());
    LieOver(inspects && home);
    // On a page of somebody's own it lies over the tiles
    m_Needs.board.SetCovered(inspects && own);
}

void TileSide::ShowPanel(bool shown)
{
    SetShown(m_Panel, shown);
}

void TileSide::Watch(int tile)
{
    m_CameraView.Open(m_Needs.live.Spots()[tile].ids.front(), m_Needs.live.Tiles()[tile].name);
    // They would take the touches
    SetShown(m_Tiles, false);
    SetShown(m_Panel, false);
    LieOver(false);
}

void TileSide::Renew()
{
    m_Inspector.Renew();
    Refresh();
}

void TileSide::Refresh()
{
    m_Tools.Rest(m_Needs.live.Rests());
    if (const int tile = m_Needs.board.Picked(); tile >= 0 && !m_Needs.editing())
    {
        m_Inspector.Refresh(m_Needs.live.Tiles()[tile], m_Needs.live.DetailsFor(tile));
    }
}

void TileSide::ShowTiles()
{
    m_CameraView.Close();
    SetShown(m_Tiles, true);
}

std::optional<LiveStills::Want> TileSide::InspectorWants() const
{
    const int tile = m_Needs.board.Picked();
    if (tile < 0 || !m_Panel || !m_Panel->IsActiveInHierarchy() || m_Needs.sceneEditing())
    {
        return std::nullopt;
    }
    return m_Inspector.Wants(m_Needs.live.Spots()[tile].ids.front());
}

void TileSide::ShowList()
{
    const int tile = m_Needs.board.Picked();
    const bool shown =
        tile >= 0 && m_Panel && m_Panel->IsActiveInHierarchy() && !m_Needs.sceneEditing() && !m_Needs.editing();
    LiveLists& lists = m_Needs.live.Lists();
    lists.Show(shown ? m_Needs.live.Spots()[tile].ids.front() : std::string(),
               shown ? m_Inspector.ListOf() : ListKind::None, m_Inspector.ListAdds(), m_Inspector.ListRemoves());
    if (shown && m_Inspector.ListOf() != ListKind::None)
    {
        m_Inspector.ShowRows(lists.Rows(), lists.Note());
    }
}

void TileSide::Ask()
{
    // Between those that show from now on and those that showed until now
    m_Wants.clear();
    m_Needs.board.AddWants(m_Wants);
    if (m_CameraView.Wants())
    {
        m_Wants.push_back(*m_CameraView.Wants());
    }
    else if (const std::optional<LiveStills::Want> want = InspectorWants())
    {
        m_Wants.push_back(*want);
    }
    m_Needs.live.Stills().Show(m_Wants);
    ShowList();
}

void TileSide::ShowPictures()
{
    LiveStills& stills = m_Needs.live.Stills();
    m_Needs.board.ShowPictures(stills);
    m_CameraView.ShowPicture(stills);
    const std::optional<LiveStills::Want> want = InspectorWants();
    m_Inspector.ShowPicture(want ? stills.Of(*want) : nullptr, want ? stills.Says(*want) : std::string_view());
}

void TileSide::Update(float seconds, std::optional<bool> night)
{
    HoldTouch();
    ShowPictures();
    if (night)
    {
        m_Inspector.SetNight(*night);
    }
    m_Inspector.Update(seconds);
}

}
