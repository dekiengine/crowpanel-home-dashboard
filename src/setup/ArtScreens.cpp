#include "setup/ArtScreens.h"

#include "common/Store.h"
#include "common/Style.h"
#include "ha/Words.h"

#include <algorithm>
#include <format>
#include <utility>

namespace Home
{

namespace
{
constexpr int kThumbWidth = 224;
constexpr int kThumbHeight = 126;

template <size_t N>
size_t PlaceOf(const std::array<int, N>& choices, int value)
{
    return static_cast<size_t>(std::ranges::find(choices, value) - choices.begin());
}

std::string After(int minutes)
{
    return "After " + InWords(minutes);
}

std::string Every(int minutes)
{
    return minutes == 0 ? std::string("Never: one picture stays") : "Every " + InWords(minutes);
}

const std::vector<std::string> kMats{ "Nothing: it fills the screen", "A white mat", "A dark mat" };
const std::vector<std::string> kLights{ "Soft", "Medium", "Full" };
const std::vector<std::string> kNights{ "As by day", "Dim", "Screen dark" };
}

void ArtScreens::Wire(const Parts& parts, Gallery& gallery, ArtSettings& settings, HomePhotos& photos,
                      std::function<void()> showNow)
{
    m_Gallery = &gallery;
    m_ArtSettings = &settings;
    m_Photos = &photos;
    m_ShowNow = std::move(showNow);
    m_PicturePart = parts.Find("Setup pictures");
    for (size_t i = 0; i < m_Thumbs.size(); ++i)
    {
        Thumb& thumb = m_Thumbs[i];
        thumb.tile = ObjectOf(parts.Button(std::format("Setup picture {}", i),
                                           [this, i]
                                           {
                                               if (const size_t at = m_FirstPicture + i; at < m_Gallery->Ids().size())
                                               {
                                                   m_ArtSettings->Flip(m_Gallery->Ids()[at]);
                                                   PutTicks();
                                               }
                                           }));
        thumb.art = parts.Get<Deki2D::SpriteComponent>(std::format("Setup picture art {}", i));
        thumb.name = parts.Get<Deki2D::TextComponent>(std::format("Setup picture name {}", i));
        thumb.tick = parts.Get<Deki2D::ShapeComponent>(std::format("Setup picture tick {}", i));
        thumb.check = parts.Find(std::format("Setup picture check {}", i));
    }
}

std::string ArtScreens::Summary() const
{
    return m_ArtSettings->on ? After(m_ArtSettings->afterMinutes) : std::string("Off");
}

void ArtScreens::Shows(SetupView::Kind kind)
{
    DropPictures();
    SetShown(m_PicturePart, kind == SetupView::Kind::Pictures);
    if (kind == SetupView::Kind::Pictures)
    {
        AskPictures();
    }
}

void ArtScreens::Update()
{
    if (m_Screens.Shown().kind == SetupView::Kind::Pictures)
    {
        UpdatePictures();
    }
    if (m_Changes != m_Photos->Changes() && m_Screens.Depth() == m_Depth && m_Screens.Shown().title == m_Title)
    {
        m_Screens.Redraw();
    }
}

void ArtScreens::Follow(const SetupView& view)
{
    m_Changes = m_Photos->Changes();
    m_Depth = m_Screens.Depth();
    m_Title = view.title;
}

void ArtScreens::SetFrom(std::string from, std::string name)
{
    m_ArtSettings->from = std::move(from);
    m_ArtSettings->fromName = std::move(name);
}

void ArtScreens::ShowArt(SetupView& view)
{
    ArtSettings& art = *m_ArtSettings;
    m_Gallery->Look();
    const std::vector<std::string>& ids = m_Gallery->Ids();
    const auto shown =
        static_cast<size_t>(std::ranges::count_if(ids, [&art](const std::string& id) { return art.Shows(id); }));
    const bool fromHome = m_Gallery->FromHome();
    view.title = "Art";
    Follow(view);
    view.warns = shown == 0;
    view.note = [shown]
    {
        return std::string(shown == 0 ? "Pick at least one picture."
                                      : "A picture on the wall while nobody uses the panel. A touch brings it back.");
    };
    if (shown > 0)
    {
        view.actions[0] = { .text = "Show it now", .run = [this] { m_ShowNow(); } };
    }

    using End = SetupRow::End;
    std::vector<SetupLine> lines;
    const auto ticked = [this, &lines](std::string icon, std::string name, bool ArtSettings::* field)
    {
        lines.push_back({ .row = { .icon = std::move(icon),
                                   .name = std::move(name),
                                   .end = End::Tick,
                                   .ticked = m_ArtSettings->*field },
                          .tap = [this, field](RowTap)
                          {
                              m_ArtSettings->*field = !(m_ArtSettings->*field);
                              m_Screens.Redraw();
                          } });
    };
    const auto choice = [this, &lines](std::string icon, std::string name, std::vector<std::string> names, size_t now,
                                       std::function<void(size_t)> picked)
    {
        std::string value = now < names.size() ? names[now] : std::string();
        lines.push_back({ .row = { .icon = std::move(icon), .name = name, .value = std::move(value), .end = End::Open },
                          .tap = [this, name, names = std::move(names), now, picked = std::move(picked)](RowTap)
                          { m_Screens.Choose(name, names, now, picked); } });
    };
    std::vector<std::string> after;
    std::ranges::transform(kArtAfter, std::back_inserter(after), After);
    std::vector<std::string> every;
    std::ranges::transform(kArtEvery, std::back_inserter(every), Every);

    ticked("picture", "Show art when nobody uses the panel", &ArtSettings::on);
    choice("person", "When it starts", std::move(after), PlaceOf(kArtAfter, art.afterMinutes),
           [this](size_t i) { m_ArtSettings->afterMinutes = kArtAfter[i]; });
    lines.push_back(
        { .row = { .icon = "house",
                   .name = "Photos from",
                   .note = fromHome                 ? Counted(m_Photos->Count(), "photo", "photos") + " in Media, " +
                                                          Drawable(m_Photos->Folder())
                           : art.from == kFromPanel ? std::string()
                                                    : std::string("None in Home Assistant yet: the panel's own show"),
                   .value = art.from == kFromPanel ? "The panel" : "Home Assistant",
                   .end = End::Open },
          .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { ShowFrom(v); }); } });
    if (!fromHome)
    {
        lines.push_back({ .row = { .icon = "star",
                                   .name = "Pictures",
                                   .value = std::format("{} of {}", shown, ids.size()),
                                   .end = End::Open },
                          .tap = [this](RowTap)
                          {
                              m_FirstPicture = 0;
                              m_Screens.Push([this](SetupView& v) { ShowPictures(v); });
                          } });
    }
    choice("film", "A new picture", std::move(every), PlaceOf(kArtEvery, art.everyMinutes),
           [this](size_t i) { m_ArtSettings->everyMinutes = kArtEvery[i]; });
    choice("window", "Around the picture", kMats, static_cast<size_t>(art.mat),
           [this](size_t i) { m_ArtSettings->mat = static_cast<ArtSettings::Mat>(i); });
    choice("sun", "Brightness", kLights, static_cast<size_t>(art.light),
           [this](size_t i) { m_ArtSettings->light = static_cast<ArtSettings::Light>(i); });
    choice("moon", "At night, 22:00 to 6:00", kNights, static_cast<size_t>(art.night),
           [this](size_t i) { m_ArtSettings->night = static_cast<ArtSettings::Night>(i); });
    ticked("gauge", "Show the time on it", &ArtSettings::clock);
    if (fromHome)
    {
        m_Screens.LinesOf(view, std::move(lines));
        return;
    }
    lines.push_back({ .row = { .icon = "camera",
                               .name = "Pictures of your own",
                               .note = "PNG files in a folder named pictures on an SD card. Tap to look again.",
                               .value = std::format("{} found", m_Gallery->Own()) },
                      .tap = [this](RowTap) { m_Screens.Redraw(); } });
    lines.push_back({ .row = { .icon = "person",
                               .name = "Photographers",
                               .note = "Who took the photos that come with it",
                               .end = End::Open },
                      .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { ShowPhotographers(v); }); } });
    m_Screens.LinesOf(view, std::move(lines));
}

