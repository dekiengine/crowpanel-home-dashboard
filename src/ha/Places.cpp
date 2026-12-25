#include "common/Compact.h"

#include "ha/Places.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <tuple>

namespace Home
{

namespace
{
char Small(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
}

// "Bedroom blind" is in the bedroom, also when nobody said so
bool CalledAfter(std::string_view name, std::string_view room)
{
    return !room.empty() && name.size() > room.size() && name[room.size()] == ' ' &&
           std::ranges::equal(room, name.substr(0, room.size()), {}, Small, Small);
}
}

bool Switches(std::string_view domain)
{
    static constexpr std::array<std::string_view, 5> kDomains{ "switch", "input_boolean", "fan", "humidifier",
                                                               "light" };
    return std::ranges::contains(kDomains, domain);
}

bool Heats(std::string_view domain)
{
    return domain == "climate" || domain == "water_heater";
}

namespace
{
bool Guards(std::string_view domain)
{
    static constexpr std::array<std::string_view, 5> kDomains{ "lock", "alarm_control_panel", "siren", "camera",
                                                               "event" };
    return std::ranges::contains(kDomains, domain);
}

// What keeps the home safe, or what plays, of the whole home: from each room,
// then those of the cards that are in none
std::vector<Spot> OfHome(const HomeSetup& setup, MenuPage::Kind kind)
{
    const bool safe = kind == MenuPage::Kind::Security;
    const auto fits = [safe](std::string_view id)
    { return safe ? Guards(DomainOf(id)) : DomainOf(id) == "media_player"; };
    std::vector<Spot> out;
    const auto add = [&out](const std::string& id, const RoomPlan* plan, int at)
    {
        if (!id.empty() && !std::ranges::contains(out, std::vector{ id }, &Spot::ids))
        {
            out.push_back({ .ids = { id },
                            .room = plan ? plan->name : std::string(),
                            .roomAt = at,
                            .tellsRoom = plan != nullptr });
        }
    };
    for (size_t i = 0; i < setup.rooms.size(); ++i)
    {
        const RoomPlan& plan = setup.rooms[i];
        for (const std::string& id : plan.devices)
        {
            if (fits(id))
            {
                add(id, &plan, static_cast<int>(i));
            }
        }
    }
    // Those Home Assistant has in no area
    for (const std::string& id : setup.loose)
    {
        if (fits(id))
        {
            add(id, nullptr, -1);
        }
    }
    // The cards' own are of their kind already: a doorbell can be a sensor
    const std::vector<const std::string*> cards =
        safe ? std::vector{ &setup.lock, &setup.camera, &setup.doorbell } : std::vector{ &setup.media };
    for (const std::string* id : cards)
    {
        add(*id, nullptr, -1);
    }
    return out;
}
}

namespace
{
// What is alike is side by side in a room: what warms it, its blinds, what
// plays, what is switched, what works by itself, what guards it
size_t RankOf(const Spot& spot)
{
    static constexpr std::array<std::string_view, 16> kOrder{
        "light",         "climate", "water_heater", "cover", "media_player", "fan",  "humidifier",          "switch",
        "input_boolean", "vacuum",  "lawn_mower",   "valve", "camera",       "lock", "alarm_control_panel", "siren",
    };
    return static_cast<size_t>(std::ranges::find(kOrder, DomainOf(spot.ids.front())) - kOrder.begin());
}
}

std::vector<Spot> InRoom(const HomeSetup& setup, int room)
{
    std::vector<Spot> out;
    if (room < 0 || static_cast<size_t>(room) >= setup.rooms.size())
    {
        return out;
    }
    const RoomPlan& plan = setup.rooms[static_cast<size_t>(room)];
    const auto add = [&](const std::string& id, const std::string& name = {})
    {
        if (!id.empty() && !std::ranges::contains(out, std::vector{ id }, &Spot::ids))
        {
            out.push_back({ .ids = { id }, .name = name, .room = plan.name, .roomAt = room });
        }
    };
    if (plan.lights.size() > 1)
    {
        out.push_back({ .ids = plan.lights, .name = "All lights", .room = plan.name, .roomAt = room });
    }
    for (const std::string& id : plan.lights)
    {
        add(id);
    }
    add(plan.climate);
    for (const std::string& id : plan.devices)
    {
        add(id);
    }
    for (const NamedEntity& blind : setup.blinds)
    {
        if (CalledAfter(blind.name, plan.name))
        {
            add(blind.entity);
        }
    }
    std::ranges::stable_sort(out, {}, RankOf);
    // As somebody put them; what is new since, after those
    const auto placeOf = [&plan](const Spot& spot)
    { return std::ranges::find(plan.order, KeyOf(spot)) - plan.order.begin(); };
    std::ranges::stable_sort(out, {}, placeOf);
    for (Spot& spot : out)
    {
        const auto size = plan.sizes.find(KeyOf(spot));
        spot.size = size != plan.sizes.end() ? size->second : TileSize::Small;
    }
    return out;
}

TileSize SizeToStart(const HomeSetup& setup, std::string_view id)
{
    const std::string_view domain = DomainOf(id);
    const bool wide = domain == "media_player" || id == kEnergyToday || id == kClockTile ||
                      (!setup.power.empty() && id == setup.power);
    const bool tall = domain == "todo" || id == kScenesTile;
    return domain == "camera" ? TileSize::Big : wide ? TileSize::Wide : tall ? TileSize::Tall : TileSize::Small;
}

MenuPage HomePage(const HomeSetup& setup, const MenuPage& page)
{
    if (page.kind != MenuPage::Kind::Home || !page.devices.empty())
    {
        return page;
    }
    // Four across and four down: what fits without scrolling
    int left = 16;
    MenuPage out = page;
    const auto add = [&](std::string_view id, TileSize size)
    {
        const int places = size == TileSize::Small ? 1 : size == TileSize::Big ? 4 : 2;
        if (id.empty() || places > left || std::ranges::contains(out.devices, id))
        {
            return;
        }
        left -= places;
        out.devices.emplace_back(id);
        if (size != SizeOn(out, id))
        {
            out.sizes[std::string(id)] = size;
        }
    };
    add(setup.camera, TileSize::Big);
    add(kClockTile, TileSize::Wide);
    add(setup.media, TileSize::Wide);
    add(setup.todo, TileSize::Tall);
    add(setup.scenes.empty() ? std::string_view() : kScenesTile, TileSize::Tall);
    const auto has = [](auto field) { return [field](const RoomPlan& room) { return !(room.*field).empty(); }; };
    if (const auto lit = std::ranges::find_if(setup.rooms, has(&RoomPlan::lights)); lit != setup.rooms.end())
    {
        add(lit->lights.front(), TileSize::Tall);
    }
    if (const auto warm = std::ranges::find_if(setup.rooms, has(&RoomPlan::climate)); warm != setup.rooms.end())
    {
        add(warm->climate, TileSize::Tall);
    }
    // One of each room in turn, so that no room has them all
    for (size_t turn = 0; left > 0 && turn < kMaxRoomLights; ++turn)
    {
        for (const RoomPlan& room : setup.rooms)
        {
            add(turn < room.lights.size() ? room.lights[turn] : std::string(), TileSize::Small);
        }
        if (turn < setup.blinds.size())
        {
            add(setup.blinds[turn].entity, TileSize::Small);
        }
    }
    return out;
}

HomeSetup FirstSetup(const HomeList& home, const std::string& server, const std::string& token)
{
    HomeSetup setup = Suggest(home);
    setup.server = server;
    setup.token = token;
    return setup;
}

std::vector<std::string> DevicesOn(const HomeSetup& setup, const MenuPage& page)
{
    return page.IsBoard()                       ? HomePage(setup, page).devices
           : page.kind == MenuPage::Kind::Rooms ? std::vector<std::string>()
                                                : Arranged(setup, page).devices;
}

namespace
{
// Of the menu, as somebody's own; nothing for the rooms
MenuPage* OwnPage(HomeSetup& setup, size_t at)
{
    if (at >= setup.menu.size() || setup.menu[at].kind == MenuPage::Kind::Rooms)
    {
        return nullptr;
    }
    MenuPage& page = setup.menu[at];
    page = page.IsBoard() ? HomePage(setup, page) : Arranged(setup, page);
    return &page;
}
}

void PutOn(HomeSetup& setup, size_t at, std::string_view id)
{
    MenuPage* page = OwnPage(setup, at);
    if (!page || page->devices.size() >= kMaxPageDevices || std::ranges::contains(page->devices, id))
    {
        return;
    }
    page->devices.emplace_back(id);
    if (const TileSize size = SizeToStart(setup, id); size != SizeOn(*page, id))
    {
        page->sizes[std::string(id)] = size;
    }
}

void TakeOff(HomeSetup& setup, size_t at, std::string_view id)
{
    if (MenuPage* page = OwnPage(setup, at))
    {
        std::erase(page->devices, id);
        page->sizes.erase(std::string(id));
    }
}

std::string_view KeyOf(const Spot& spot)
{
    return spot.ids.size() > 1 ? kAllLights : std::string_view(spot.ids.front());
}

std::vector<Spot> OfKind(const HomeSetup& setup, MenuPage::Kind kind, std::span<const int> rooms)
{
    using Kind = MenuPage::Kind;
    if (kind == Kind::Security || kind == Kind::Media)
    {
        return OfHome(setup, kind);
    }
    std::vector<Spot> out;
    if (kind == Kind::Blinds)
    {
        for (const NamedEntity& blind : setup.blinds)
        {
            out.push_back({ .ids = { blind.entity }, .name = blind.name });
        }
        // A garage door or gate that is in no room
        for (const std::string& id : setup.loose)
        {
            if (DomainOf(id) == "cover")
            {
                out.push_back({ .ids = { id } });
            }
        }
        return out;
    }
    for (const int room : rooms)
    {
        const RoomPlan& plan = setup.rooms[static_cast<size_t>(room)];
        const auto add = [&](const std::string& id)
        { out.push_back({ .ids = { id }, .room = plan.name, .roomAt = room, .tellsRoom = true }); };
        if (kind == Kind::Lights)
        {
            std::ranges::for_each(plan.lights, add);
        }
        if (kind == Kind::Heating && !plan.climate.empty())
        {
            add(plan.climate);
        }
        for (const std::string& id : plan.devices)
        {
            const std::string_view domain = DomainOf(id);
            if ((kind == Kind::Heating && Heats(domain)) || (kind == Kind::Plugs && Switches(domain)))
            {
                add(id);
            }
        }
    }
    // Those Home Assistant has in no area: they say no room
    for (const std::string& id : setup.loose)
    {
        const std::string_view domain = DomainOf(id);
        if ((kind == Kind::Lights && domain == "light") || (kind == Kind::Heating && Heats(domain)) ||
            (kind == Kind::Plugs && Switches(domain) && domain != "light"))
        {
            out.push_back({ .ids = { id } });
        }
    }
    return out;
}

bool HasIn(const HomeSetup& setup, MenuPage::Kind kind, std::span<const int> rooms)
{
    return std::ranges::any_of(OfKind(setup, kind, rooms), [](const Spot& spot) { return spot.roomAt >= 0; });
}

std::vector<Spot> OnPage(const MenuPage& page)
{
    std::vector<Spot> out;
    for (const std::string& id : page.devices)
    {
        out.push_back({ .ids = { id }, .size = SizeOn(page, id) });
    }
    return out;
}

std::string PageWith(const HomeSetup& setup, std::span<const MenuPage> menu, std::string_view id)
{
    using Kind = MenuPage::Kind;
    std::vector<int> rooms(setup.rooms.size());
    std::iota(rooms.begin(), rooms.end(), 0);
    for (const MenuPage& page : menu)
    {
        if (page.kind == Kind::Rooms)
        {
            continue;
        }
        const std::vector<Spot> spots =
            page.IsBoard() ? OnPage(HomePage(setup, page)) : OfKind(setup, page.kind, rooms);
        if (std::ranges::any_of(spots, [id](const Spot& spot) { return std::ranges::contains(spot.ids, id); }))
        {
            return Dressed(page).name;
        }
    }
    return {};
}

MenuPage Arranged(const HomeSetup& setup, const MenuPage& page)
{
    std::vector<int> rooms(setup.rooms.size());
    for (size_t i = 0; i < rooms.size(); ++i)
    {
        rooms[i] = static_cast<int>(i);
    }
    const MenuPage shown = Dressed(page);
    MenuPage out{ .kind = MenuPage::Kind::Own, .name = shown.name, .icon = shown.icon };
    out.of = page.kind;
    for (const Spot& spot : OfKind(setup, page.kind, rooms))
    {
        const std::string& id = spot.ids.front();
        if (out.devices.size() < kMaxPageDevices && !std::ranges::contains(out.devices, id))
        {
            out.devices.push_back(id);
        }
    }
    return out;
}

void JoinPages(const HomeSetup& before, HomeSetup& after)
{
    const auto idsOf = [](const HomeSetup& setup, MenuPage::Kind kind)
    {
        MenuPage page;
        page.kind = kind;
        return Arranged(setup, page).devices;
    };
    for (MenuPage& page : after.menu)
    {
        if (page.kind != MenuPage::Kind::Own || page.of == MenuPage::Kind::Own)
        {
            continue;
        }
        const std::vector<std::string> had = idsOf(before, page.of);
        for (const std::string& id : idsOf(after, page.of))
        {
            if (!std::ranges::contains(had, id) && !std::ranges::contains(page.devices, id) &&
                page.devices.size() < kMaxPageDevices)
            {
                page.devices.push_back(id);
            }
        }
    }
}

bool SameTop(const HomeSetup& a, const HomeSetup& b)
{
    const auto of = [](const HomeSetup& s)
    { return std::tie(s.server, s.token, s.weather, s.vacuum, s.lock, s.power, s.grid, s.solar, s.returned); };
    return of(a) == of(b);
}

int CountOf(const HomeSetup& setup, MenuPage::Kind kind)
{
    using Kind = MenuPage::Kind;
    if (kind == Kind::Home || kind == Kind::Rooms || kind == Kind::Own)
    {
        return 1;
    }
    std::vector<int> all(setup.rooms.size());
    for (size_t i = 0; i < all.size(); ++i)
    {
        all[i] = static_cast<int>(i);
    }
    return static_cast<int>(OfKind(setup, kind, all).size());
}

bool HasKind(const HomeSetup& setup, MenuPage::Kind kind)
{
    return CountOf(setup, kind) > 0;
}

size_t PlaceAt(std::span<const Cell> cells, size_t held, int row, int column)
{
    size_t after = 0;
    for (size_t i = 0; i < cells.size(); ++i)
    {
        const Cell& cell = cells[i];
        if (row >= cell.row && row < cell.row + cell.tall && column >= cell.column && column < cell.column + cell.wide)
        {
            return i;
        }
        // In a hole, or past the last: behind what is before it
        if (i != held && (cell.row < row || (cell.row == row && cell.column < column)))
        {
            after = i < held ? i + 1 : i;
        }
    }
    return std::min(after, cells.empty() ? 0 : cells.size() - 1);
}

TileSize Pulled(TileSize from, int wide, int tall)
{
    using enum TileSize;
    const bool isWide = from == Wide || from == Big;
    const bool isTall = from == Tall || from == Big;
    const bool goesWide = wide > 0 || (wide == 0 && isWide);
    const bool goesTall = tall > 0 || (tall == 0 && isTall);
    return goesWide ? (goesTall ? Big : Wide) : (goesTall ? Tall : Small);
}

namespace
{
// A large tile starts on every other row only, which would leave a row empty
// under those before it. They go in two rows then, and it stands beside them.
// `row`: theirs; `room`: how many columns they have for that. Whether they fit.
bool Stack(std::vector<Cell>& cells, int row, int room)
{
    std::vector<Cell> moved = cells;
    int at = row;
    int column = 0;
    for (Cell& cell : moved)
    {
        if (cell.row != row)
        {
            continue;
        }
        if (column + cell.wide > room)
        {
            ++at;
            column = 0;
        }
        if (at > row + 1 || column + cell.wide > room)
        {
            return false;
        }
        cell.row = at;
        cell.column = column;
        column += cell.wide;
    }
    cells = std::move(moved);
    return true;
}
}

std::vector<Cell> Pack(std::span<const TileSize> sizes, int across)
{
    std::vector<Cell> out;
    // A row of bits for each row, one for each column taken
    std::vector<uint32_t> taken;
    for (const TileSize size : sizes)
    {
        const bool big = size == TileSize::Big;
        Cell cell{ .wide = std::min(big || size == TileSize::Wide ? 2 : 1, across),
                   .tall = big || size == TileSize::Tall ? 2 : 1 };
        const uint32_t bits = (1u << cell.wide) - 1;
        const auto free = [&](int row, int column)
        {
            if (cell.tall == 2 && row % 2 != 0)
            {
                return false;
            }
            for (int r = row; r < row + cell.tall; ++r)
            {
                if (static_cast<size_t>(r) < taken.size() && (taken[static_cast<size_t>(r)] & (bits << column)) != 0)
                {
                    return false;
                }
            }
            return true;
        };
        while (!free(cell.row, cell.column))
        {
            if (++cell.column + cell.wide > across)
            {
                cell.column = 0;
                ++cell.row;
            }
        }
        const int over = cell.row - 2;
        if (cell.tall == 2 && over >= 0 && taken.size() == static_cast<size_t>(over) + 1 &&
            Stack(out, over, across - cell.wide))
        {
            cell.row = over;
            cell.column = across - cell.wide;
            taken.back() = 0;
            taken.push_back(0);
            for (const Cell& one : out)
            {
                if (one.row >= over)
                {
                    taken[static_cast<size_t>(one.row)] |= ((1u << one.wide) - 1) << one.column;
                }
            }
        }
        taken.resize(std::max(taken.size(), static_cast<size_t>(cell.row + cell.tall)));
        for (int r = cell.row; r < cell.row + cell.tall; ++r)
        {
            taken[static_cast<size_t>(r)] |= bits << cell.column;
        }
        out.push_back(cell);
    }
    return out;
}

}
