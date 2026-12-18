// The map block's kinds in play (docs/design/map-blocks.md).

#include <algorithm>
#include <cstdio>

#include "apps/play.h"
#include "sim/map_block.h"
#include "play.h"
#include "rom_fixture.h"

namespace pt::play_test {

// Kind 2's dark rooms (tools/harness/map_block_dark.py): in Hearthome Gym zone 89 the trainer of event 0 stands at (12,
// 7) facing left. Below it at (12, 8), facing up, the player is seen by the dark rooms' sight, though the trainer
// looks away; facing down, no one is seen.
void darkRooms(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoom = 89;
	for (const sim::Facing facing : {sim::Facing::Up, sim::Facing::Down}) {
		apps::PlayOptions options = base;
		options.zone = kRoom;
		options.at = std::array<std::int32_t, 2>{12, 8};
		options.facing = facing;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			std::printf("play_test: zone 89: %s\n", game.error().message.c_str());
			return;
		}
		apps::Game &g = **game;
		int seen = -1;
		for (int k = 0; k < 30 && seen < 0; ++k) {
			auto stepped = g.step({});
			PT_CHECK(stepped.has_value());
			if (!stepped) {
				std::printf("play_test: zone 89: %s\n", stepped.error().message.c_str());
				return;
			}
			if (g.scripts().sightings[0]) {
				seen = k;
			}
		}
		const auto s = g.scripts().sightings[0].value_or(script::ScriptState::Sighting{});
		std::printf("play_test: zone 89 facing %d: block %d, seen at %d, distance %d, way %d\n",
					static_cast<int>(facing), g.scripts().hearthomeBlock, seen, s.distance, s.direction);
		PT_CHECK(g.scripts().hearthomeBlock);
		PT_CHECK(facing == sim::Facing::Up ? seen >= 0 && s.distance == 1 &&
												 s.direction == static_cast<std::uint8_t>(sim::Facing::Down)
										   : seen < 0);
	}
}

// Kind 3's walls and lifts in play (tools/harness/map_block_canalave.py): in Canalave Gym zone 35, from (11, 14)
// facing up, a step up onto lift 1 at (11, 13) is taken (the map's collision would refuse it) and rides it up to 10
// tiles; there a step left onto (10, 13) is taken, floor 1's grid freeing it, and the next, onto (9, 13), refused.
void canalaveLift(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGym = 35;
	constexpr std::int32_t kTenTiles = 10 * sim::FieldWorld::kTileUnits;
	apps::PlayOptions options = base;
	options.zone = kGym;
	options.at = std::array<std::int32_t, 2>{11, 14};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 35: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	const auto hold = [&](sim::FieldInput pad, int frames) {
		for (int k = 0; k < frames; ++k) {
			if (auto stepped = g.step(pad); !stepped) {
				std::printf("play_test: zone 35: %s\n", stepped.error().message.c_str());
				PT_CHECK(false);
				return;
			}
		}
	};
	hold({}, 10);
	PT_CHECK(g.scripts().mapBlockBits.has_value());
	hold(sim::FieldInput{0, -1, false, false}, 4);
	hold({}, 80);
	const sim::FieldState &s = g.state();
	std::printf("play_test: zone 35: at (%d, %d), height %d, riding %d\n", s.x, s.z, s.y / sim::FieldWorld::kTileUnits,
				s.liftRide.has_value());
	PT_CHECK(s.x == 11 && s.z == 13 && s.y == kTenTiles && !s.liftRide);
	hold(sim::FieldInput{-1, 0, false, false}, 40);
	std::printf("play_test: zone 35: left to (%d, %d), height %d\n", g.state().x, g.state().z,
				g.state().y / sim::FieldWorld::kTileUnits);
	PT_CHECK(g.state().x == 10 && g.state().z == 13 && g.state().y == kTenTiles);
}

// Kind 4's push (tools/harness/map_block_bags.py): in Veilstone Gym zone 133 the bag at (16, 10) slides right 2 tiles
// to the wall at 19 when the player at (15, 10), facing it, holds the pad right. It is on (18, 10) 93 frames after the
// push's first frame, and the player is held 104 frames more.
void bagPush(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGym = 133;
	apps::PlayOptions options = base;
	options.zone = kGym;
	options.at = std::array<std::int32_t, 2>{15, 10};
	options.facing = sim::Facing::Right;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 133: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 10; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	const auto bagAt = [&](std::int32_t x) {
		return std::ranges::any_of(g.state().people, [&](const sim::Person &p) {
			return p.id == sim::map_block::kBagId && p.x == x && p.z == 10;
		});
	};
	PT_CHECK(g.scripts().veilstoneBlock && bagAt(16) && !g.state().bagSlide);
	int on = -1, freed = -1;
	for (int k = 0; k < 300 && freed < 0; ++k) {
		auto stepped = g.step(sim::FieldInput{1, 0, false, false});
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 133: %s\n", stepped.error().message.c_str());
			return;
		}
		if (on < 0 && bagAt(18)) {
			on = k;
		}
		if (on >= 0 && !g.state().bagSlide && freed < 0) {
			freed = k;
		}
	}
	std::printf("play_test: zone 133: bag on (18, 10) at %d, player free at %d, at (%d, %d)\n", on, freed,
				g.state().x, g.state().z);
	PT_CHECK(on == sim::map_block::slideEnds(2) && freed == on + sim::map_block::kSlideAfter && g.state().x == 15);
}

}  // namespace pt::play_test
