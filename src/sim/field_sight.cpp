#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <span>
#include <vector>

#include "sim/field.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

namespace {

// What stops a person stepping onto a tile (trainer-sight.md): the permission word's bit 15, behaviour
// kNoEntry, a wall on the side it enters by, or ground kStepHeight or more above or below it (1.25 tiles, 20.12).
constexpr std::int64_t kBlockedBit = 0x8000, kBehaviour = 0xFF;
constexpr std::int64_t kNoEntry = 0xFF;
constexpr std::int64_t kStepHeight = 0x14000;
// The player is seen at most one half tile over or under the trainer, each height counted in whole half tiles.
constexpr std::int32_t kHalfTile = FieldWorld::kTileUnits / 2, kSeenHalves = 1;

std::int32_t halvesOf(std::int32_t y) {
	return (y - (y % kHalfTile + kHalfTile) % kHalfTile) / kHalfTile;
}

bool nearHeight(std::int32_t a, std::int32_t b) { return std::abs(halvesOf(a) - halvesOf(b)) <= kSeenHalves; }

// Whether behaviour `b` has a wall on the side a person going `way` enters by: going up, its south side.
bool walled(std::int64_t b, Facing way) {
	switch (way) {
		case Facing::Up:
			return b == 0x33 || b == 0x36 || b == 0x37 || b == 0x49;  // south walls
		case Facing::Down:
			return b == 0x32 || b == 0x34 || b == 0x35 || b == 0x49;  // north walls
		case Facing::Left:
			return b == 0x30 || b == 0x34 || b == 0x36 || b == 0x4A;  // east walls
		case Facing::Right:
			return b == 0x31 || b == 0x35 || b == 0x37 || b == 0x4A;  // west walls
	}
	return false;
}

// The ways a sight kind looks (the event's word 6): its facing for 1 and 4-8, all four in order for 2, none for 0 and
// 3.
constexpr std::uint16_t kAllWays = 2, kNoSight = 3, kLastSight = 8;
constexpr std::array kWays{Facing::Up, Facing::Down, Facing::Left, Facing::Right};

std::span<const Facing> waysOf(std::uint16_t kind, const Facing &facing) {
	if (kind == kAllWays) {
		return kWays;
	}
	if (kind == 0 || kind == kNoSight || kind > kLastSight) {
		return {};
	}
	return {&facing, 1};
}

// The tiles from (x, z) to `tile` along `way`, if `tile` lies 1 to `range` tiles that way.
std::optional<std::uint8_t> distanceTo(std::int32_t x, std::int32_t z, Facing way, std::uint16_t range,
									   std::array<std::int32_t, 2> tile) {
	const auto [dx, dz] = ahead(way);
	const std::int32_t along = dx != 0 ? (tile[0] - x) * dx : (tile[1] - z) * dz;
	const bool inLine = dx != 0 ? tile[1] == z : tile[0] == x;
	if (!inLine || along < 1 || along > range) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(along);
}

Result<std::uint16_t> trainerOf(std::uint16_t script) {
	if (script >= kSecondTrainerScripts) {
		return static_cast<std::uint16_t>(script - (kSecondTrainerScripts - 1));
	}
	if (script >= kFirstTrainerScript) {
		return static_cast<std::uint16_t>(script - (kFirstTrainerScript - 1));
	}
	return fail(std::format("a trainer who sees the player has script {}, which names no trainer", script));
}

}  // namespace

std::array<std::int32_t, 2> field_parts::playerTile(const FieldState &s) {
	std::int32_t tiles = 0;
	switch (s.motion) {
		case Motion::Walk:
		case Motion::Run:
		case Motion::Hop:
		case Motion::Slope:
		case Motion::Ice:
		case Motion::Spin:
			tiles = 1;
			break;
		case Motion::Jump:
			tiles = kLedgeTiles;
			break;
		case Motion::Leap:
			tiles = kLeapTiles;
			break;
		case Motion::Slide:
		case Motion::IceBack:
			tiles = -1;
			break;
		default:
			break;
	}
	const auto [dx, dz] = ahead(motionWay(s));
	return {s.x + dx * tiles, s.z + dz * tiles};
}

