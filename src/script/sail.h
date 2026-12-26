#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "script/state.h"

// Command 573's trips by ship and boat (script-commands/500-599.md, Command 573): what a trip does frame by frame. A
// prop leaves with the camera behind it (kinds 2 and 3), a scene at sea has the screen, then the zone changes and the
// script goes on. Places are the game's, 16 units a tile, in 20.12 fixed point.
namespace pt::script {

// The prop a trip moves: its model, and where 573 finds it, in tiles from the player's.
struct SailProp {
	std::uint8_t kind = 0;
	std::uint32_t model = 0;
	std::array<std::int32_t, 2> x{}, z{};
};
inline constexpr std::array<SailProp, 2> kSailProps{{{2, 0x21A, {-2, 4}, {2, 5}}, {3, 0x22, {1, 3}, {-2, 2}}}};
[[nodiscard]] const SailProp *sailProp(std::uint8_t kind);  // none for a kind that moves none

// How far the prop has gone, and how far the camera from the player, x, y and z.
[[nodiscard]] std::array<std::int32_t, 3> sailShift(const Sail &sail);
[[nodiscard]] std::array<std::int32_t, 3> sailCamera(const Sail &sail);

// The pose of Canalave City's bridge as it opens for the ship, from 0; none before, when it is down.
[[nodiscard]] std::optional<std::uint16_t> sailBridge(const Sail &sail);
// The frames the scene at sea has been up; none before and after it.
[[nodiscard]] std::optional<std::uint16_t> sailSea(const Sail &sail);
// Whether the player is in the new zone.
[[nodiscard]] bool sailArrived(const Sail &sail);

// The frames from 573 to the script's going on.
[[nodiscard]] std::uint16_t sailFrames(std::uint8_t kind);

// A frame of the trip asked for, before the scripts run: its sounds and fades, the warp, and its end, on which 573's
// script goes on.
void stepSail(ScriptState &state);

}  // namespace pt::script