void ArtScreens::ShowFrom(SetupView& view)
{
    const ArtSettings& art = *m_ArtSettings;
    view.title = "Photos from";
    view.note = [] { return std::string("Add photos in Home Assistant: Media, then My media."); };
    Follow(view);
    m_FromDepth = m_Depth;
    m_Browsing = false;
    using End = SetupRow::End;
    const bool own = art.from.empty();
    const bool folder = !own && art.from != kFromPanel;
    const auto found = [this]
    {
        std::string text = m_Photos->Count() == 0
                               ? std::string("No photos there yet")
                               : Counted(m_Photos->Count(), "photo", "photos") + " in " + Drawable(m_Photos->Folder());
        if (m_Photos->Strange() > 0)
        {
            text += std::format(", {} more not JPG or PNG", m_Photos->Strange());
        }
        return text;
    };
    std::vector<SetupLine> lines;
    lines.push_back({ .row = { .icon = "house",
                               .name = "Home Assistant",
                               .note = own ? found() : std::string("The folder Photos in My media, or My media itself"),
                               .end = End::Tick,
                               .ticked = own },
                      .tap = [this](RowTap)
                      {
                          SetFrom({}, {});
                          m_Screens.Redraw();
                      } });
    lines.push_back(
        { .row = { .icon = "star",
                   .name = "Another folder in Home Assistant",
                   .note = folder ? found() : std::string("Or an album, such as from Google Photos or Immich"),
                   .value = folder ? Drawable(art.fromName) : std::string(),
                   .end = End::Open },
          .tap = [this](RowTap) { m_Screens.Push([this](SetupView& v) { ShowFolders(v, { .title = "Media" }); }); } });
    lines.push_back({ .row = { .icon = "picture",
                               .name = "The panel",
                               .note = "The photos that come with it, and an SD card's",
                               .end = End::Tick,
                               .ticked = art.from == kFromPanel },
                      .tap = [this](RowTap)
                      {
                          SetFrom(std::string(kFromPanel), {});
                          m_Screens.Redraw();
                      } });
    m_Screens.LinesOf(view, std::move(lines));
}

