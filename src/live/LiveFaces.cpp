#include "live/LiveFaces.h"

#include "ClipComponent.h"
#include "InputCollider.h"
#include "common/Scrolling.h"
#include "ha/Can.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

namespace
{
constexpr float kCoverRound = 12.0f;
}

void LiveFaces::Wire(const Parts& parts, const IconArt& art, TouchFeedback& touch, OnFaceAct act)
{
    m_Home = parts.Find("Faces");
    for (int i = 0; i < kMusic; ++i)
    {
        Music& music = m_Music[static_cast<size_t>(i)];
        music.place.root = parts.Find(std::format("Music face {}", i));
        music.card.Wire(parts, i, [this, i](std::string_view command) { Command(i, command); });
    }
    m_EnergyPlace.root = parts.Find("Energy face");
    m_Energy.Wire(parts);
    m_Energy.ShowNone("Waiting for today");
    m_PowerPlace.root = parts.Find("Power face");
    m_Power.Wire(parts);

    size_t next = 0;
    const auto add = [&](Kind kind, HomeCard& card, const std::string& name)
    {
        m_Slots[next++] = { .kind = kind, .card = &card, .place = { .root = parts.Find(name + "face") } };
        card.Start(parts, art, touch, name, act);
    };
    add(Kind::Clock, m_Clock, "Time ");
    // m_TodoPlace
    add(Kind::Todo, m_Todo, "Todo ");
    add(Kind::Scenes, m_Scenes, "Quick ");
    add(Kind::Lock, m_Lock, "Front ");
    for (size_t i = 0; i < m_Dials.size(); ++i)
    {
        add(Kind::Dial, m_Dials[i], std::format("Dial {} ", i));
    }
    for (size_t i = 0; i < m_Levels.size(); ++i)
    {
        add(Kind::Level, m_Levels[i], std::format("Lamp {} ", i));
    }
}

void LiveFaces::Start(HomeLink& link, HomePictures& pictures, const LiveThings& things, const HomeSetup& setup)
{
    m_Link = &link;
    m_Pictures = &pictures;
    m_Things = &things;
    Change(setup);
}

void LiveFaces::Change(const HomeSetup& setup)
{
    m_PowerId = setup.power;
    m_WeatherId = setup.weather;
    m_LockId = setup.lock;
    m_DoorId = setup.lock.empty() ? std::string() : setup.camera;
    m_Solar = !setup.solar.empty();
}

bool LiveFaces::Has(const Spot& spot, TileSize size) const
{
    return KindOf(spot.ids.front(), size) != Kind::None;
}

LiveFaces::Kind LiveFaces::KindOf(std::string_view id, TileSize size) const
{
    if (id == kClockTile || id == kScenesTile)
    {
        return id == kClockTile ? Kind::Clock : Kind::Scenes;
    }
    if (size == TileSize::Small)
    {
        return Kind::None;
    }
    const std::string_view domain = DomainOf(id);
    const bool level = domain == "light" || domain == "cover";
    return domain == "media_player"                          ? Kind::Music
           : id == kEnergyToday                              ? Kind::Energy
           : !m_PowerId.empty() && id == m_PowerId           ? Kind::Power
           : !m_DoorId.empty() && id == m_DoorId             ? Kind::Lock
           : domain == "todo"                                ? Kind::Todo
           : domain == "climate" || domain == "water_heater" ? Kind::Dial
           : level                                           ? Kind::Level
                                                             : Kind::None;
}

bool LiveFaces::Refresh(Slot& slot)
{
    if (slot.kind != Kind::Dial && slot.kind != Kind::Level)
    {
        return true;
    }
    const Entity* first = m_Things->Find(slot.place.id);
    if (!first)
    {
        return false;
    }
    const auto same = [this](const std::string& id, const Entity& seen)
    {
        const Entity* now = m_Things->Find(id);
        return now ? *now == seen : seen == Entity{};
    };
    if (!std::ranges::equal(slot.spot.ids, slot.seen, same))
    {
        slot.seen.clear();
        for (const std::string& id : slot.spot.ids)
        {
            const Entity* now = m_Things->Find(id);
            slot.seen.push_back(now ? *now : Entity{});
        }
        const Details details = DetailsOf(slot.spot, m_Things->All());
        // What keeps people out is no bar to slide over: it asks before it opens
        slot.sets = slot.kind == Kind::Dial ? details.heat.has_value() : !details.bars.empty() && !IsWayIn(first->cls);
        if (slot.sets)
        {
            slot.card->Show(ThingOf(slot.spot, m_Things->All(), std::nullopt), details);
        }
    }
    return slot.sets;
}

