#include "sim/distortion.h"

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

namespace pt::sim::distortion {
namespace {

using formats::tornworld::Face;
using formats::tornworld::kNoFace;

constexpr std::uint16_t kBlocked = 0x8000;

// The next tile's change by plane, for up, down, left and right.
constexpr std::array<Tile, 4> kFloorWays{{{0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}}};
constexpr std::array<Tile, 4> kWallAWays{{{0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
constexpr std::array<Tile, 4> kWallBWays{{{0, 1, 0}, {0, -1, 0}, {0, 0, -1}, {0, 0, 1}}};
constexpr std::array<Tile, 4> kCeilingWays{{{0, 0, 1}, {0, 0, -1}, {-1, 0, 0}, {1, 0, 0}}};

const std::array<Tile, 4> &waysOf(Plane plane) {
	switch (plane) {
	case Plane::WallA:
		return kWallAWays;
	case Plane::WallB:
		return kWallBWays;
	case Plane::Ceiling:
		return kCeilingWays;
	case Plane::Normal:
	case Plane::Floor:
		break;
	}
	return kFloorWays;
}

Tile plus(Tile a, Tile b) {
	return {static_cast<std::int16_t>(a.x + b.x), static_cast<std::int16_t>(a.y + b.y),
			static_cast<std::int16_t>(a.z + b.z)};
}

bool inside(std::int32_t v, std::int16_t from, std::int16_t size) { return v >= from && v <= from + size; }

bool open(std::optional<std::uint16_t> word) { return word && (*word & kBlocked) == 0; }

}  // namespace

Tile next(Plane plane, Tile at, Facing way) {
	return plus(at, waysOf(plane)[static_cast<std::size_t>(way)]);
}

Plane planeOf(Face face) {
	return static_cast<Plane>(static_cast<std::uint8_t>(face) + kFirstRegionPlane);
}

std::optional<std::uint16_t> cell(const Zone &zone, std::size_t index, Tile at) {
	if (index >= zone.data.regions.size() || index >= zone.grids.size()) {
		return std::nullopt;
	}
	const formats::tornworld::Region &g = zone.data.regions[index];
	if (!inside(at.x, g.from.x, g.size.x) || !inside(at.y, g.from.y, g.size.y) || !inside(at.z, g.from.z, g.size.z)) {
		return std::nullopt;
	}
	std::int32_t u = 0;
	switch (g.face) {
	case Face::Floor:
		u = at.x - g.from.x;
		break;
	case Face::WallA:
		u = g.size.y - (at.y - g.from.y);
		break;
	case Face::WallB:
		u = at.y - g.from.y;
		break;
	case Face::Ceiling:
		u = g.size.x - (at.x - g.from.x);
		break;
	}
	const std::int32_t v = at.z - g.from.z;
	if (u < 0 || v < 0 || u >= g.width || v >= g.height) {
		return std::nullopt;
	}
	return zone.grids[index][static_cast<std::size_t>(u + static_cast<std::int32_t>(formats::tornworld::kGridSide) * v)];
}

std::optional<std::uint8_t> regionFor(const Zone &zone, const State &state, Tile at) {
	if (!state.region) {
		return std::nullopt;
	}
	if (open(cell(zone, *state.region, at))) {
		return state.region;
	}
	const Face face = zone.data.regions.at(*state.region).face;
	for (std::size_t k = 0; k < zone.data.regions.size(); ++k) {
		if (k != *state.region && zone.data.regions[k].face == face && open(cell(zone, k, at))) {
			return static_cast<std::uint8_t>(k);
		}
	}
	return std::nullopt;
}

std::optional<std::uint8_t> regionAt(const Zone &zone, Tile at) {
	for (std::size_t k = 0; k < zone.data.regions.size(); ++k) {
		if (open(cell(zone, k, at))) {
			return static_cast<std::uint8_t>(k);
		}
	}
	return std::nullopt;
}

Tile tileOf(const Zone &zone, const FieldState &field) {
	return {static_cast<std::int16_t>(field.x + zone.origin.x),
			static_cast<std::int16_t>(field.y / FieldWorld::kTileUnits + zone.origin.y),
			static_cast<std::int16_t>(field.z + zone.origin.z)};
}

namespace {

constexpr std::uint16_t kBehaviour = 0xFF;

// The way a hop tile carries the player, none for another tile.
std::optional<Facing> hopOf(std::uint16_t word) {
	switch (word & kBehaviour) {
	case kHopUp:
		return Facing::Up;
	case kHopDown:
		return Facing::Down;
	case kHopLeft:
		return Facing::Left;
	case kHopRight:
		return Facing::Right;
	default:
		return std::nullopt;
	}
}

void begin(FieldState &field, Motion motion, std::uint16_t frames) {
	field.motion = motion;
	field.frame = 0;
	field.length = frames;
}

void place(const Zone &zone, FieldState &field, Tile at) {
	field.x = at.x - zone.origin.x;
	field.z = at.z - zone.origin.z;
	field.y = (at.y - zone.origin.y) * FieldWorld::kTileUnits;
}

}  // namespace

void move(const Zone &zone, FieldState &field, State &state) {
	if (field.motion != Motion::Stand) {
		if (++field.frame < field.length) {
			return;
		}
		const std::int16_t tiles = field.motion == Motion::Walk || field.motion == Motion::Run ? 1
								   : field.motion == Motion::Leap								 ? kHopTiles
																								 : 0;
		begin(field, Motion::Stand, 0);
		Tile at = tileOf(zone, field);
		for (std::int16_t k = 0; k < tiles; ++k) {
			at = next(state.plane, at, field.facing);
		}
		if (tiles != 0) {
			// The normal map has no region (distortion-world.md, State): a hop there (575's op 0) keeps none.
			if (state.plane != Plane::Normal) {
				state.region = regionFor(zone, state, at).value_or(state.region.value_or(0));
			}
			place(zone, field, at);
		}
	}
}

void walk(const Zone &zone, FieldState &field, State &state, const FieldInput &input, bool runningShoes) {
	++field.frames;
	if (field.motion != Motion::Stand) {
		move(zone, field, state);
		return;
	}
	if (field.frames % 2 == 1) {
		return;
	}
	const std::optional<Facing> way = wayOf(input);
	if (!way) {
		return;
	}
	if (*way != field.facing) {
		field.facing = *way;
		begin(field, Motion::Turn, kTurnFrames);
		return;
	}
	const Tile target = next(state.plane, tileOf(zone, field), *way);
	const std::optional<std::uint8_t> r = regionFor(zone, state, target);
	if (!r) {
		begin(field, Motion::Bump, kBumpFrames);
		return;
	}
	if (hopOf(cell(zone, *r, target).value_or(0)) == *way) {
		begin(field, Motion::Leap, kHopFrames);
	} else if (input.run && runningShoes) {
		begin(field, Motion::Run, kRunFrames);
	} else {
		begin(field, Motion::Walk, kWalkFrames);
	}
}

bool floorsShown(const Zone &zone, const State &state, std::uint32_t group) {
	return ((zone.data.shownFloors ^ state.changedFloors) >> group & 1) != 0;
}

void showFloors(const Zone &zone, State &state, script::ScriptState &scripts, std::uint32_t group, bool shown) {
	if (floorsShown(zone, state, group) != shown) {
		state.changedFloors ^= 1u << group;
		scripts.sounds.push_back(kFloorSound);
	}
}

void pressFloors(const Zone &zone, const FieldState &field, State &state, script::ScriptState &scripts, Facing way) {
	const Tile at = tileOf(zone, field);
	const auto within = [](std::int16_t v, std::int16_t from, std::int16_t size) { return v >= from && v <= from + size; };
	for (const formats::tornworld::FloorArea &area : zone.data.floorAreas) {
		if (area.key == static_cast<std::int16_t>(way) && within(at.x, area.from.x, area.size.x) &&
			within(at.y, area.from.y, area.size.y) && within(at.z, area.from.z, area.size.z)) {
			showFloors(zone, state, scripts, area.group, area.shows);
		}
	}
}

bool press(const Zone &zone, const FieldState &field, State &state, Facing way) {
	if (busy(state)) {
		return true;
	}
	const Tile at = tileOf(zone, field);
	const auto &list = zone.data.transitions;
	const auto t = std::ranges::find_if(list, [&](const formats::tornworld::Transition &r) {
		return r.at == at && r.key == static_cast<std::int16_t>(way);
	});
	if (t == list.end()) {
		return false;
	}
	state.turn = Turn{static_cast<std::uint8_t>(t - list.begin()), 0};
	return true;
}

}  // namespace pt::sim::distortion
