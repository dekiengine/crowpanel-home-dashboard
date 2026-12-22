#pragma once

// The photos for the wall that are in Home Assistant, in its Media: it finds
// them, looks again while the panel shows one so that a new one or one taken
// out is seen soon, and says where each is fetched from. The gallery fetches
// and reads them.

#include "art/ArtSettings.h"
#include "art/Gallery.h"
#include "ha/HomeLink.h"
#include "ha/MediaFolder.h"

#include <map>
#include <string>
#include <vector>

namespace Home
{

class HomePhotos
{
public:
    void Start(HomeLink& link, Gallery& gallery, const HomeSetup& setup);
    // `shown`: a picture is on the wall, or somebody sets it up.
    void Update(float seconds, const HomeLink::News* news, const ArtSettings& settings, bool shown);
    // As soon as it can
    void LookAgain() { m_Next = 0.0f; }

    // Goes up with every change of what follows, for a screen that shows it.
    int Changes() const { return m_Changes; }
    size_t Count() const { return m_Count; }
    // Pictures there the panel cannot read
    size_t Strange() const { return m_Strange; }
    // The folder they are in, as Home Assistant calls it; empty for none
    const std::string& Folder() const { return m_Folder; }

    // Looking for a folder: what is in this one of Media; empty for the places
    // there are.
    void Open(const std::string& id);
    const std::string& Opened() const { return m_Opened; }
    const std::vector<MediaItem>& Items() const { return m_Items; }
    enum class Browse
    {
        Waiting,
        Here,
        // No answer, or none such
        Failed,
    };
    Browse State() const { return m_Browse; }

private:
    enum class For
    {
        // The folder "My media", to find the one with the photos
        Finding,
        // A folder of photos, or one in it
        Listing,
        Browsing,
        // Where a picture is
        Where,
    };
    struct Asked
    {
        For what = For::Listing;
        std::string id{};
        // Folders it is in, below the one wanted
        int depth = 0;
        float waited = 0.0f;
    };

    bool Ask(Asked asked);
    void Look();
    void Take(const Asked& asked, const MediaAnswer& answer);
    void Gather(const MediaAnswer& answer, int depth, bool deeper);
    // All there is has come
    void Finish();
    void GiveUp();

    HomeLink* m_Link = nullptr;
    Gallery* m_Gallery = nullptr;
    const HomeSetup* m_Setup = nullptr;
    // As in the settings
    std::string m_From;
    std::string m_FromName;
    bool m_Online = false;
    bool m_Shown = false;
    // Seconds until it looks again
    float m_Next = 0.0f;
    std::map<int, Asked> m_Asked;

    // The look under way
    bool m_Looking = false;
    int m_Folders = 0;
    std::vector<std::string> m_Found;
    size_t m_FoundStrange = 0;
    std::string m_FoundIn;
    // Those straight in "My media", for when its folder of photos is empty
    MediaAnswer m_Loose;

    int m_Changes = 0;
    size_t m_Count = 0;
    size_t m_Strange = 0;
    std::string m_Folder;

    std::string m_Opened;
    std::vector<MediaItem> m_Items;
    Browse m_Browse = Browse::Here;
};

}