bool LiveFaces::ShowCard(Kind kind, const Spot& spot, Deki::Object* tile, const FaceFrame& frame,
                         const Deki2D::ClipComponent& clip)
{
    // Its own, or the one unused for longest
    Slot* slot = nullptr;
    for (Slot& one : m_Slots)
    {
        if (one.kind == kind && one.spot.ids == spot.ids)
        {
            slot = &one;
            break;
        }
        if (one.kind == kind && !one.place.shown && (!slot || one.place.last < slot->place.last))
        {
            slot = &one;
        }
    }
    if (!slot || slot->place.shown)
    {
        return false;
    }
    if (slot->spot != spot)
    {
        slot->spot = spot;
        slot->place.id = spot.ids.front();
        slot->card->ids = spot.ids;
        slot->seen.clear();
    }
    const bool rests = m_Away || frame.rests;
    if (slot->frame != frame || slot->place.last == 0)
    {
        slot->frame = frame;
        slot->card->Rest(rests, m_Away);
        slot->card->Place(frame);
        slot->seen.clear();
    }
    if (!Refresh(*slot))
    {
        return false;
    }
    PutOn(slot->place, tile);
    for (DekiInput::InputCollider* hit : slot->card->Hits())
    {
        CutHit(hit, clip);
    }
    return true;
}

// ---------------------------------------------------------------------------
// On the tiles

void LiveFaces::Begin(bool rests)
{
    m_Rests = rests;
    ++m_Frame;
    EachPlace([](Place& place) { place.shown = false; });
}

// The one that is of this player already, or the one unused for longest.
LiveFaces::Music* LiveFaces::MusicFor(std::string_view id)
{
    const auto its = std::ranges::find_if(m_Music, [id](const Music& music) { return music.place.id == id; });
    if (its != m_Music.end())
    {
        return its->place.shown ? nullptr : &*its;
    }
    Music* oldest = nullptr;
    for (Music& music : m_Music)
    {
        if (!music.place.shown && (!oldest || music.place.last < oldest->place.last))
        {
            oldest = &music;
        }
    }
    if (oldest)
    {
        oldest->place.id = id;
        oldest->player.reset();
        oldest->picture.clear();
        oldest->card.SetCover(nullptr);
        oldest->card.SetTrack({});
    }
    return oldest;
}

void LiveFaces::PutOn(Place& place, Deki::Object* tile)
{
    place.shown = true;
    place.last = m_Frame;
    if (place.root && place.root->GetParent() != tile)
    {
        place.root->SetParent(tile);
        place.root->SetLocalPosition(0.0f, 0.0f);
    }
    SetShown(place.root, true);
}

bool LiveFaces::Show(const Spot& spot, Deki::Object* tile, float width, float height, const Deki2D::ClipComponent& clip)
{
    const std::string_view id = spot.ids.front();
    const FaceFrame frame{ .width = std::round(width * PixelsPerMeter()),
                           .height = std::round(height * PixelsPerMeter()),
                           .rests = m_Rests };
    if (DomainOf(id) == "media_player")
    {
        Music* music = MusicFor(id);
        if (!music)
        {
            return false;
        }
        PutOn(music->place, tile);
        music->card.Place(frame);
        for (DekiInput::InputCollider* hit : music->card.Hits())
        {
            CutHit(hit, clip);
        }
        return true;
    }
    const Kind kind = KindOf(id, frame.IsBig() ? TileSize::Tall : TileSize::Wide);
    if (kind != Kind::Energy && kind != Kind::Power)
    {
        return ShowCard(kind, spot, tile, frame, clip);
    }
    const bool energy = id == kEnergyToday;
    Place& place = energy ? m_EnergyPlace : m_PowerPlace;
    if (place.shown)
    {
        return false;
    }
    PutOn(place, tile);
    energy ? m_Energy.Place(frame) : m_Power.Place(frame);
    return true;
}

void LiveFaces::End()
{
    EachPlace(
        [this](Place& place)
        {
            if (!place.shown && place.root && place.root->GetParent() != m_Home)
            {
                SetShown(place.root, false);
                place.root->SetParent(m_Home);
            }
        });
}

