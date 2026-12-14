#pragma once

// The Sunyshore Gym's walkways as the field reads them from the ROM (field-movement.md, Walkways).

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "rom/rom.h"
#include "script/state.h"

namespace pt::sim {

using rom::Result;

// The Sunyshore Gym's walkways (field-movement.md, Walkways): overlay 8's tables, by room (script::Walkways::room).
// kWalkwayProps and kWalkwayRects hold a pointer per room, to its props (u32 model, then bytes x, y, z and flags) and
// to its rectangles (bytes x0, z0, width, depth); kWalkwayLists holds per room a u32 count and a pointer per rotation
// to that many bytes, the rectangles that block at that rotation. The rooms' prop counts are the code's.
inline constexpr std::uint32_t kWalkwayOverlay = 8;
inline constexpr std::uint32_t kWalkwayProps = 0x2DE0, kWalkwayRects = 0x2DEC, kWalkwayLists = 0x4DE0;
inline constexpr std::array<std::size_t, script::kWalkwayRooms> kWalkwayPropCounts{3, 6, 13};
inline constexpr std::size_t kWalkwayPropSize = 8, kWalkwayRectSize = 4;
inline constexpr std::size_t kWalkwayListSize = 4 + 4 * std::size_t{script::kRotations};
struct WalkwayProp {
	std::uint32_t model = 0;
	std::uint8_t x = 0, y = 0, z = 0, flags = 0;
	bool operator==(const WalkwayProp &) const = default;
};
struct WalkwayRect {
	std::uint8_t x = 0, z = 0, width = 0, depth = 0;
	bool operator==(const WalkwayRect &) const = default;
};
struct WalkwayRoom {
	std::vector<WalkwayProp> props;
	std::vector<WalkwayRect> rects;
	std::array<std::vector<std::uint8_t>, script::kRotations> blocking;  // indices into `rects`, by rotation
	bool operator==(const WalkwayRoom &) const = default;
};
using WalkwayRooms = std::array<WalkwayRoom, script::kWalkwayRooms>;
// The tables from overlay 8's bytes, loaded at `base`; pointers outside them, and indices past the rectangles a room's
// pointers leave room for, are errors.
[[nodiscard]] Result<WalkwayRooms> parseWalkways(std::span<const std::uint8_t> code, std::uint32_t base);
[[nodiscard]] Result<WalkwayRooms> readWalkways(const rom::Image &image);
// The walkways' input to the field rules: room * kRotations + rotation, or `kNoWalkways`.
inline constexpr std::int64_t kNoWalkways = -1;
[[nodiscard]] std::int64_t walkwaysInput(const script::ScriptState &scripts);

}  // namespace pt::sim
