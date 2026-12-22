#include "live/HomePhotos.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace Home
{

namespace
{
constexpr size_t kMostPhotos = 1000;
// As its own page has it; the answer has the name of the folder on the disk
constexpr std::string_view kMyMediaName = "My media";
// Folders in the one picked: years, trips
constexpr int kMostDepth = 2;
constexpr int kMostFolders = 40;
constexpr float kWaitSeconds = 12.0f;
// Home Assistant does not say when a folder changes. Its own is a look at a
// disk; another place may be a service on the internet
constexpr float kOwnEvery = 20.0f;
constexpr float kOtherEvery = 900.0f;
constexpr float kAgain = 30.0f;

// Answers for a screen that is gone have a number of their own
int NextSerial()
{
    static int s_Serial = 0;
    return ++s_Serial;
}
}

void HomePhotos::Start(HomeLink& link, Gallery& gallery, const HomeSetup& setup)
{
    m_Link = &link;
    m_Gallery = &gallery;
    m_Setup = &setup;
    gallery.OnWhere(
        [this](const std::string& id)
        {
            if (!Ask({ .what = For::Where, .id = id }))
            {
                m_Gallery->Where(id, std::nullopt);
            }
        });
}

bool HomePhotos::Ask(Asked asked)
{
    const int serial = NextSerial();
    if (!m_Link || !m_Link->Media({ .serial = serial, .id = asked.id, .where = asked.what == For::Where }))
    {
        return false;
    }
    m_Asked[serial] = std::move(asked);
    return true;
}

void HomePhotos::Look()
{
    std::erase_if(m_Asked,
                  [](const auto& one) { return one.second.what == For::Finding || one.second.what == For::Listing; });
    m_Found.clear();
    m_FoundStrange = 0;
    m_FoundIn.clear();
    m_Loose = {};
    m_Folders = 1;
    m_Next = kAgain;
    if (m_From == kFromPanel)
    {
        Finish();
        return;
    }
    m_Looking = Ask(m_From.empty() ? Asked{ .what = For::Finding, .id = std::string(kMyMedia) }
                                   : Asked{ .what = For::Listing, .id = m_From });
}

void HomePhotos::Gather(const MediaAnswer& answer, int depth, bool deeper)
{
    for (const MediaItem& item : answer.items)
    {
        if (item.photo && m_Found.size() < kMostPhotos)
        {
            m_Found.push_back(item.id);
        }
        m_FoundStrange += item.strange ? 1 : 0;
        if (deeper && item.opens && depth < kMostDepth && m_Folders < kMostFolders &&
            Ask({ .what = For::Listing, .id = item.id, .depth = depth + 1 }))
        {
            ++m_Folders;
        }
    }
}

void HomePhotos::Take(const Asked& asked, const MediaAnswer& answer)
{
    switch (asked.what)
    {
        case For::Where: m_Gallery->Where(asked.id, PlaceOf(answer.url, m_Setup->server, m_Setup->token)); return;
        case For::Browsing:
            if (asked.id == m_Opened)
            {
                m_Browse = answer.lost || answer.refused ? Browse::Failed : Browse::Here;
                m_Items = answer.items;
                ++m_Changes;
            }
            return;
        default: break;
    }
    if (answer.lost)
    {
        GiveUp();
        return;
    }
    if (asked.what == For::Finding)
    {
        if (const MediaItem* folder = PhotoFolder(answer.items))
        {
            m_FoundIn = folder->title;
            m_Loose = answer;
            if (!Ask({ .what = For::Listing, .id = folder->id }))
            {
                GiveUp();
            }
            return;
        }
        // Straight in "My media", where Home Assistant puts what is uploaded
        m_FoundIn = kMyMediaName;
        Gather(answer, 0, false);
    }
    else
    {
        if (asked.depth == 0 && m_FoundIn.empty())
        {
            m_FoundIn = m_FromName;
        }
        Gather(answer, asked.depth, true);
    }
    if (std::ranges::none_of(m_Asked, [](const auto& one) { return one.second.what == For::Listing; }))
    {
        Finish();
    }
}

void HomePhotos::Finish()
{
    m_Looking = false;
    if (m_Found.empty() && std::ranges::any_of(m_Loose.items, &MediaItem::photo))
    {
        m_FoundIn = kMyMediaName;
        Gather(m_Loose, 0, false);
    }
    m_Loose = {};
    // The folders in it answer in any order
    std::ranges::sort(m_Found);
    m_Next = m_From.empty() || m_From.starts_with(kMyMedia) ? kOwnEvery : kOtherEvery;
    if (m_Found.size() != m_Count || m_FoundStrange != m_Strange || m_FoundIn != m_Folder)
    {
        ++m_Changes;
    }
    m_Count = m_Found.size();
    m_Strange = m_FoundStrange;
    m_Folder = m_FoundIn;
    m_Gallery->SetHome(std::exchange(m_Found, {}));
}

// Home Assistant is away: what it had stays.
void HomePhotos::GiveUp()
{
    m_Looking = false;
    m_Next = kAgain;
    std::erase_if(m_Asked,
                  [](const auto& one) { return one.second.what == For::Finding || one.second.what == For::Listing; });
}

void HomePhotos::Open(const std::string& id)
{
    m_Opened = id;
    m_Items.clear();
    m_Browse = Ask({ .what = For::Browsing, .id = id }) ? Browse::Waiting : Browse::Failed;
    ++m_Changes;
}

void HomePhotos::Update(float seconds, const HomeLink::News* news, const ArtSettings& settings, bool shown)
{
    if (!m_Link)
    {
        return;
    }
    std::vector<std::pair<Asked, MediaAnswer>> answers;
    if (news)
    {
        for (const MediaAnswer& answer : news->media)
        {
            if (auto asked = m_Asked.extract(answer.serial))
            {
                answers.emplace_back(std::move(asked.mapped()), answer);
            }
        }
    }
    for (auto one = m_Asked.begin(); one != m_Asked.end();)
    {
        one->second.waited += seconds;
        if (one->second.waited < kWaitSeconds)
        {
            ++one;
            continue;
        }
        answers.emplace_back(std::move(one->second), MediaAnswer{ .lost = true });
        one = m_Asked.erase(one);
    }
    for (const auto& [asked, answer] : answers)
    {
        Take(asked, answer);
    }

    m_Next -= seconds;
    const bool online = m_Link->State() == LinkState::Online;
    const bool changed = settings.from != m_From;
    // Also as the picture comes up, and when the link is back
    const bool wanted = (online && !m_Online) || (shown && !m_Shown);
    m_Online = online;
    m_Shown = shown;
    if (changed)
    {
        m_From = settings.from;
        m_FromName = settings.fromName;
        m_Count = 0;
        m_Strange = 0;
        m_Folder.clear();
        m_Gallery->SetHome({});
        ++m_Changes;
    }
    if (changed || wanted || (shown && !m_Looking && m_Next <= 0.0f))
    {
        if (online || m_From == kFromPanel)
        {
            Look();
        }
    }
}

}
