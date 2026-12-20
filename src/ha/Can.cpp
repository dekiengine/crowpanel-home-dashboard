#include "ha/Can.h"

#include <array>
#include <format>
#include <span>
#include <utility>

namespace Home
{

namespace
{
// cover.CoverEntityFeature
constexpr uint32_t kOpen = 1;
constexpr uint32_t kClose = 2;
constexpr uint32_t kPlace = 4;
constexpr uint32_t kStop = 8;
constexpr uint32_t kOpenTilt = 16;
constexpr uint32_t kCloseTilt = 32;
constexpr uint32_t kStopTilt = 64;
constexpr uint32_t kTilt = 128;

// media_player.MediaPlayerEntityFeature
constexpr uint32_t kPause = 1;
constexpr uint32_t kStopMusic = 4096;

// vacuum.VacuumEntityFeature
constexpr uint32_t kVacuumStop = 8;
constexpr uint32_t kGoHome = 16;

struct Way
{
    uint32_t needs;
    std::string_view service;
    std::string_view data;
};

std::optional<ServiceCall> First(const std::string& id, const Entity& cover, std::span<const Way> ways)
{
    for (const Way& way : ways)
    {
        if (Can(cover, way.needs))
        {
            ServiceCall call = Plain(id, way.service);
            call.data = way.data;
            return call;
        }
    }
    return std::nullopt;
}
}

bool Can(const Entity& e, uint32_t what)
{
    return !e.features || (static_cast<uint32_t>(*e.features) & what) != 0;
}

std::optional<float> OpenOf(const Entity& cover)
{
    const bool onlyTilts = cover.features && !Can(cover, kOpen | kClose | kPlace);
    return cover.position || !onlyTilts ? cover.position : cover.tilt;
}

std::optional<ServiceCall> MoveCover(const std::string& id, const Entity& cover, Move move)
{
    static constexpr std::array<Way, 4> kOpens{ {
        { kOpen, "open_cover", "" },
        { kPlace, "set_cover_position", "\"position\":100" },
        { kOpenTilt, "open_cover_tilt", "" },
        { kTilt, "set_cover_tilt_position", "\"tilt_position\":100" },
    } };
    static constexpr std::array<Way, 4> kCloses{ {
        { kClose, "close_cover", "" },
        { kPlace, "set_cover_position", "\"position\":0" },
        { kCloseTilt, "close_cover_tilt", "" },
        { kTilt, "set_cover_tilt_position", "\"tilt_position\":0" },
    } };
    static constexpr std::array<Way, 2> kStops{ {
        { kStop, "stop_cover", "" },
        { kStopTilt, "stop_cover_tilt", "" },
    } };
    switch (move)
    {
        case Move::Open: return First(id, cover, kOpens);
        case Move::Close: return First(id, cover, kCloses);
        case Move::Stop: return First(id, cover, kStops);
    }
    return std::nullopt;
}

std::optional<ServiceCall> SetCover(const std::string& id, const Entity& cover, int percent)
{
    if (percent <= 0)
    {
        return MoveCover(id, cover, Move::Close);
    }
    const bool moves = Can(cover, kOpen | kClose);
    if (percent >= 100 || (!Can(cover, kPlace) && (moves || !Can(cover, kTilt))))
    {
        return MoveCover(id, cover, Move::Open);
    }
    const bool place = Can(cover, kPlace);
    ServiceCall call = Plain(id, place ? "set_cover_position" : "set_cover_tilt_position");
    call.data = std::format("\"{}\":{}", place ? "position" : "tilt_position", percent);
    return call;
}

namespace
{
ServiceCall With(const std::string& id, std::string_view service, std::string data)
{
    ServiceCall call = Plain(id, service);
    call.data = std::move(data);
    return call;
}
}

ServiceCall SetTilt(const std::string& id, int percent)
{
    return With(id, "set_cover_tilt_position", std::format("\"tilt_position\":{}", percent));
}

ServiceCall SetSpeed(const std::string& id, int percent)
{
    return percent <= 0 ? Plain(id, "turn_off") : With(id, "set_percentage", std::format("\"percentage\":{}", percent));
}

ServiceCall SetVolume(const std::string& id, int percent)
{
    return With(id, "volume_set", std::format("\"volume_level\":{:.2f}", static_cast<float>(percent) / 100.0f));
}

ServiceCall PlayerCall(const std::string& id, const Entity& player, std::string_view command)
{
    const bool stops = command == "media_pause" && !Can(player, kPause) && Can(player, kStopMusic);
    return Plain(id, stops ? "media_stop" : command);
}

bool GoesHome(const Entity& vacuum)
{
    return Can(vacuum, kGoHome) || !Can(vacuum, kVacuumStop);
}

ServiceCall TapVacuum(const std::string& id, const Entity& vacuum)
{
    return Plain(id, vacuum.state != "cleaning" ? "start" : GoesHome(vacuum) ? "return_to_base" : "stop");
}

}
