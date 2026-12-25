#pragma once

// The helpers the field's source files share (field.cpp, field_save.cpp, field_rom.cpp, field_world.cpp,
// field_place.cpp, field_use.cpp, field_move.cpp); not for other code.
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "sim/distortion_state.h"
#include "sim/field.h"

namespace pt::sim::field_parts {

inline std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

// The player's local id: the first record, before the people's (game-scripts.md, 685).
constexpr std::uint16_t kPlayerId = 255;
// Movement code 0x30: the person follows the player (game-scripts.md, Movement 0x30).
constexpr std::uint16_t kFollowMovement = 0x30;
// 776's stand-in: an index past any event file's people (51 at most in the ROM), and the look the game gives it.
constexpr std::uint16_t kStandInIndex = 0xF1, kStandInLook = 0x2000;
constexpr std::uint64_t kMostCycle = 31;
constexpr std::int64_t kMostMud = 5;  // FieldState::mud before the press that frees
constexpr std::int32_t kBlockTiles = static_cast<std::int32_t>(formats::Block::side);

constexpr unsigned kByteBits = 8;

// Positions are 20.12 fixed point (maps.md): a tile is 16 units, and a block's units count from its centre, half a
// block (256 units) from its corner. A value shifted down by `kTileBits` is in tiles.
constexpr int kFractionBits = 12, kTileBits = 16;
constexpr std::int64_t kOneUnit = std::int64_t{1} << kFractionBits, kTileSize = 16, kHalfBlock = 256;

inline void put(std::vector<std::uint8_t> &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (kByteBits * static_cast<unsigned>(i))));
	}
}

inline std::uint64_t get(std::span<const std::uint8_t> bytes, std::size_t &at, int count) {
	std::uint64_t value = 0;
	for (int i = 0; i < count; ++i) {
		value |= std::uint64_t{bytes[at++]} << (kByteBits * static_cast<unsigned>(i));
	}
	return value;
}

// A climb wall for the facing (field-movement.md, Facing a field move's tile).
inline bool isClimbWall(std::uint8_t behaviour, Facing facing) {
	constexpr std::uint8_t kWallUpDown = 0x4B, kWallSideways = 0x4C;
	return behaviour == (facing == Facing::Up || facing == Facing::Down ? kWallUpDown : kWallSideways);
}

// The height a start or a warp leaves the player at: the ground's nearest height 0. The Distortion World's floating
// floors have no ground in the map, and all its ground is a tile high: so is the player there (distortion-world.md,
// Coordinates).
inline Result<std::int32_t> arrivalHeight(FieldWorld &world, std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto ground = world.height(zone, x, z, 0);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	if (*ground != FieldWorld::noHeight) {
		return static_cast<std::int32_t>(*ground);
	}
	return zone >= distortion::kFirstZone && zone <= distortion::kLastZone ? FieldWorld::kTileUnits : 0;
}

// The facing's step on the grid.
inline std::array<std::int32_t, 2> ahead(Facing facing) {
	switch (facing) {
	case Facing::Up: return {0, -1};
	case Facing::Down: return {0, 1};
	case Facing::Left: return {-1, 0};
	case Facing::Right: return {1, 0};
	}
	return {0, 0};
}

// The player's tile as the game keeps it: a step moves it as the step begins.
std::array<std::int32_t, 2> playerTile(const FieldState &s);

// A person's tile as the game keeps it, the one they walk to while they step (field-movement.md, People who move by
// themselves).
inline std::array<std::int32_t, 2> tileOf(const Person &p) {
	const bool steps = p.motion == Motion::Walk && p.length > 0;
	const auto [dx, dz] = ahead(stepWay(p));
	return {p.x + (steps ? dx : 0), p.z + (steps ? dz : 0)};
}

// Whether a person keeps others off a tile: the one they stand on, and in a step also the one they walk to.
inline bool holdsTile(const Person &p, std::int32_t x, std::int32_t z) {
	return (p.x == x && p.z == z) || tileOf(p) == std::array{x, z};
}

// Movement codes 14-17 stand facing up, down, left and right (script-commands/100-199.md, Command 109).
constexpr std::uint16_t kFaceMovement = 14;

// The state's fields as the rules see them, in `fieldsOf`'s order.
enum FieldAt : std::uint8_t {
	AtZone,
	AtX,
	AtZ,
	AtY,
	AtFacing,
	AtMotion,
	AtFrame,
	AtLength,
	AtFrames,
	AtCycle,
	AtRide,
	AtGear,
	AtSpeed,
	AtSliding,
	AtMud,
	AtBackZone,
	AtBackWarp,
	AtBackX,
	AtBackZ,
	AtBackFacing,
	AtOnBridge,
	AtPassing,
	FieldCount
};

constexpr std::int64_t value(auto e) { return static_cast<std::int64_t>(e); }
constexpr std::int64_t kMostU16 = UINT16_MAX;

