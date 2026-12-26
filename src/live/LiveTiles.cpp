#include "live/LiveTiles.h"

#include <utility>

namespace Home
{

namespace
{
constexpr float kAskSeconds = 4.0f;
constexpr float kRanSeconds = 1.5f;
}

void LiveTiles::Start(HomeLink& link, LiveLocks& locks, LiveThings& things)
{
    m_Link = &link;
    m_Locks = &locks;
    m_Home = &things;
}

void LiveTiles::Show(std::vector<Spot> spots, std::optional<double> now)
{
    m_Spots = std::move(spots);
    m_Asking = m_Ran = -1;
    m_Plain.clear();
    Refresh(now);
    Dress();
}

bool LiveTiles::Refresh(std::optional<double> now)
{
    std::vector<ThingState> things;
    things.reserve(m_Spots.size());
    for (const Spot& spot : m_Spots)
    {
        things.push_back(ThingOf(spot, m_Home->All(), now));
    }
    if (things == m_Plain)
    {
        return false;
    }
    m_Plain = std::move(things);
    if (m_Asking >= 0 && !m_Plain[m_Asking].asks)
    {
        m_Asking = -1;
    }
    Dress();
    return true;
}

bool LiveTiles::Update(float seconds)
{
    bool changed = false;
    for (auto [which, left] : { std::pair(&m_Asking, &m_AskLeft), std::pair(&m_Ran, &m_RanLeft) })
    {
        if (*which >= 0)
        {
            *left -= seconds;
            if (*left <= 0.0f)
            {
                *which = -1;
                changed = true;
            }
        }
    }
    if (changed)
    {
        Dress();
    }
    return changed;
}

void LiveTiles::Tap(int tile)
{
    const ThingState& state = m_Plain[tile];
    if (!state.known || !state.taps)
    {
        return;
    }
    if (state.asks && m_Asking != tile)
    {
        m_Asking = tile;
        m_AskLeft = kAskSeconds;
        Dress();
        return;
    }
    m_Asking = -1;
    const std::string& id = m_Spots[tile].ids.front();
    const std::string_view domain = DomainOf(id);
    if (domain == "climate" || domain == "water_heater" || Switches(domain))
    {
        m_Home->Switch(m_Spots[tile].ids, !state.on);
        Dress();
        return;
    }
    if (std::optional<ServiceCall> call = TapOn(id, m_Home->All()))
    {
        if (domain == "lock")
        {
            m_Locks->Work(id, *m_Home->Find(id), call->service);
        }
        else if (domain == "cover")
        {
            const bool closes = call->service.starts_with("close") || call->data.ends_with(":0");
            const Move move = call->service.starts_with("stop") ? Move::Stop : closes ? Move::Close : Move::Open;
            m_Home->MoveBlind(id, move, std::move(*call));
        }
        else
        {
            m_Link->Call(std::move(*call));
        }
        if (state.says.starts_with("Tap to run"))
        {
            m_Ran = tile;
            m_RanLeft = kRanSeconds;
        }
    }
    Dress();
}

void LiveTiles::LetGo()
{
    m_Asking = m_Ran = -1;
    Dress();
}

void LiveTiles::Dress()
{
    m_Things = m_Plain;
    if (m_Asking >= 0)
    {
        m_Things[m_Asking].says =
            DomainOf(m_Spots[m_Asking].ids.front()) == "siren" ? "Tap again to sound" : "Tap again to open";
        m_Things[m_Asking].on = m_Things[m_Asking].warns = true;
    }
    if (m_Ran >= 0)
    {
        m_Things[m_Ran].says = "Started";
        m_Things[m_Ran].on = true;
    }
}

}
