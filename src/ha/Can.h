#pragma once

// What a device can be asked. Home Assistant says it with a number, a bit for
// each thing; asked for what it can't do, it only writes an error in its log.

#include "ha/Entity.h"
#include "ha/Messages.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

// One that does not say is taken to do all that its kind can.
bool Can(const Entity& e, uint32_t what);

// How far open a cover is, 0 to 100. Of one that only tilts, how far its slats
// are; nothing when it does not know.
std::optional<float> OpenOf(const Entity& cover);

enum class Move
{
    Open,
    Close,
    Stop,
};
// With what it has: its motor, its place, or its slats. Nothing when it can't.
std::optional<ServiceCall> MoveCover(const std::string& id, const Entity& cover, Move move);
// `percent` 0 closed to 100 open. One that can't stop halfway is opened.
std::optional<ServiceCall> SetCover(const std::string& id, const Entity& cover, int percent);

// Its slats, the same way.
ServiceCall SetTilt(const std::string& id, int percent);
// A fan's, 0 to 100
ServiceCall SetSpeed(const std::string& id, int percent);
// A player's, 0 to 100
ServiceCall SetVolume(const std::string& id, int percent);

// Of a cover, a fan, a vacuum and a player
inline constexpr uint32_t kCanPlace = 4;
inline constexpr uint32_t kCanTilt = 128;
inline constexpr uint32_t kCanSetSpeed = 1;
inline constexpr uint32_t kCanRest = 4;
inline constexpr uint32_t kCanSetVolume = 4;
inline constexpr uint32_t kCanGoBack = 16;
inline constexpr uint32_t kCanSkip = 32;
// A player that shows what it can play (media_player/browse_media), and one
// that can be told what to play (play_media): both make a list to pick from
inline constexpr uint32_t kCanBrowse = 131072;
inline constexpr uint32_t kCanPlayMedia = 512;
// A to-do list that takes new items
inline constexpr uint32_t kCanAddItems = 1;
// And one that lets go of them
inline constexpr uint32_t kCanRemoveItems = 2;
// A water heater's own switch
inline constexpr uint32_t kCanWaterOnOff = 8;
// Pause, stop or play: any of them
inline constexpr uint32_t kCanPlayMusic = 1 | 4096 | 16384;
// `command`: "media_play", "media_pause"... A radio that can't pause is stopped.
ServiceCall PlayerCall(const std::string& id, const Entity& player, std::string_view command);

// What to ask a vacuum that cleans: home, or to stop where it is.
bool GoesHome(const Entity& vacuum);
ServiceCall TapVacuum(const std::string& id, const Entity& vacuum);

}
