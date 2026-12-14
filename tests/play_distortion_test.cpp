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

}  // namespace pt::play_test
