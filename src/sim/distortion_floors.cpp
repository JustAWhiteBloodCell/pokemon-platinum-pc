#include <algorithm>
#include <ranges>
#include <span>

#include "sim/distortion.h"

// The Distortion World's floating floors and lifts as they are drawn (docs/re/distortion-world.md, Floating floors).
namespace pt::sim::distortion {
namespace {

constexpr std::int32_t kUnits = 16;  // a tile's
constexpr std::uint16_t kFirstPlant = 22, kLastPlant = 23;  // the trees and rocks, which do not bob

// From a tile's middle to where a kind's model stands, in units.
struct Offset {
	std::uint16_t first = 0, last = 0;  // kinds
	std::array<std::int32_t, 3> by{};
};
constexpr std::array<Offset, 5> kOffsets{{
	{8, 8, {-8, -25, 2}}, {16, 16, {-8, -25, 2}}, {18, 18, {-8, -25, 10}}, {20, 23, {0, -32, -6}}, {24, 24, {0, -14, 8}}}};
constexpr std::array<std::int32_t, 3> kOffset{0, -25, -6};  // the others'

// The models that stand alone: the way in and out, and a waterfall. 582's is there once the story has come so far.
struct Single {
	std::uint16_t zone = 0, kind = 0;
	Tile at;
	std::uint16_t from = 0;  // the least value of the story's variable
};
constexpr std::uint16_t kWayOut = 24, kWaterfall = 21;
constexpr std::array<Single, 4> kSingles{{{573, kWayOut, {55, 289, 39}},
										  {579, kWaterfall, {106, 153, 78}},
										  {582, kWayOut, {15, 1, 12}, 14},
										  {583, kWayOut, {116, 65, 74}}}};
constexpr std::uint16_t kStoryVariable = 0x4055;

// The lift that is not drawn until its scene has set the flag; it carries the player without it.
constexpr std::uint16_t kLateLiftZone = 580, kLateLift = 1, kLateLiftFlag = 0x977;

// The zones whose floors are put up with a zone's: the zone below it on the way down.
struct Below {
	std::uint16_t zone = 0, below = 0;
};
constexpr std::array<Below, 7> kBelow{
	{{573, 574}, {574, 575}, {575, 576}, {576, 577}, {577, 579}, {579, 580}, {580, 581}}};

bool bobs(std::uint16_t kind) {
	return kind < kFirstPlant || kind > kLastPlant;
}

std::array<std::int32_t, 3> placeOf(const Zone &zone, Tile at, std::uint16_t kind) {
	const auto offset = std::ranges::find_if(kOffsets, [&](const Offset &o) { return kind >= o.first && kind <= o.last; });
	const auto &by = offset == kOffsets.end() ? kOffset : offset->by;
	const auto middle = [](std::int32_t tile, std::int32_t origin) { return (tile - origin) * kUnits + kUnits / 2; };
	return {middle(at.x, zone.origin.x) + by[0], middle(at.y, zone.origin.y) + by[1], middle(at.z, zone.origin.z) + by[2]};
}

// How far the sequence being played has moved a platform from its place in the list, in units: each sequence of the ROM
// brings it back.
std::array<std::int32_t, 3> movedBy(const Tables &tables, const State &state, std::uint16_t platform) {
	std::array<std::int32_t, 3> moved{};
	if (!state.sequence || state.sequence->sequence >= tables.sequences.size()) {
		return moved;
	}
	const Running &running = *state.sequence;
	const std::vector<Op> &ops = tables.sequences[running.sequence];
	for (std::size_t k = 0; k <= running.op && k < ops.size(); ++k) {
		const Op &op = ops[k];
		if (op.number != kPlatformOp || op.object != platform) {
			continue;
		}
		const auto part = platformMoved(op, k < running.op ? kPlatformDone : running.routine, running.counter);
		for (std::size_t axis = 0; axis < moved.size(); ++axis) {
			moved[axis] += part[axis] / (FieldWorld::kTileUnits / kUnits);
		}
	}
	return moved;
}

std::uint32_t bobbing(const Tables &tables, std::uint16_t number) {
	const auto zone = tables.zones.find(number);
	return zone == tables.zones.end()
			   ? 0
			   : static_cast<std::uint32_t>(std::ranges::count_if(zone->second.data.floors, bobs, &formats::tornworld::Floor::kind));
}

}  // namespace

std::vector<Floating> floating(const Tables &tables, std::uint16_t number, const FieldState &field,
							   const script::ScriptState &scripts) {
	std::vector<Floating> out;
	const auto found = tables.zones.find(number);
	if (found == tables.zones.end()) {
		return out;
	}
	const Zone &zone = found->second;
	const State &state = field.distortionField;
	const Tile player = tileOf(zone, field);
	for (const formats::tornworld::Floor &floor : zone.data.floors) {
		out.push_back({floor.kind, placeOf(zone, floor.at, floor.kind), bobs(floor.kind), floor.at == player,
					   floorsShown(zone, state, floor.group)});
	}
	const auto lifts = tables.lifts.find(number);
	const std::span<const Lift> placedHere = lifts == tables.lifts.end() ? std::span<const Lift>{} : lifts->second;
	for (const Lift &lift : placedHere) {
		const bool late = number == kLateLiftZone && lift.id == kLateLift;
		const bool hidden = late && !script::flag(scripts, kLateLiftFlag).value_or(false);
		Floating drawn{static_cast<std::uint16_t>(lift.link), placeOf(zone, lift.at, static_cast<std::uint16_t>(lift.link)),
					   false, false, placed(lift, state) && !hidden, false, late};
		if (lift.kind == LiftKind::Platform) {
			const auto moved = movedBy(tables, state, lift.id);
			for (std::size_t axis = 0; axis < moved.size(); ++axis) {
				drawn.at[axis] += moved[axis];
			}
		} else if (state.ride && lift.at.x == player.x && lift.at.z == player.z) {
			// The ride's lift in either zone: as far from its tile as the player is.
			const std::int32_t up = field.y - (lift.at.y - zone.origin.y) * FieldWorld::kTileUnits;
			drawn.at[1] += up / (FieldWorld::kTileUnits / kUnits);
			drawn.shown = !hidden;
		}
		out.push_back(drawn);
	}
	for (const Single &single : kSingles) {
		if (single.zone == number) {
			out.push_back({single.kind, placeOf(zone, single.at, single.kind), false, false,
						   script::variable(scripts, kStoryVariable).value_or(0) >= single.from, true});
		}
	}
	return out;
}

bool lateLiftComes(std::uint16_t number, const script::ScriptState &before, const script::ScriptState &after) {
	const auto on = [](const script::ScriptState &s) { return script::flag(s, kLateLiftFlag).value_or(false); };
	return number == kLateLiftZone && !on(before) && on(after);
}

std::optional<std::uint16_t> zoneBelow(std::uint16_t number) {
	const auto below = std::ranges::find(kBelow, number, &Below::zone);
	return below == kBelow.end() ? std::nullopt : std::optional(below->below);
}

std::array<std::int32_t, 3> unitsTo(const Zone &zone, const Zone &other) {
	return {(other.origin.x - zone.origin.x) * kUnits, (other.origin.y - zone.origin.y) * kUnits,
			(other.origin.z - zone.origin.z) * kUnits};
}

std::vector<Floating> floatingBelow(const Tables &tables, std::uint16_t number, const FieldState &field,
									const script::ScriptState &scripts) {
	const auto below = zoneBelow(number);
	const auto here = tables.zones.find(number), there = below ? tables.zones.find(*below) : tables.zones.end();
	if (here == tables.zones.end() || there == tables.zones.end()) {
		return {};
	}
	FieldState seen = field;
	seen.distortionField.changedFloors = 0;
	seen.distortionField.ride.reset();
	seen.distortionField.sequence.reset();
	std::vector<Floating> out = floating(tables, *below, seen, scripts);
	for (Floating &floor : out) {
		std::ranges::transform(floor.at, unitsTo(here->second, there->second), floor.at.begin(), std::plus{});
		floor.trodden = false;
	}
	return out;
}

std::uint32_t floorDraws(const Tables &tables, std::uint16_t number) {
	const auto below = std::ranges::find(kBelow, number, &Below::zone);
	return bobbing(tables, number) + (below == kBelow.end() ? 0 : bobbing(tables, below->below));
}

std::uint32_t floorDraws(const Tables &tables, std::uint16_t number, std::uint16_t from) {
	const auto left = std::ranges::find(kBelow, from, &Below::zone);
	if (left == kBelow.end() || left->below != number) {
		return bobbing(tables, number);  // up: the zone itself; the one left is now the one below
	}
	const auto below = std::ranges::find(kBelow, number, &Below::zone);
	return below == kBelow.end() ? 0 : bobbing(tables, below->below);
}

}  // namespace pt::sim::distortion
