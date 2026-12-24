// With PT_ROM set, the ROM's bridges (field-movement.md, Bridges; field_test.cpp runs them): each is crossed from end to
// end by the rules, the way from Mt. Coronet to Hearthome City is walked, and Route 210's plank is passed under and
// ridden over.

#include "field_test_parts.h"

#include <format>
#include <map>
#include <queue>
#include <set>
#include <tuple>

namespace {

constexpr std::uint8_t kEnd = 0x70, kFirstDeck = 0x71, kLastDeck = 0x7D, kFirstPlank = 0x76;
constexpr std::uint16_t kZones = 593;
constexpr std::int32_t kBlockTiles = 32;
constexpr std::int32_t kSky = 100 * 0x10000;  // above every deck

struct Way {
	Facing facing;
	FieldInput pad;
	std::int32_t dx, dz;
};
constexpr std::array kWays{Way{Facing::Up, up, 0, -1}, Way{Facing::Down, down, 0, 1}, Way{Facing::Left, left, -1, 0},
						   Way{Facing::Right, right, 1, 0}};

struct Walker {
	sim::FieldWorld &world;
	sim::Field &field;
	script::ScriptState scripts{};

	// The tile's behaviour, none off the grid.
	std::optional<std::uint8_t> behaviour(std::uint16_t zone, std::int32_t x, std::int32_t z) {
		auto p = world.permission(zone, x, z);
		return p && *p != sim::FieldWorld::none ? std::optional{static_cast<std::uint8_t>(*p)} : std::nullopt;
	}
	// The state after a press one way, once the player stands again.
	FieldState press(FieldState s, const Way &way) {
		constexpr int kHeld = 2, kLongest = 100, kStill = 2;
		s.facing = way.facing;
		for (int frame = 0, still = 0; frame < kLongest && still < kStill; ++frame) {
			auto next = field.step(s, frame < kHeld ? way.pad : FieldInput{}, scripts);
			PT_CHECK(next.has_value());
			if (!next) {
				return s;
			}
			s = *next;
			still = frame >= kHeld && s.motion == Motion::Stand ? still + 1 : 0;
		}
		return s;
	}
	// Whether presses take the player from `start` to one of the `goals`, (zone, x, z), without leaving the zone but
	// there. Each place is tried once at each height, on a bridge or not.
	bool reaches(const FieldState &start, const std::set<std::array<std::int32_t, 3>> &goals) {
		std::set<std::tuple<std::int32_t, std::int32_t, std::int32_t, bool>> seen;
		std::queue<FieldState> open;
		open.push(start);
		while (!open.empty()) {
			const FieldState from = std::move(open.front());
			open.pop();
			for (const Way &way : kWays) {
				FieldState to = press(from, way);
				if (goals.contains({to.zone, to.x, to.z})) {
					return true;
				}
				if (to.zone == start.zone && seen.insert({to.x, to.z, to.y, to.onBridge}).second) {
					open.push(std::move(to));
				}
			}
		}
		return false;
	}
};

// Every straight run of deck between two ends of the zone's grid, walked, or ridden where it is a narrow plank: how many
// begin in each zone.
std::map<std::uint16_t, int> crossed(Walker &walker, std::uint16_t first, std::int32_t width, std::int32_t height) {
	std::map<std::uint16_t, int> runs;
	for (std::int32_t z = 0; z < height; ++z) {
		for (std::int32_t x = 0; x < width; ++x) {
			if (walker.behaviour(first, x, z) != kEnd) {
				continue;
			}
			const auto zone = static_cast<std::uint16_t>(walker.world.zoneAt(first, x, z).value_or(first));
			for (const Way &way : kWays) {
				std::int32_t tiles = 0;
				bool plank = false;
				std::optional<std::uint8_t> on;
				do {
					++tiles;
					on = walker.behaviour(zone, x + way.dx * tiles, z + way.dz * tiles);
					plank |= on && *on >= kFirstPlank && *on <= kLastDeck;
				} while (on && *on >= kFirstDeck && *on <= kLastDeck);
				if (tiles == 1 || on != kEnd) {
					continue;
				}
				auto ground = walker.world.height(zone, x, z, kSky);
				PT_CHECK(ground && *ground != sim::FieldWorld::noHeight);
				if (!ground) {
					continue;
				}
				FieldState s{zone, x, z, static_cast<std::int32_t>(*ground), way.facing, Motion::Stand, 0, 0, 1};
				s.onBridge = true;
				s.ride = plank ? sim::Ride::Bike : sim::Ride::Walk;
				constexpr int kLongest = 16;  // frames a tile
				const std::int32_t toX = x + way.dx * tiles, toZ = z + way.dz * tiles;
				for (int f = 0; f <= kLongest * tiles && (s.x != toX || s.z != toZ); ++f) {
					auto next = walker.field.step(s, way.pad, walker.scripts);
					PT_CHECK(next.has_value());
					if (!next) {
						return runs;
					}
					s = *next;
				}
				if (s.x != toX || s.z != toZ) {
					std::printf("zone %u: from (%d, %d) to (%d, %d) stops at (%d, %d)\n", zone, x, z, toX, toZ, s.x, s.z);
				}
				PT_CHECK(s.x == toX && s.z == toZ);
				++runs[zone];
			}
		}
	}
	return runs;
}

// Every bridge of the zone's grid with no narrow plank, joined tile to tile: from one of its ends on foot, or from any
// tile where it has none, the player gets to each of its tiles. How many there are in each zone.
std::map<std::uint16_t, int> walkedOver(Walker &walker, std::uint16_t first, std::int32_t width, std::int32_t height) {
	using Tile = std::array<std::int32_t, 2>;
	const auto deck = [&](const Tile &t) {
		const auto on = walker.behaviour(first, t[0], t[1]);
		return on && *on >= kEnd && *on < kFirstPlank;
	};
	std::map<std::uint16_t, int> bridges;
	std::set<Tile> found;
	for (std::int32_t z = 0; z < height; ++z) {
		for (std::int32_t x = 0; x < width; ++x) {
			if (!deck({x, z}) || !found.insert({x, z}).second) {
				continue;
			}
			std::vector<Tile> bridge{{x, z}};
			std::optional<Tile> end;
			for (std::size_t i = 0; i < bridge.size(); ++i) {
				const Tile t = bridge[i];
				if (walker.behaviour(first, t[0], t[1]) == kEnd) {
					end = t;
				}
				for (const Way &way : kWays) {
					const Tile next{t[0] + way.dx, t[1] + way.dz};
					if (deck(next) && found.insert(next).second) {
						bridge.push_back(next);
					}
				}
			}
			const Tile from = end.value_or(bridge.front());
			const auto zone = static_cast<std::uint16_t>(walker.world.zoneAt(first, from[0], from[1]).value_or(first));
			auto ground = walker.world.height(zone, from[0], from[1], kSky);
			PT_CHECK(ground && *ground != sim::FieldWorld::noHeight);
			if (!ground) {
				continue;
			}
			std::set<Tile> reached{from};
			std::vector<FieldState> open{{zone, from[0], from[1], static_cast<std::int32_t>(*ground), Facing::Down, Motion::Stand, 0, 0, 1}};
			open.front().onBridge = end.has_value();
			while (!open.empty()) {
				const FieldState s = std::move(open.back());
				open.pop_back();
				for (const Way &way : kWays) {
					FieldState to = walker.press(s, way);
					if (deck({to.x, to.z}) && reached.insert({to.x, to.z}).second) {
						open.push_back(std::move(to));
					}
				}
			}
			for (const Tile &t : bridge) {
				if (!reached.contains(t)) {
					std::printf("zone %u: from (%d, %d) the bridge's (%d, %d) is not reached\n", zone, from[0], from[1], t[0], t[1]);
				}
				PT_CHECK(reached.contains(t));
			}
			++bridges[zone];
		}
	}
	return bridges;
}

}  // namespace

