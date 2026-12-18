// The Distortion World in play (docs/design/distortion-world.md, Hooks in play's step), on the player's ROM.

#include <cstdio>

#include "apps/play.h"
#include "rom_fixture.h"
#include "script/state.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {

// Zone 581's step trigger (distortion-world.md, The story's chain): at (84, 65, 76) of the shared space, its grid's
// (10, 44) with the zone's origin (74, 64, 32), while 0x4055 is 8 it starts zone script 4, waits for it, and sets
// 0x4055 to 9. Walked onto from (10, 43), the A pressed now and then for the script's messages.
void distortionTrigger(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 581, kProgress = 0x4055, kBefore = 8, kAfter = 9;
	constexpr std::int32_t kX = 10, kFromZ = 43, kTriggerZ = 44;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBefore).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 581: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 20; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	int reached = -1, set = -1;
	for (int k = 0; k < 3000 && set < 0; ++k) {
		const bool walking = reached < 0;
		auto stepped = g.step(walking ? sim::FieldInput{.dz = 1} : sim::FieldInput{}, !walking && k % 20 == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 581: %s\n", stepped.error().message.c_str());
			return;
		}
		if (reached < 0 && g.state().z == kTriggerZ) {
			reached = k;
		}
		if (script::variable(g.scripts(), kProgress) == kAfter) {
			set = k;
		}
	}
	std::printf("play_test: zone 581's trigger: reached at %d, 0x4055 = 9 at %d\n", reached, set);
	PT_CHECK(reached >= 0 && set > reached);
}

// Zone 573's lift (distortion-world.md, Lifts; tools/harness/distortion_lift.py): a step down from (40, 289, 53) of
// the shared space, its grid's (19, 43) with the zone's origin (21, 288, 10), onto the lift at (40, 289, 54) rides it
// into zone 574 at (40, 257, 54), the zone changing 182 frames after the step ends and the ride ending at 307.
void distortionLift(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 573, kBelow = 574, kProgress = 0x4055, kAfterScene = 2;
	constexpr std::int32_t kX = 19, kFromZ = 43;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	PT_CHECK(script::setVariable(options.scripts, kProgress, kAfterScene).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 573: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 20; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	int rode = -1, below = -1, ended = -1;
	for (int k = 0; k < 600 && ended < 0; ++k) {
		auto stepped = g.step(k < 4 ? sim::FieldInput{.dz = 1} : sim::FieldInput{});
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 573: %s\n", stepped.error().message.c_str());
			return;
		}
		const auto &ride = g.state().distortionField.ride;
		if (rode < 0 && ride) {
			rode = k;
		}
		if (below < 0 && g.state().zone == kBelow) {
			below = k;
		}
		if (rode >= 0 && !ride) {
			ended = k;
		}
	}
	// 574's origin is (0, 256, 35) (distortion-world.md, The data files).
	const sim::FieldState &f = g.state();
	const std::array<std::int32_t, 3> at{f.x, f.y / sim::FieldWorld::kTileUnits + 256, f.z + 35};
	std::printf("play_test: zone 573's lift: rode at %d, 574 at %d, ended at %d, zone %d at (%d, %d, %d)\n", rode,
				below, ended, f.zone, at[0], at[1], at[2]);
	PT_CHECK(rode >= 0 && below - rode == 182 && ended - rode == 307);
	PT_CHECK(f.zone == kBelow && at == (std::array<std::int32_t, 3>{40, 257, 54}));
}

// Zone 573's hop (distortion-world.md, The hop on 0x5A-0x5D): facing down at grid (19, 39), a press hops over the
// 0x5B tiles (19, 40) and (19, 41) to (19, 42), the zone's first trigger, which while 0x4055 is 1 starts a scene.
void distortionHop(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 573, kProgress = 0x4055, kBefore = 1;
	constexpr std::int32_t kX = 19, kFromZ = 39, kTriggerZ = 42;
	apps::PlayOptions options = base;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	options.facing = sim::Facing::Down;
	PT_CHECK(script::setVariable(options.scripts, kProgress, kBefore).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 573's hop: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 20; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	int leapt = -1, landed = -1, scene = -1;
	for (int k = 0; k < 600 && scene < 0; ++k) {
		auto stepped = g.step(k < 2 ? sim::FieldInput{.dz = 1} : sim::FieldInput{});
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 573's hop: %s\n", stepped.error().message.c_str());
			return;
		}
		if (leapt < 0 && g.state().motion == sim::Motion::Leap) {
			leapt = k;
		}
		if (landed < 0 && g.state().z == kTriggerZ) {
			landed = k;
		}
		if (landed >= 0 && !g.scripts().contexts.empty()) {
			scene = k;
		}
	}
	std::printf("play_test: zone 573's hop: leapt at %d, on (%d, %d) at %d, a script at %d, 0x4055 = %d\n", leapt,
				g.state().x, g.state().z, landed, scene, script::variable(g.scripts(), kProgress).value_or(0));
	PT_CHECK(leapt >= 0 && landed - leapt == 23 && g.state().x == kX && scene >= landed);
}

}  // namespace pt::play_test
