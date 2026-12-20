#include "setup/CardScreens.h"

#include "common/Style.h"
#include "ha/Cards.h"
#include "ha/Places.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <memory>
#include <utility>

namespace Home
{

void CardScreens::ShowScenes(SetupView& view)
{
    view.title = "Scene buttons";
    view.note = []
    { return std::string("Under your rooms. To make one of your own, tap Edit and then a button there."); };
    std::vector<SetupLine> lines;
    for (size_t i = 0; i < std::min(m_State.draft.scenes.size() + 1, kMaxScenes); ++i)
    {
        const bool used = i < m_State.draft.scenes.size();
        const ScenePlan scene = used ? m_State.draft.scenes[i] : ScenePlan{};
        const std::string from = !used                  ? std::string()
                                 : scene.entity.empty() ? std::string("Made on the panel")
                                                        : m_State.NameOf(scene.entity);
        lines.push_back({ .row = { .icon = used ? "spark" : "plus",
                                   .name = used ? scene.name : "Add one from Home Assistant",
                                   .value = from,
                                   .end = SetupRow::End::Open,
                                   .up = used && i > 0,
                                   .down = i + 1 < m_State.draft.scenes.size() },
                          .tap = [this, i, scene](RowTap where)
                          {
                              if (where != RowTap::Row)
                              {
                                  MoveBy(m_State.draft.scenes, i, where);
                                  m_Screens.Redraw();
                                  return;
                              }
                              m_Picker.PickOne("Scene button", Use::Scene, scene.entity, "Nothing: remove this button",
                                               [this, i](std::string id, std::string name)
                                               {
                                                   std::vector<ScenePlan>& scenes = m_State.draft.scenes;
                                                   const bool there = i < scenes.size();
                                                   if (id.empty())
                                                   {
                                                       if (there)
                                                       {
                                                           scenes.erase(scenes.begin() +
                                                                        static_cast<std::ptrdiff_t>(i));
                                                       }
                                                       return;
                                                   }
                                                   ScenePlan plan{ .name = std::move(name), .entity = std::move(id) };
                                                   if (there)
                                                   {
                                                       scenes[i] = std::move(plan);
                                                   }
                                                   else
                                                   {
                                                       scenes.push_back(std::move(plan));
                                                   }
                                               });
                          } });
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void CardScreens::PickBlinds()
{
    const auto at = [this](std::string_view id)
    { return std::ranges::find(m_State.draft.blinds, id, &NamedEntity::entity); };
    m_Picker.PickMany({ .title = "Blinds",
                        .use = Use::Blind,
                        .most = kMaxBlinds,
                        .count = [this] { return m_State.draft.blinds.size(); },
                        .has = [this, at](std::string_view id) { return at(id) != m_State.draft.blinds.end(); },
                        .flip =
                            [this, at](const ListedDevice& device)
                        {
                            if (const auto found = at(device.id); found != m_State.draft.blinds.end())
                            {
                                m_State.draft.blinds.erase(found);
                                return;
                            }
                            m_State.draft.blinds.push_back(
                                { .name = m_State.NameOf(device), .entity = std::string(device.id) });
                        } });
}

void CardScreens::ShowBlind(SetupView& view, size_t at)
{
    if (at >= m_State.draft.blinds.size())
    {
        view.title = "Blinds";
        return;
    }
    view.title = m_State.draft.blinds[at].name;
    std::vector<SetupLine> lines;
    lines.push_back({ .row = { .icon = "pencil",
                               .name = "Name",
                               .value = m_State.draft.blinds[at].name,
                               .end = SetupRow::End::Open },
                      .tap = [this, at](RowTap)
                      {
                          m_Screens.Type("Name of the blind", "",
                                         { .placeholder = "Window",
                                           .text = m_State.draft.blinds[at].name,
                                           .capital = true,
                                           .next = "OK",
                                           .done = [this, at](const std::string& typed)
                                           {
                                               m_State.draft.blinds[at].name = typed;
                                               m_Screens.Pop();
                                           } });
                      } });
    lines.push_back({ .row = { .icon = "blinds", .name = "Replace it with another blind", .end = SetupRow::End::Open },
                      .tap = [this, at](RowTap)
                      {
                          m_Picker.PickOne("Replace " + m_State.draft.blinds[at].name, Use::Blind,
                                           m_State.draft.blinds[at].entity, "No change",
                                           [this, at](std::string id, std::string name)
                                           {
                                               std::vector<NamedEntity>& blinds = m_State.draft.blinds;
                                               if (id.empty() || at >= blinds.size() || id == blinds[at].entity)
                                               {
                                                   return;
                                               }
                                               blinds[at] = { .name = std::move(name), .entity = std::move(id) };
                                               // Once on the panel: where it was is free again
                                               for (size_t b = blinds.size(); b-- > 0;)
                                               {
                                                   if (b != at && blinds[b].entity == blinds[at].entity)
                                                   {
                                                       blinds.erase(blinds.begin() + static_cast<std::ptrdiff_t>(b));
                                                   }
                                               }
                                           });
                      } });
    lines.push_back({ .row = { .icon = "close", .name = "Take it off the panel" },
                      .tap =
                          [this, at](RowTap)
                      {
                          m_State.draft.blinds.erase(m_State.draft.blinds.begin() + static_cast<std::ptrdiff_t>(at));
                          m_Screens.Leave();
                      },
                      .sure = "Tap again to take it off" });
    m_Screens.LinesOf(view, std::move(lines));
}

void CardScreens::PickSingle(std::string title, Use use, std::string HomeSetup::* field)
{
    m_Picker.PickOne(std::move(title), use, m_State.draft.*field, "None",
                     [this, field](std::string id, std::string) { m_State.draft.*field = std::move(id); });
}

SetupLine CardScreens::SingleLine(std::string icon, std::string name, Use use, std::string HomeSetup::* field)
{
    return { .row = { .icon = std::move(icon),
                      .name = name,
                      .value = m_State.NameOf(m_State.draft.*field),
                      .end = SetupRow::End::Open },
             .tap = [this, name, use, field](RowTap) { PickSingle(name, use, field); } };
}

void CardScreens::ShowDoor(SetupView& view)
{
    view.title = "Front door";
    view.note = [] { return std::string("What the card shows. Tap one to pick yours."); };
    m_Screens.LinesOf(view, { SingleLine("lock", "Lock", Use::Lock, &HomeSetup::lock),
                              SingleLine("bell", "Doorbell", Use::Doorbell, &HomeSetup::doorbell),
                              SingleLine("camera", "Camera", Use::Camera, &HomeSetup::camera) });
}

void CardScreens::ShowEnergy(SetupView& view)
{
    view.title = "Energy";
    view.note = [] { return std::string("The meters the two cards show. Tap one to pick yours."); };
    m_Screens.LinesOf(view, { SingleLine("bolt", "Power the house uses now", Use::Power, &HomeSetup::power),
                              SingleLine("gauge", "Energy from the grid", Use::Energy, &HomeSetup::grid),
                              SingleLine("solar", "Energy from solar panels", Use::Energy, &HomeSetup::solar),
                              SingleLine("bolt", "Energy sent back to the grid", Use::Energy, &HomeSetup::returned) });
}

}
