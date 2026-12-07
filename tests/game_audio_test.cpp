// The audio of play (docs/design/play-audio.md): with PT_ROM, the zones' music, music that goes on when asked again,
// an effect on its own player that ends and lets the music go on, and samples that depend only on cues and calls.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "apps/game_audio.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

std::size_t loud(const std::vector<std::int16_t> &samples) {
	return static_cast<std::size_t>(std::ranges::count_if(samples, [](std::int16_t s) { return s != 0; }));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("game_audio_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto zones = apps::zoneMusic(tree);
	PT_CHECK(zones && zones->size() == formats::zoneCount);
	auto a = apps::GameAudio::create(tree);
	auto b = apps::GameAudio::create(tree);
	PT_CHECK(a && b && zones);
	if (!a || !b || !zones) {
		return;
	}
	const std::uint16_t music = (*zones)[342][0];  // Route 201 by day
	std::printf("game_audio_test: Route 201's music is sequence %u by day, %u by night\n", music, (*zones)[342][1]);
	std::vector<std::int16_t> first(2 * audio::kSampleRate), again(first.size()), other(first.size());
	PT_CHECK(a->hear({music, {}}) && a->render(first) && loud(first) > first.size() / 4);
	// Asked again, the music goes on: the same samples as music never asked again.
	PT_CHECK(a->hear({music, {}}) && a->render(again));
	PT_CHECK(b->hear({music, {}}) && b->render(other) && b->render(other));
	PT_CHECK(again == other);
	// The page sound plays on its own player, ends, and the music goes on.
	const auto player = [&](std::uint16_t s) {
		for (unsigned p = 0; p < 256; ++p) {
			if (a->playing(static_cast<std::uint8_t>(p)) == s) {
				std::printf("game_audio_test: sequence %u on player %u\n", s, p);
				return true;
			}
		}
		return false;
	};
	PT_CHECK(a->hear({std::nullopt, {apps::kPageSound}}) && player(apps::kPageSound) && player(music));
	PT_CHECK(a->render(first) && !player(apps::kPageSound) && player(music) && a->music() == music);
	PT_CHECK(b->render(other) && first != other);  // the sound was heard
	PT_CHECK(!a->hear({std::uint16_t{0xFFF0}, {}}));  // no such sequence
}

}  // namespace

int main() {
	playersRom();
	return test::finish("game_audio_test");
}
