#include "live/LiveHome.h"

#include "common/Store.h"
#include "ha/Can.h"
#include "ha/NewDevices.h"
#include "ha/Words.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <utility>

#include <deki/LogSystem.h>

namespace Home
{

namespace
{
// A scene of Home Assistant's is run, not on: its button is lit this long
constexpr float kSceneSeconds = 1.5f;
constexpr float kRefusedSeconds = 5.0f;
constexpr float kDoorSeconds = 4.0f;
// How long each blind takes
constexpr std::string_view kBlindsFile = "blinds.txt";

Header::Sky SkyOf(std::string_view condition)
{
    if (condition == "sunny")
    {
        return Header::Sky::Sun;
    }
    if (condition == "clear-night")
    {
        return Header::Sky::Moon;
    }
    if (condition == "partlycloudy")
    {
        return Header::Sky::CloudSun;
    }
    if (condition == "snowy" || condition == "snowy-rainy")
    {
        return Header::Sky::Snow;
    }
    if (condition == "rainy" || condition == "pouring" || condition == "lightning-rainy" || condition == "hail")
    {
        return Header::Sky::Rain;
    }
    return Header::Sky::Cloud;
}

template <typename Named>
std::vector<std::string> NamesOf(const std::vector<Named>& list)
{
    std::vector<std::string> names;
    for (const Named& one : list)
    {
        names.push_back(Drawable(one.name));
    }
    return names;
}
}

std::optional<double> LiveHome::Clock()
{
    using namespace std::chrono;
    const double now = duration<double>(system_clock::now().time_since_epoch()).count();
    // 2025: a board without a clock starts at 1970
    return now > 1735689600.0 ? std::optional(now) : std::nullopt;
}

void LiveHome::Start(const Parts& parts, const Panel& panel, HomeLink& link, const HomeSetup& setup, LiveLocks::Pad pad,
                     std::function<void(int)> changed)
{
    m_Pictures.Start(setup.server, setup.token);
    m_Setup = setup;
    // Only those two need it
    m_Setup.token.clear();
    m_Link = &link;
    m_Panel.emplace(panel);
    panel.gate.OnTouch([this] { m_Reach.Tell(); });
    m_Changed = std::move(changed);

    panel.house.Load(setup.rooms);
    panel.scenes.Load(NamesOf(setup.scenes));
    panel.header.HideWeather();
    m_Locks.Start(link, std::move(pad));
    m_Lists.Start(link, 0);
    m_Todo.Start(link, 1);
    m_Door.Wire(parts, setup, m_Locks);
    m_Vacuum.Wire(parts, setup, link);
    m_Things.Start(link);
    m_Things.LoadBlinds(Store::Read(kBlindsFile));
    m_Tiles.Start(link, m_Locks, m_Things);
    m_Stills.Start(m_Pictures, setup.server, setup.token);
    m_Faces.Wire(parts, panel.art, panel.touch, [this](const FaceAct& act) { OnFace(act); });
    m_Faces.SetScenes(NamesOf(setup.scenes));
    m_Faces.Start(link, m_Pictures, m_Things, setup);
    ShowRooms();
}

void LiveHome::Change(const HomeSetup& setup)
{
    const bool scenes = setup.scenes != m_Setup.scenes;
    m_Setup = setup;
    m_Setup.token.clear();
    m_Panel->house.Load(setup.rooms);
    m_Faces.Change(setup);
    m_Warnings.Look(m_Setup, m_Things.All(), {});
    if (scenes)
    {
        m_Panel->scenes.Load(NamesOf(setup.scenes));
        m_Faces.SetScenes(NamesOf(setup.scenes));
    }
    for (size_t i = 0; i < m_Setup.rooms.size(); ++i)
    {
        m_Panel->house.SetState(static_cast<int>(i), StateOf(m_Setup.rooms[i], m_Things.All()));
    }
}

// ---------------------------------------------------------------------------
// From the panel to Home Assistant

void LiveHome::Changed()
{
    ShowRooms();
    m_Tiles.Refresh(Clock());
    m_TilesChanged();
}

bool LiveHome::Gets()
{
    if (m_Reach.Here())
    {
        return true;
    }
    m_Reach.Tell();
    m_TilesChanged();
    return false;
}

void LiveHome::TapTile(int tile)
{
    if (!Gets())
    {
        return;
    }
    m_Tiles.Tap(tile);
    Changed();
}

void LiveHome::SwitchTile(int tile, bool on)
{
    if (!Gets())
    {
        return;
    }
    m_Things.Switch(Spots()[static_cast<size_t>(tile)].ids, on);
    Changed();
}

Details LiveHome::DetailsFor(int tile) const
{
    const Spot& spot = Spots()[static_cast<size_t>(tile)];
    Details details = DetailsOf(spot, m_Things.All());
    details.rests = m_Resting;
    const auto open = std::ranges::find(details.bars, Level::Open, &Details::Bar::level);
    if (open != details.bars.end())
    {
        open->goal = m_Things.Goal(spot.ids.front());
    }
    if (details.opening)
    {
        details.opening->goal = m_Things.Goal(spot.ids.front());
    }
    return details;
}

void LiveHome::Settle(int tile)
{
    if (!Gets())
    {
        return;
    }
    m_Things.Settle(Spots()[static_cast<size_t>(tile)].ids.front());
    Changed();
}

void LiveHome::SetLevel(int tile, Level level, float percent)
{
    if (!Gets())
    {
        return;
    }
    m_Things.SetLevel(Spots()[static_cast<size_t>(tile)].ids, level, percent);
    Changed();
}

void LiveHome::SetTone(int tile, int tone)
{
    if (!Gets())
    {
        return;
    }
    m_Things.SetTone(Spots()[static_cast<size_t>(tile)].ids, tone);
    Changed();
}

void LiveHome::SetTint(int tile, const Swatch& colour)
{
    if (!Gets())
    {
        return;
    }
    m_Things.SetTint(Spots()[static_cast<size_t>(tile)].ids, colour);
    Changed();
}

void LiveHome::SetTarget(int tile, float degrees)
{
    if (!Gets())
    {
        return;
    }
    m_Things.SetTarget(Spots()[static_cast<size_t>(tile)].ids.front(), degrees);
    Changed();
}

void LiveHome::SetMode(int tile, const std::string& mode)
{
    if (!Gets())
    {
        return;
    }
    const std::string& id = Spots()[static_cast<size_t>(tile)].ids.front();
    if (DomainOf(id) == "alarm_control_panel")
    {
        // It can want a code
        if (const Entity* alarm = m_Things.Find(id))
        {
            m_Locks.Work(id, *alarm, "alarm_" + mode);
        }
        return;
    }
    m_Things.SetMode(id, mode);
    Changed();
}

void LiveHome::Do(int tile, Act act)
{
    if (!Gets())
    {
        return;
    }
    const std::string& id = Spots()[static_cast<size_t>(tile)].ids.front();
    const bool asks = Tiles()[static_cast<size_t>(tile)].asks && (act == Act::Open || act == Act::Sound);
    // An automation's tap switches it; its Run runs it
    const bool runs = act == Act::Run && DomainOf(id) != "automation";
    if (act == Act::Lock || act == Act::Unlock || runs || asks)
    {
        // What opens the house or is loud asks first, and a lock can want its code
        TapTile(tile);
        return;
    }
    m_Things.Do(Spots()[static_cast<size_t>(tile)].ids.front(), act);
    Changed();
}

void LiveHome::SwitchLights(int room, bool on)
{
    if (!Gets())
    {
        return;
    }
    m_Things.Switch(m_Setup.rooms[static_cast<size_t>(room)].lights, on);
    Changed();
}

void LiveHome::MoveBlinds(bool open)
{
    if (!Gets())
    {
        return;
    }
    for (const NamedEntity& blind : m_Setup.blinds)
    {
        m_Things.Do(blind.entity, open ? Act::Open : Act::Close);
    }
}

void LiveHome::RunScene(int i)
{
    if (!Gets())
    {
        return;
    }
    if (static_cast<size_t>(i) < m_Setup.scenes.size())
    {
        const ScenePlan& scene = m_Setup.scenes[i];
        if (!scene.entity.empty())
        {
            m_Link->Call(Home::RunScene(scene.entity));
        }
        else
        {
            for (ServiceCall& call : CallsFor(scene.kept, m_Things.All()))
            {
                m_Link->Call(std::move(call));
            }
        }
        m_Panel->scenes.Mark(i);
        m_Faces.MarkScene(i);
        m_SceneLit = kSceneSeconds;
    }
}

void LiveHome::SetScenes(std::vector<ScenePlan> scenes)
{
    m_Setup.scenes = std::move(scenes);
    m_Panel->scenes.Load(NamesOf(m_Setup.scenes));
    m_Faces.SetScenes(NamesOf(m_Setup.scenes));
}

void LiveHome::WorkFrontDoor()
{
    const Entity* lock = Find(m_Setup.lock);
    if (!lock || !lock->Available() || !Gets())
    {
        return;
    }
    const bool locked = lock->state == "locked" || lock->state == "locking";
    if (locked && m_DoorAsks <= 0.0f)
    {
        // It opens the house: one tap asks, the next does it
        m_DoorAsks = kDoorSeconds;
        return;
    }
    m_DoorAsks = 0.0f;
    m_Locks.Work(m_Setup.lock, *lock, locked ? "unlock" : "lock");
}

void LiveHome::OnFace(const FaceAct& act)
{
    using What = FaceAct::What;
    if (act.what == What::Lock)
    {
        WorkFrontDoor();
        return;
    }
    if (act.what == What::Scene)
    {
        RunScene(static_cast<int>(act.value));
        return;
    }
    if (act.what == What::Tick)
    {
        if (Gets())
        {
            m_Todo.Tap(static_cast<int>(act.value));
        }
        return;
    }
    if (act.what == What::Remove)
    {
        if (Gets())
        {
            m_Todo.Remove(static_cast<int>(act.value));
        }
        return;
    }
    const auto spot = std::ranges::find_if(Spots(), [&act](const Spot& s) { return s.ids == act.ids; });
    if (spot == Spots().end())
    {
        return;
    }
    const auto tile = static_cast<int>(spot - Spots().begin());
    switch (act.what)
    {
        case What::Switch: TapTile(tile); break;
        case What::Level: SetLevel(tile, DomainOf(act.ids.front()) == "cover" ? Level::Open : Level::Light, act.value); break;
        case What::Settle: Settle(tile); break;
        case What::Tint: SetTint(tile, kSwatches[static_cast<size_t>(act.value)]); break;
        case What::Target: SetTarget(tile, act.value); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// From Home Assistant to the panel

void LiveHome::Update(float seconds, const HomeLink::News* news, bool network, const HomeClock& clock)
{
    const std::string time = clock.Text();
    m_Reach.Update(seconds, m_Link->State(), network, time);
    if (m_Link->TakeDropped())
    {
        m_Reach.Tell();
    }
    MindGate();
    if (m_Reach.Rests() != m_Resting)
    {
        Rest(m_Reach.Rests());
    }
    if (m_Things.Update(seconds))
    {
        Changed();
    }
    if (news)
    {
        Take(*news);
        m_Warnings.Look(m_Setup, m_Things.All(), time);
    }
    if (const std::optional<std::string> learned = m_Things.LearnedBlinds())
    {
        Store::Write(kBlindsFile, *learned);
        // Not before it is known what is there: another panel's, or this one's
        // from before it was set up anew
        if (m_NoteRead)
        {
            m_Link->Keep(*learned);
        }
    }

    if (m_SceneLit > 0.0f)
    {
        m_SceneLit -= seconds;
        if (m_SceneLit <= 0.0f)
        {
            m_Panel->scenes.Mark(std::nullopt);
            m_Faces.MarkScene(std::nullopt);
        }
    }
    std::optional<float> watts;
    if (const Entity* power = Find(m_Setup.power))
    {
        watts = power->Value();
        if (watts && power->unit == "kW")
        {
            *watts *= 1000.0f;
        }
    }
    m_DoorAsks = std::max(0.0f, m_DoorAsks - seconds);
    m_Faces.AskLock(m_DoorAsks > 0.0f);
    m_Faces.Update(seconds, Clock(), clock, watts, m_Resting);
    const std::string list = m_Faces.ListShown();
    const Entity* of = list.empty() ? nullptr : Find(list);
    m_Todo.Show(list, list.empty() ? ListKind::None : ListKind::Items, false, of && Can(*of, kCanRemoveItems));
    m_Todo.Update(seconds);
    if (!list.empty())
    {
        m_Faces.ShowList(m_Todo.Rows(), m_Todo.Note());
    }
    if (m_Tiles.Update(seconds))
    {
        m_TilesChanged();
    }
    m_Stills.Update(seconds);
    m_Locks.Update(seconds, m_Things.All());
    m_Lists.Update(seconds);
    m_Refused = std::max(0.0f, m_Refused - seconds);
    ShowNotice();
}

void LiveHome::Take(const HomeLink::News& news)
{
    m_Things.Take(news);
    m_Lists.Take(news);
    m_Todo.Take(news);
    m_Locks.Take(news.answers);
    if (news.note)
    {
        DEKI_LOG_INFO("SmartHome: Home Assistant keeps the times of %d blinds",
                      static_cast<int>(std::ranges::count(*news.note, '\n')));
        m_NoteRead = true;
        m_Things.MergeBlinds(*news.note);
    }
    if (news.refused)
    {
        m_Refused = kRefusedSeconds;
    }
    if (news.energy)
    {
        TakeDay(*news.energy);
    }
    if (news.entities.empty() && !news.refused && !news.energy)
    {
        return;
    }
    ShowRooms();
    ShowWeather();
    m_Tiles.Refresh(Clock());
    // The inspector tells more of a device than its tile does
    m_TilesChanged();
    m_Door.Show(Find(m_Setup.lock));
    m_Vacuum.Show(Find(m_Setup.vacuum));
}

void LiveHome::ShowRooms()
{
    for (size_t i = 0; i < m_Setup.rooms.size(); ++i)
    {
        const int room = static_cast<int>(i);
        const RoomState state = StateOf(m_Setup.rooms[i], m_Things.All());
        if (state != static_cast<const RoomState&>(m_Panel->house[room]))
        {
            m_Panel->house.SetState(room, state);
            m_Changed(room);
        }
    }
}

// A day is of no device: its tile is told as if it were.
void LiveHome::TakeDay(const EnergyDay& day)
{
    m_Faces.ShowDay(day);
    Entity today;
    today.state = std::format("{:.1f}", UsedIn(day));
    today.unit = "kWh";
    today.cls = "energy";
    m_Things.Put(kEnergyToday, std::move(today));
}

void LiveHome::ShowWeather()
{
    const Entity* weather = Find(m_Setup.weather);
    if (!weather || !weather->Available())
    {
        m_Panel->header.HideWeather();
        return;
    }
    m_Panel->header.ShowWeather(weather->target, SkyOf(weather->state));
}

void LiveHome::ShowNotice()
{
    Header& header = m_Panel->header;
    const bool signsIn = m_Link->State() == LinkState::BadToken;
    header.SetQuiet(signsIn ? std::string() : m_Reach.Says());
    header.SetBell(m_Warnings.GoesOn()        ? Header::Bell::Alarm
                   : signsIn || m_Waiting > 0 ? Header::Bell::News
                                              : Header::Bell::Quiet);
    header.SetAlarm(m_Warnings.Ongoing());
    if (m_Warnings.GoesOn())
    {
        // The alarm is in its place
        header.SetNotice({});
    }
    else if (signsIn)
    {
        // It does not come back by itself
        header.SetNotice("Home Assistant: sign in again");
    }
    else if (m_Reach.Here() && m_Refused > 0.0f)
    {
        header.SetNotice("Home Assistant could not do that");
    }
    else if (m_Reach.Here() && m_Waiting > 0)
    {
        header.SetNotice(NewDevicesText(m_Waiting) + " · tap to see", true);
    }
    else
    {
        header.SetNotice({});
    }
}

void LiveHome::MindGate()
{
    HomeGate& gate = m_Panel->gate;
    gate.Update();
    if (const bool shut = !m_Reach.Here(); shut != gate.IsShut())
    {
        // A finger that is on one is let go of by this
        gate.Shut(shut);
        m_Things.LetGo();
        m_Tiles.LetGo();
        m_Lists.LetGo();
        m_Todo.LetGo();
        m_DoorAsks = 0.0f;
        m_Faces.ShowAnew();
        Changed();
        m_Moved();
    }
}

// The door and the vacuum are there while there is something to see to: that
// is not known now.
void LiveHome::Rest(bool rests)
{
    m_Resting = rests;
    m_Stills.Rest(rests);
    m_Panel->scenes.Rest(rests);
    m_Door.Rest(rests);
    m_Vacuum.Rest(rests);
    m_TilesChanged();
}
}