void LiveFaces::Leave(const Deki::Object* tile)
{
    EachPlace(
        [tile](Place& place)
        {
            if (place.root && place.root->GetParent() == tile)
            {
                SetShown(place.root, false);
            }
        });
}

void LiveFaces::ShowAnew()
{
    for (Slot& slot : m_Slots)
    {
        slot.seen.clear();
    }
    for (Music& music : m_Music)
    {
        music.player.reset();
    }
}

void LiveFaces::CancelInput()
{
    const auto cancel = [](const auto& hits)
    {
        for (DekiInput::InputCollider* hit : hits)
        {
            if (hit)
            {
                hit->CancelInput();
            }
        }
    };
    for (Music& music : m_Music)
    {
        cancel(music.card.Hits());
    }
    for (Slot& slot : m_Slots)
    {
        cancel(slot.card->Hits());
    }
}

// ---------------------------------------------------------------------------
// What they show

void LiveFaces::Command(int which, std::string_view command)
{
    Music& music = m_Music[static_cast<size_t>(which)];
    if (!m_Rests && music.player && !m_Link->Call(PlayerCall(music.place.id, *music.player, command)))
    {
        // It did not happen: the card is to show what is
        music.player.reset();
    }
}

void LiveFaces::ShowPlayer(int which, std::optional<double> now)
{
    Music& music = m_Music[static_cast<size_t>(which)];
    const Entity* player = m_Things->Find(music.place.id);
    if (!player)
    {
        return;
    }
    const int side = music.card.CoverSide();
    if (player->picture != music.picture || (side != music.side && !music.picture.empty()))
    {
        if (player->picture != music.picture)
        {
            music.card.SetCover(nullptr);
        }
        music.picture = player->picture;
        music.side = side;
        if (!music.picture.empty() && side > 0)
        {
            // Over Home Assistant, wherever the player has it from
            m_Pictures->Ask(static_cast<size_t>(which), { .path = "/api/media_player_proxy/" + music.place.id,
                                                          .width = side,
                                                          .height = side,
                                                          .round = kCoverRound });
        }
    }
    if (music.player && *music.player == *player)
    {
        return;
    }
    music.player = *player;
    MediaCard::Track track;
    track.known = player->Available();
    track.heard = true;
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
    const std::optional<double> from = ReadTime(player->playedAt);
    if (track.playing && track.at && now && from)
    {
        *track.at += static_cast<float>(std::clamp(*now - *from, 0.0, 86400.0));
    }
    music.card.SetTrack(track);
}

void LiveFaces::ShowDay(const EnergyDay& day)
{
    m_Energy.ShowDay(day, m_Solar);
}

// `rests`: the home cannot be reached, and nobody knows how far a song is.
void LiveFaces::Update(float seconds, std::optional<double> now, const HomeClock& clock, std::optional<float> watts,
                       bool rests)
{
    if (std::exchange(m_Away, rests) != rests)
    {
        for (Slot& slot : m_Slots)
        {
            slot.card->Rest(rests || slot.frame.rests, rests);
            slot.seen.clear();
        }
        m_Todo.Forget();
        for (Music& music : m_Music)
        {
            music.card.Rest(rests);
        }
        m_Scenes.Mark(std::nullopt);
    }
    for (LevelCard& level : m_Levels)
    {
        level.Update();
    }
    if (m_Slots.front().place.shown)
    {
        m_Clock.Tell(clock.Text(), clock.Today(), m_Things->Find(m_WeatherId));
    }
    if (m_Slots[3].place.shown)
    {
        m_Lock.Tell(m_Things->Find(m_LockId), m_LockAsks);
    }
    for (int i = 0; i < kMusic; ++i)
    {
        Music& music = m_Music[static_cast<size_t>(i)];
        std::optional<HomePictures::Ready> cover = m_Pictures->Take(static_cast<size_t>(i));
        if (cover && !music.picture.empty() && (!cover->sprite || cover->sprite->width == music.card.CoverSide()))
        {
            music.card.SetCover(std::move(cover->sprite));
        }
        // One that waits is brought up to date when a tile has it again
        if (music.place.shown)
        {
            ShowPlayer(i, now);
        }
        if (!music.place.id.empty() && !rests)
        {
            music.card.Update(seconds);
        }
    }
    m_Power.Update(seconds, watts, rests);
}

}
