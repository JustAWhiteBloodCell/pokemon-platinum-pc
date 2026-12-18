// The map block's kinds in play (docs/design/map-blocks.md).

#include <cstdio>

#include "apps/play.h"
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

}  // namespace pt::play_test
