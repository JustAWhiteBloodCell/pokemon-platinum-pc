// What play asks to be heard (docs/design/play-audio.md): the cues of a game stepped from the player's ROM (PT_ROM).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "apps/game_audio.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

// Pushing into a wall plays 1537 as each bump begins, every 34 frames (tools/harness/audio_bump.py).
void bumps(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	constexpr int kBumpFrames = 34, kFrames = 800;
	options.zone = 3;  // Jubilife City: left of its first warp there is a wall
	auto game = apps::Game::create(image, options);
	auto zones = apps::zoneMusic(tree);
	PT_CHECK(game && zones);
	if (!game || !zones) {
		return;
	}
	apps::AudioCues cues(std::move(*zones), nullptr);
	std::vector<int> at;
	for (int frame = 0; frame < kFrames; ++frame) {
		PT_CHECK((*game)->step({.dx = -1}).has_value());
		if (std::ranges::contains(cues.next(**game, true).sounds, apps::kBumpSound)) {
			at.push_back(frame);
		}
	}
	PT_CHECK(at.size() > 5);
	for (std::size_t i = 1; i < at.size(); ++i) {
		PT_CHECK(at[i] - at[i - 1] == kBumpFrames);
	}
	std::printf("game_audio_play_test: %zu bumps in %d frames\n", at.size(), kFrames);
}

}  // namespace

int main() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("game_audio_play_test: PT_ROM not set, the player's ROM not read\n");
		return test::finish("game_audio_play_test");
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (image) {
		const fs::Tree tree(*image);
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		bumps(*image, tree, options);
	}
	return test::finish("game_audio_play_test");
}
