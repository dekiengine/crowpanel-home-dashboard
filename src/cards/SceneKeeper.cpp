#include "cards/SceneKeeper.h"

#include "ha/HomeStore.h"

#include <algorithm>
#include <utility>

namespace Home
{

void SceneKeeper::Wire(const Parts& parts, SceneBar& bar, LiveHome& live, HomeSetup& setup,
                       std::function<void(bool)> opened)
{
    m_Live = &live;
    m_Setup = &setup;
    bar.OnEdit(
        [this](int button)
        {
            const std::vector<ScenePlan>& scenes = m_Live->Scenes();
            m_Edit.Open(button, static_cast<size_t>(button) < scenes.size() ? scenes[button] : ScenePlan{});
        });
    m_Edit.Wire(parts, { .keep =
                             [this](int button, const std::string& name, const SceneEdit::Chosen& chosen)
                         {
                             ScenePlan scene{ .name = name, .entity = {} };
                             for (int p = 0; p < kParts; ++p)
                             {
                                 if (chosen[p])
                                 {
                                     const std::vector<KeptState> kept = m_Live->Keep(static_cast<Part>(p));
                                     scene.kept.insert(scene.kept.end(), kept.begin(), kept.end());
                                 }
                             }
                             if (scene.kept.empty())
                             {
                                 return;
                             }
                             std::vector<ScenePlan> scenes = m_Live->Scenes();
                             if (static_cast<size_t>(button) < scenes.size())
                             {
                                 scenes[button] = std::move(scene);
                             }
                             else
                             {
                                 scenes.push_back(std::move(scene));
                             }
                             Keep(std::move(scenes));
                         },
                         .rename =
                             [this](int button, const std::string& name)
                         {
                             std::vector<ScenePlan> scenes = m_Live->Scenes();
                             scenes[button].name = name;
                             Keep(std::move(scenes));
                         },
                         .empty =
                             [this](int button)
                         {
                             std::vector<ScenePlan> scenes = m_Live->Scenes();
                             scenes.erase(scenes.begin() + button);
                             Keep(std::move(scenes));
                         },
                         .count =
                             [this]
                         {
                             SceneEdit::Counts counts;
                             for (int p = 0; p < kParts; ++p)
                             {
                                 const std::vector<KeptState> kept = m_Live->Keep(static_cast<Part>(p));
                                 counts[p] = { .all = static_cast<int>(kept.size()),
                                               .on = static_cast<int>(std::ranges::count_if(kept, &KeptState::on)) };
                             }
                             return counts;
                         },
                         .opened = std::move(opened) });
}

void SceneKeeper::Keep(std::vector<ScenePlan> scenes)
{
    m_Setup->scenes = scenes;
    HomeStore::Save(*m_Setup);
    m_Live->SetScenes(std::move(scenes));
}

}
