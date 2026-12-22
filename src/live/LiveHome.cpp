#include "live/LiveHome.h"

#include "common/Store.h"
#include "ha/Can.h"
#include "ha/NewDevices.h"
#include "ha/Words.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include <deki/LogSystem.h>

namespace Home
{

namespace
{
// A scene of Home Assistant's is run, not on: its button is lit this long
constexpr float kSceneSeconds = 1.5f;
constexpr float kRefusedSeconds = 5.0f;
// How long each blind takes
constexpr std::string_view kBlindsFile = "blinds.txt";
// The cover of what is playing, as the card has room for it
constexpr int kCover = 112;
constexpr float kCoverRound = 12.0f;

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
    m_Changed = std::move(changed);

    panel.house.Load(setup.rooms);
    panel.scenes.Load(NamesOf(setup.scenes));
    panel.media.Load([this](std::string_view command)
                     { m_Link->Call(PlayerCall(m_Setup.media, m_Player, command)); });
    panel.energy.ShowNone("Waiting for today");
    panel.header.HideWeather();
    m_Locks.Start(link, std::move(pad));
    m_Lists.Start(link);
    m_Door.Wire(parts, setup, m_Locks);
    m_Camera.Wire(parts, setup, panel.more, m_Pictures);
    m_Vacuum.Wire(parts, setup, link);
    m_Things.Start(link);
    m_Things.LoadBlinds(Store::Read(kBlindsFile));
    m_Tiles.Start(link, m_Locks, m_Things);
    m_Stills.Start(m_Pictures, setup.server, setup.token);
    ShowRooms();
}

void LiveHome::Change(const HomeSetup& setup)
{
    const bool scenes = setup.scenes != m_Setup.scenes;
    m_Setup = setup;
    m_Setup.token.clear();
    m_Panel->house.Load(setup.rooms);
    if (scenes)
    {
        m_Panel->scenes.Load(NamesOf(setup.scenes));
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

void LiveHome::TapTile(int tile)
{
    m_Tiles.Tap(tile);
    Changed();
}

void LiveHome::SwitchTile(int tile, bool on)
{
    m_Things.Switch(Spots()[static_cast<size_t>(tile)].ids, on);
    Changed();
}

Details LiveHome::DetailsFor(int tile) const
{
    const Spot& spot = Spots()[static_cast<size_t>(tile)];
    Details details = DetailsOf(spot, m_Things.All());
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
    m_Things.Settle(Spots()[static_cast<size_t>(tile)].ids.front());
    Changed();
}

void LiveHome::SetLevel(int tile, Level level, float percent)
{
    m_Things.SetLevel(Spots()[static_cast<size_t>(tile)].ids, level, percent);
    Changed();
}

void LiveHome::SetTone(int tile, int tone)
{
    m_Things.SetTone(Spots()[static_cast<size_t>(tile)].ids, tone);
    Changed();
}

void LiveHome::SetTint(int tile, const Swatch& colour)
{
    m_Things.SetTint(Spots()[static_cast<size_t>(tile)].ids, colour);
    Changed();
}

void LiveHome::SetTarget(int tile, float degrees)
{
    m_Things.SetTarget(Spots()[static_cast<size_t>(tile)].ids.front(), degrees);
    Changed();
}

void LiveHome::SetMode(int tile, const std::string& mode)
{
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
    m_Things.Switch(m_Setup.rooms[static_cast<size_t>(room)].lights, on);
    Changed();
}

void LiveHome::MoveBlinds(bool open)
{
    for (const NamedEntity& blind : m_Setup.blinds)
    {
        m_Things.Do(blind.entity, open ? Act::Open : Act::Close);
    }
}

void LiveHome::RunScene(int i)
{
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
        m_SceneLit = kSceneSeconds;
    }
}

void LiveHome::SetScenes(std::vector<ScenePlan> scenes)
{
    m_Setup.scenes = std::move(scenes);
    m_Panel->scenes.Load(NamesOf(m_Setup.scenes));
}

// ---------------------------------------------------------------------------
// From Home Assistant to the panel

void LiveHome::Update(float seconds, const HomeLink::News* news, const HomeClock::Time& now)
{
    if (m_Things.Update(seconds))
    {
        Changed();
    }
    if (news)
    {
        Take(*news);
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
    m_Panel->power.Update(seconds, watts);
    if (m_Tiles.Update(seconds))
    {
        m_TilesChanged();
    }
    m_Stills.Update(seconds);
    m_Locks.Update(seconds, m_Things.All());
    m_Lists.Update(seconds);
    m_Door.Update(seconds);
    m_Camera.Update(seconds, m_Link->State() == LinkState::Online, now);
    if (std::optional<HomePictures::Ready> cover = m_Pictures.Take(HomePictures::kCover))
    {
        m_Panel->media.SetCover(std::move(cover->sprite));
    }
    m_Refused = std::max(0.0f, m_Refused - seconds);
    ShowNotice();
}

void LiveHome::Take(const HomeLink::News& news)
{
    m_Things.Take(news);
    m_Lists.Take(news);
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
        m_Panel->energy.ShowDay(*news.energy, !m_Setup.solar.empty());
    }
    if (news.entities.empty() && !news.refused)
    {
        return;
    }
    ShowRooms();
    ShowMedia();
    ShowWeather();
    m_Tiles.Refresh(Clock());
    // The inspector tells more of a device than its tile does
    m_TilesChanged();
    m_Door.Show(Find(m_Setup.lock), Find(m_Setup.doorbell), Clock());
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

void LiveHome::ShowMedia()
{
    const Entity* player = Find(m_Setup.media);
    if (!player || *player == m_Player)
    {
        return;
    }
    if (player->picture != m_Player.picture)
    {
        // Over Home Assistant, wherever the player has it from
        m_Panel->media.SetCover(nullptr);
        if (!player->picture.empty())
        {
            m_Pictures.Ask(HomePictures::kCover, { .path = "/api/media_player_proxy/" + m_Setup.media,
                                                   .width = kCover,
                                                   .height = kCover,
                                                   .round = kCoverRound });
        }
    }
    m_Player = *player;
    MediaCard::Track track;
    track.known = player->Available();
    track.playing = player->state == "playing";
    track.player = Drawable(player->name);
    track.title = Drawable(player->title);
    track.artist = Drawable(player->artist);
    track.length = player->duration;
    track.at = player->played;
    track.back = Can(*player, kCanGoBack);
    track.skips = Can(*player, kCanSkip);
    track.plays = Can(*player, kCanPlayMusic);
    // It says where the track was at some time; it played on since
    const std::optional<double> now = Clock();
    const std::optional<double> from = ReadTime(player->playedAt);
    if (track.playing && track.at && now && from)
    {
        *track.at += static_cast<float>(std::clamp(*now - *from, 0.0, 86400.0));
    }
    m_Panel->media.SetTrack(track);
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
    switch (m_Link->State())
    {
        case LinkState::Unreachable: m_Panel->header.SetNotice("Home Assistant offline · retrying"); break;
        case LinkState::BadToken: m_Panel->header.SetNotice("Home Assistant: sign in again"); break;
        case LinkState::Connecting: m_Panel->header.SetNotice("Connecting to Home Assistant..."); break;
        default:
            if (m_Refused > 0.0f)
            {
                m_Panel->header.SetNotice("Home Assistant could not do that");
            }
            else if (m_Waiting > 0)
            {
                m_Panel->header.SetNotice(NewDevicesText(m_Waiting) + " · tap to see", true);
            }
            else
            {
                m_Panel->header.SetNotice({});
            }
            break;
    }
}

}