void romBridges() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	auto source = image ? sim::romFieldSource(*image) : std::unexpected(image.error());
	PT_CHECK(source.has_value());
	if (!source) {
		return;
	}
	sim::FieldWorld world(std::move(*source));
	auto field = sim::Field::load(rulesFolder(), world);
	PT_CHECK(field.has_value());
	if (!field) {
		return;
	}
	Walker walker{world, *field};

	// Route 208 from Mt. Coronet's exit to the gate of Hearthome City, past the people a new game places there.
	constexpr std::uint16_t kRoute208 = 354, kHearthomeGate = 109;
	FieldState s{kRoute208, 393, 724, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	PT_CHECK(world.enter(s, walker.scripts).has_value());
	std::set<std::array<std::int32_t, 3>> gate;
	if (auto arrival = world.warp(kHearthomeGate, 1)) {
		gate.insert({kHearthomeGate, arrival->x, arrival->z});
	}
	PT_CHECK(gate.size() == 1 && walker.reaches(s, gate));

	// Route 210: under the plank to the west, on foot; over it, on the bike (tools/harness/field_bridges.py).
	constexpr std::uint16_t kRoute210 = 363;
	constexpr std::int32_t kPlankX = 501;
	for (const std::int32_t z : {530, 531, 532, 533}) {
		s = {kRoute210, kPlankX + 1, z, 0, Facing::Left, Motion::Stand, 0, 0, 1};
		PT_CHECK(world.enter(s, walker.scripts).has_value());
		s = walker.press(walker.press(s, kWays[2]), kWays[2]);
		PT_CHECK(s.x == kPlankX - 1 && s.z == z && !s.onBridge);
	}

	// Every bridge of the ROM, a grid at a time.
	auto maps = sim::romFieldSource(*image);
	PT_CHECK(maps.has_value());
	std::set<std::uint16_t> grids;
	std::map<std::uint16_t, int> runs, bridges;
	for (std::uint16_t zone = 0; maps && zone < kZones; ++zone) {
		auto number = (*maps)->gridOf(zone);
		if (!number || !grids.insert(*number).second) {
			continue;
		}
		auto grid = (*maps)->grid(*number);
		PT_CHECK(grid.has_value());
		if (grid) {
			runs.merge(crossed(walker, zone, grid->width * kBlockTiles, grid->height * kBlockTiles));
			bridges.merge(walkedOver(walker, zone, grid->width * kBlockTiles, grid->height * kBlockTiles));
		}
	}
	std::string counts;
	for (const auto &[zone, count] : runs) {
		counts += std::format(" {}:{}", zone, count);
	}
	std::printf("field_test: runs of bridge crossed, zone:count%s\n", counts.c_str());
	PT_CHECK(runs.contains(kRoute208) && runs.contains(kRoute210));
	counts.clear();
	for (const auto &[zone, count] : bridges) {
		counts += std::format(" {}:{}", zone, count);
	}
	std::printf("field_test: bridges walked all over, zone:count%s\n", counts.c_str());
	constexpr std::uint16_t kSunyshore = 150, kSendoffSpring = 267;
	PT_CHECK(bridges.contains(kSunyshore) && bridges.contains(kSendoffSpring));

	// Sendoff Spring: surfing in from the north, the player gets off on the deck and walks to the shore.
	s = {kSendoffSpring, 29, 28, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	s.ride = sim::Ride::Surf;
	PT_CHECK(world.enter(s, walker.scripts).has_value());
	constexpr std::int32_t kShore = 38;
	for (int k = 0; k < 2 * kShore && s.z < kShore; ++k) {
		s = walker.press(s, kWays[1]);
	}
	PT_CHECK(s.x == 29 && s.z == kShore && s.ride == sim::Ride::Walk);
}