void ArtScreens::ShowFolders(SetupView& view, const MediaItem& folder)
{
    // Its answer makes the screen again: then it is there
    if (m_Photos->Opened() != folder.id || !std::exchange(m_Browsing, true))
    {
        m_Photos->Open(folder.id);
    }
    using State = HomePhotos::Browse;
    const std::vector<MediaItem>& items = m_Photos->Items();
    const auto photos = static_cast<size_t>(std::ranges::count_if(items, &MediaItem::photo));
    const auto folders = static_cast<size_t>(std::ranges::count_if(items, &MediaItem::opens));
    const State state = m_Photos->State();
    view.title = Drawable(folder.title);
    view.warns = state == State::Failed;
    view.note = [state, photos, folders]
    {
        return state == State::Waiting  ? std::string("One moment...")
               : state == State::Failed ? std::string("Home Assistant did not open it.")
               : photos > 0             ? Counted(photos, "photo", "photos") + " here. Those in its folders count too."
               : folders > 0            ? std::string("Open the one with the photos.")
                                        : std::string("Nothing here the panel can show.");
    };
    Follow(view);
    // Not all there is: that would be every camera's too
    if (!folder.id.empty() && state == State::Here && (photos > 0 || folders > 0))
    {
        view.actions[0] = { .text = "Use this one",
                            .run = [this, folder, screens = m_FromDepth]
                            {
                                SetFrom(folder.id, folder.title);
                                m_Screens.PopTo(screens);
                            } };
    }
    std::vector<SetupLine> lines;
    for (const MediaItem& item : items)
    {
        if (item.opens)
        {
            lines.push_back({ .row = { .icon = "star", .name = Drawable(item.title), .end = SetupRow::End::Open },
                              .tap = [this, item](RowTap)
                              { m_Screens.Push([this, item](SetupView& v) { ShowFolders(v, item); }); } });
        }
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void ArtScreens::ShowPhotographers(SetupView& view)
{
    view.title = "Photographers";
    view.note = [] { return std::string("Their photos are on unsplash.com, free for everybody. Thank you!"); };
    std::vector<SetupLine> lines;
    for (const std::string& id : m_Gallery->Ids())
    {
        if (const std::string_view by = Gallery::By(id); !by.empty())
        {
            lines.push_back({ .row = { .name = std::string(by) } });
        }
    }
    m_Screens.LinesOf(view, std::move(lines));
}

void ArtScreens::ShowPictures(SetupView& view)
{
    view.kind = SetupView::Kind::Pictures;
    view.title = "Pictures";
    view.note = [] { return std::string("Tap one to leave it out or take it back in."); };
    if (m_Gallery->Ids().size() > m_Thumbs.size())
    {
        view.actions[0] = { .text = "More",
                            .run = [this]
                            {
                                m_FirstPicture += m_Thumbs.size();
                                if (m_FirstPicture >= m_Gallery->Ids().size())
                                {
                                    m_FirstPicture = 0;
                                }
                                m_Screens.Redraw();
                            } };
    }
}

void ArtScreens::AskPictures()
{
    const std::vector<std::string>& ids = m_Gallery->Ids();
    for (size_t i = 0; i < m_Thumbs.size(); ++i)
    {
        Thumb& thumb = m_Thumbs[i];
        const bool used = m_FirstPicture + i < ids.size();
        SetShown(thumb.tile, used);
        SetShown(ObjectOf(thumb.art), false);
        if (used)
        {
            SetText(thumb.name, "...");
            thumb.ticket = m_Gallery->Ask(ids[m_FirstPicture + i], { .width = kThumbWidth, .height = kThumbHeight });
        }
    }
    PutTicks();
}

void ArtScreens::DropPictures()
{
    for (Thumb& thumb : m_Thumbs)
    {
        if (thumb.ticket != 0)
        {
            m_Gallery->Forget(thumb.ticket);
            thumb.ticket = 0;
        }
        if (thumb.picture.sprite)
        {
            SetShown(ObjectOf(thumb.art), false);
            thumb.art->sprite = static_cast<Deki2D::Sprite*>(nullptr);
            thumb.picture = {};
        }
    }
}

void ArtScreens::UpdatePictures()
{
    for (size_t i = 0; i < m_Thumbs.size(); ++i)
    {
        Thumb& thumb = m_Thumbs[i];
        if (thumb.ticket != 0)
        {
            std::optional<Gallery::Ready> ready = m_Gallery->Take(thumb.ticket);
            if (!ready)
            {
                continue;
            }
            thumb.ticket = 0;
            thumb.picture = *std::move(ready);
            if (!thumb.picture.sprite || !thumb.art)
            {
                const std::string& id = m_Gallery->Ids()[m_FirstPicture + i];
                SetTextFit(thumb.name, Drawable(id.substr(id.find(':') + 1) + " cannot be read"));
                continue;
            }
            thumb.art->SetFrameRect(thumb.picture.x, thumb.picture.y, thumb.picture.width, thumb.picture.height);
            SetShown(ObjectOf(thumb.art), true);
        }
        if (thumb.picture.sprite && thumb.art->sprite.Get() != thumb.picture.sprite.get())
        {
            thumb.art->sprite = thumb.picture.sprite.get();
        }
    }
}

void ArtScreens::PutTicks()
{
    const std::vector<std::string>& ids = m_Gallery->Ids();
    for (size_t i = 0; i < m_Thumbs.size() && m_FirstPicture + i < ids.size(); ++i)
    {
        Thumb& thumb = m_Thumbs[i];
        const bool shown = m_ArtSettings->Shows(ids[m_FirstPicture + i]);
        SetShown(thumb.check, shown);
        if (thumb.tick)
        {
            thumb.tick->color = shown ? kAccent : kTrack;
        }
        if (thumb.art)
        {
            thumb.art->SetTint(shown ? kWhite : Deki::Color(90, 90, 96));
        }
    }
}

}
