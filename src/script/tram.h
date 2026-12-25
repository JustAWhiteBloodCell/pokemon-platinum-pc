#pragma once

#include <cstdint>
#include <optional>

#include "script/state.h"

// The Great Marsh tram's ride of command 527 (script-commands/500-599.md, Command 527): where the tram is, and what a
// ride does frame by frame. Heights and places along z are the game's, 16 units a tile, in 20.12 fixed point.
namespace pt::script {

inline constexpr std::uint32_t kTramModel = 0x1DB;  // of build_model.narc
inline constexpr std::uint16_t kFirstTramZone = 504, kLastTramZone = 509;
inline constexpr std::int32_t kTramX = 1056 << 12, kTramY = 16 << 12;
// The tram's z at a stop.
[[nodiscard]] std::int32_t tramStopZ(std::uint8_t stop);
// The tram's z now by its own frames: its stop, or its place on a ride alone. While it carries the player it is
// kTramBehind south of them instead.
[[nodiscard]] bool tramCarries(const std::optional<TramRide> &ride);
[[nodiscard]] std::int32_t tramZ(std::uint8_t stop, const std::optional<TramRide> &ride);
inline constexpr std::int32_t kTramBehind = 8 << 12;  // south of the player aboard

// The frames from 527 to the script's going on.
[[nodiscard]] std::uint16_t tramRideFrames(const TramRide &ride);

// A frame of the ride asked for, before the scripts run: its sounds, the player's steps aboard, and its end, on which
// 527's script goes on.
void stepTram(ScriptState &state);

}  // namespace pt::script