Result<bool> FieldWorld::stops(const FieldState &state, std::int32_t x, std::int32_t z, Facing way, std::int32_t y,
							   bool people) {
	auto p = permission(state.zone, x, z);
	auto h = p ? height(state.zone, x, z, y) : std::unexpected(p.error());
	if (!h) {
		return std::unexpected(h.error());
	}
	const std::int64_t b = *p & kBehaviour;
	if (*p == none || (*p & kBlockedBit) != 0 || b == kNoEntry || walled(b, way) || *h == noHeight ||
		std::abs(*h - y) >= kStepHeight) {
		return true;
	}
	return people &&
		std::ranges::any_of(state.people, [&](const Person &o) { return !o.hidden && holdsTile(o, x, z); });
}

Result<std::optional<Sight>> FieldWorld::sight(const FieldState &state, const script::ScriptState &scripts,
											   bool twoUsable, const TrainerDoubled &doubled) {
	const auto tile = playerTile(state);
	const auto stops = [&](std::int32_t x, std::int32_t z, Facing way, std::int32_t y, bool people) {
		return this->stops(state, x, z, way, y, people);
	};
	// How far person `n` sees the player along its first way that reaches them unblocked, if any.
	const auto sees = [&](std::size_t n) -> Result<std::optional<Seen>> {
		const Person &p = state.people[n];
		if (!nearHeight(p.y, state.y)) {
			return std::nullopt;
		}
		const auto [x, z] = tileOf(p);
		for (const Facing way : waysOf(p.sight, p.facing)) {
			const auto distance = distanceTo(x, z, way, p.range, tile);
			if (!distance) {
				continue;
			}
			const auto [dx, dz] = ahead(way);
			bool open = true;
			for (std::int32_t k = 1; k <= *distance && open; ++k) {
				auto stopped = stops(x + dx * k, z + dz * k, way, p.y, k < *distance);
				if (!stopped) {
					return std::unexpected(stopped.error());
				}
				open = !*stopped;
			}
			if (open) {
				auto trainer = trainerOf(p.script);
				if (!trainer) {
					return std::unexpected(trainer.error());
				}
				return Seen{p.index, *trainer, way, *distance};
			}
		}
		return std::nullopt;
	};
	// The first person after `skip` in order who sees the player and is not beaten.
	const auto first = [&](std::optional<std::size_t> skip) -> Result<std::optional<std::pair<std::size_t, Seen>>> {
		for (std::size_t n = 0; n < state.people.size(); ++n) {
			if (n == skip || state.people[n].hidden) {
				continue;
			}
			auto seen = sees(n);
			if (!seen) {
				return std::unexpected(seen.error());
			}
			if (!*seen) {
				continue;
			}
			auto beaten = script::flag(scripts, kFirstBeatenFlag + (*seen)->trainer);
			if (!beaten) {
				return fail(beaten.error().message);
			}
			if (!*beaten) {
				return std::pair{n, **seen};
			}
		}
		return std::nullopt;
	};
	auto found = first(std::nullopt);
	if (!found) {
		return std::unexpected(found.error());
	}
	auto companion = script::flag(scripts, kCompanionFlag);
	if (!companion) {
		return fail(companion.error().message);
	}
	if (!*found) {
		return std::nullopt;
	}
	const auto [n, seen] = **found;
	const bool two = twoUsable || *companion;
	auto isDouble = doubled(seen.trainer);
	if (!isDouble) {
		return std::unexpected(isDouble.error());
	}
	if (*isDouble) {
		if (!two) {
			return std::nullopt;
		}
		// The partner: the first other person in order with sight kind 1 or 2 and the same trainer, seeing as the first.
		for (std::size_t m = 0; m < state.people.size(); ++m) {
			const std::uint16_t kind = state.people[m].sight;
			if (m == n || state.people[m].hidden || (kind != 1 && kind != kAllWays)) {
				continue;
			}
			auto trainer = trainerOf(state.people[m].script);
			if (trainer && *trainer == seen.trainer) {
				return Sight{SightKind::Double, {seen, Seen{state.people[m].index, seen.trainer, seen.direction,
															seen.distance}}};
			}
		}
		return fail(std::format("zone {}: double trainer {} has no partner", state.zone, seen.trainer));
	}
	// Two single trainers fight together: beside the companion, or against two of the player's.
	if (!two) {
		return Sight{SightKind::One, {seen}};
	}
	auto second = first(n);
	if (!second) {
		return std::unexpected(second.error());
	}
	if (!*second) {
		return Sight{SightKind::One, {seen}};
	}
	return Sight{SightKind::Two, {seen, (*second)->second}};
}

}  // namespace pt::sim