// The rules' word for a warp being taken (scripts/field/step.lua, `take`): its index + 1, the zone it leads to << 16,
// and a bit for one taken by a push at the door ahead. 0 for none.
constexpr unsigned kPassingZoneShift = 16, kPassingDoorShift = 32;
constexpr std::int64_t kMostPassing = (std::int64_t{1} << (kPassingDoorShift + 1)) - 1;
constexpr std::int64_t passingOf(const Passage &p) {
	return (p.warp + std::int64_t{1}) | std::int64_t{p.target} << kPassingZoneShift;
}
struct TakenWarp {
	std::uint16_t warp = 0, target = 0;
	bool door = false;
};
constexpr TakenWarp takenWarp(std::int64_t word) {
	return {static_cast<std::uint16_t>((word & kMostU16) - 1), static_cast<std::uint16_t>(word >> kPassingZoneShift & kMostU16),
			(word >> kPassingDoorShift & 1) != 0};
}

// The state and input as the rules see them: named integers with their ranges.
inline std::array<lua::Field, FieldCount> fieldsOf(const FieldState &s) {
	return {{{"zone", s.zone, 0, kMostU16},
			 {"x", s.x, INT32_MIN, INT32_MAX},
			 {"z", s.z, INT32_MIN, INT32_MAX},
			 {"y", s.y, INT32_MIN, INT32_MAX},
			 {"facing", value(s.facing), 0, value(Facing::Right)},
			 {"motion", value(s.motion), 0, value(kLastMotion)},
			 {"frame", s.frame, 0, kMostU16},
			 {"length", s.length, 0, kMostU16},
			 {"frames", static_cast<std::int64_t>(s.frames), 0, INT64_MAX},
			 {"cycle", s.cycle, 0, static_cast<std::int64_t>(kMostCycle)},
			 {"ride", value(s.ride), 0, value(Ride::Surf)},
			 {"gear", s.fastGear ? 1 : 0, 0, 1},
			 {"speed", s.speed, 0, kBikeTopSpeed},
			 {"sliding", s.sliding ? 1 : 0, 0, 1},
			 {"mud", s.mud, 0, kMostMud},
			 {"back_zone", s.returnPoint.zone, 0, UINT32_MAX},
			 {"back_warp", s.returnPoint.warp, 0, UINT32_MAX},
			 {"back_x", s.returnPoint.x, 0, UINT32_MAX},
			 {"back_z", s.returnPoint.z, 0, UINT32_MAX},
			 {"back_facing", s.returnPoint.facing, 0, UINT32_MAX},
			 {"on_bridge", s.onBridge ? 1 : 0, 0, 1},
			 {"passing", s.passage ? passingOf(*s.passage) : 0, 0, kMostPassing}}};
}

// The state with the rules' fields put back into it; the rest is as it was.
inline FieldState stateOf(FieldState s, std::span<const lua::Field> f) {
	s.zone = static_cast<std::uint16_t>(f[AtZone].value);
	s.x = static_cast<std::int32_t>(f[AtX].value);
	s.z = static_cast<std::int32_t>(f[AtZ].value);
	s.y = static_cast<std::int32_t>(f[AtY].value);
	s.facing = static_cast<Facing>(f[AtFacing].value);
	s.motion = static_cast<Motion>(f[AtMotion].value);
	s.frame = static_cast<std::uint16_t>(f[AtFrame].value);
	s.length = static_cast<std::uint16_t>(f[AtLength].value);
	s.frames = static_cast<std::uint64_t>(f[AtFrames].value);
	s.cycle = static_cast<std::uint8_t>(f[AtCycle].value);
	s.ride = static_cast<Ride>(f[AtRide].value);  // in range: the rules' fields are checked against theirs
	s.fastGear = f[AtGear].value == 1;
	s.speed = static_cast<std::uint8_t>(f[AtSpeed].value);
	s.sliding = f[AtSliding].value == 1;
	s.onBridge = f[AtOnBridge].value == 1;
	s.mud = static_cast<std::uint8_t>(f[AtMud].value);
	const auto word = [&](FieldAt at) { return static_cast<std::uint32_t>(f[at].value); };
	s.returnPoint = {word(AtBackZone), word(AtBackWarp), word(AtBackX), word(AtBackZ), word(AtBackFacing)};
	return s;
}

// What 390, 392 or 393 changes of a person's event template.
inline void change(formats::Person &template_, const script::TemplateMove &move) {
	switch (move.what) {
	case script::TemplateMove::What::Tile:
		template_.x = move.x;
		template_.z = move.z;
		break;
	case script::TemplateMove::What::Movement:
		template_.movement = move.movement;
		break;
	case script::TemplateMove::What::Facing:
		template_.facing = move.movement;
		break;
	}
}

// 94's new movement lists, taken to start on the next frame, each by the first person its id names (`namedBy`). A
// list for an id no one has is counted done at once, unless 100 puts up a person of the id in the same frame: it
// waits in `scripts.moves` for `FieldWorld::place` to add them and take it, as the game adds a person at once.
void takeMovements(FieldState &state, script::ScriptState &scripts);
// Plays the trainers' approaches, marking each record whose walk ended as no longer walking, then starts one for
// each record 182 set walking (trainer-sight.md, The approach).
void approachTrainers(FieldState &state, script::ScriptState &scripts);

}  // namespace pt::sim::field_parts
