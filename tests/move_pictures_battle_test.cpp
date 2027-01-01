// The pictures of moves in a battle of the player's ROM (docs/design/move-pictures.md, In a battle): Turtwig uses each
// of the first moves drawn whole on a wild Starly. They start with the move's sounds, and the hit waits for their end.
// Into PT_MOVE_PICTURES, every second frame as a PPM, by frames from the move's first sound.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <optional>
#include <string>

#include "battle_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

namespace {

constexpr std::uint16_t kTurtwig = 387, kStarly = 396;
constexpr int kLongest = 3000;  // frames until the move is over

void keep(const std::string &folder, std::uint16_t move, int frame, const render::Picture &picture) {
	std::ofstream file(std::format("{}/b{}-{:04}.ppm", folder, move, frame), std::ios::binary);
	file << "P6 256 192 255\n";
	for (std::size_t k = 0; k < picture.rgba.size(); k += 4) {
		file.write(reinterpret_cast<const char *>(&picture.rgba[k]), 3);
	}
}

void drawnMove(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer, std::uint16_t move) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {{.species = kTurtwig, .level = 6, .attack = 14, .defence = 13, .speed = 30, .spAttack = 11, .spDefence = 13,
					  .hp = 23, .maxHp = 23, .moves = {move, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.scripts.battle = script::BattleRequest{.wildSpecies = kStarly, .wildLevel = 3};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.battle());
	play->setDrain(apps::HpDrain::Game, 0);
	const char *folder = std::getenv("PT_MOVE_PICTURES");
	std::optional<int> sounded, began, ended;
	bool moved = false, tinted = false, dark = false;
	int after = 0;	// frames since the pictures' end
	for (int frame = 0; frame < kLongest && play->active(g) && after < 40; ++frame) {
		const auto &before = play->screen();
		const bool menu = !began && before && before->menu != apps::BattleMenu::None;
		PT_CHECK(play->step(g, menu ? press({input::Action::Confirm}) : input::Actions{}).has_value());
		const auto &screen = play->screen();
		if (!screen) {
			continue;
		}
		if (screen->moving && !began) {
			began = frame;
		}
		if (began && !sounded && (!play->sounds().empty() || !play->panned().empty())) {
			sounded = frame;
		}
		if (began && !screen->moving) {
			ended = ended ? ended : frame;
			++after;
		}
		if (screen->moving) {
			moved = moved || screen->moving->moved(0) != std::array{0, 0} || screen->moving->moved(1) != std::array{0, 0};
			tinted = tinted || screen->moving->tint(1).strength != 0;
			dark = dark || screen->moving->backdrop().strength != 0;
		}
		if (began && (folder != nullptr || frame == *began + 20)) {
			PT_CHECK(play->scene(renderer).has_value());
			if (folder != nullptr && (frame - *began) % 2 == 0) {
				keep(folder, move, frame - *began, play->drawn());
			}
		}
	}
	play->forget();
	PT_CHECK(began && ended && *ended > *began);
	std::printf("battle_screen_test: move %u: pictures at %d, sound at %d, over after %d frames; %s%s%s\n", move, began.value_or(-1),
				sounded.value_or(-1), ended.value_or(-1) - began.value_or(-1), moved ? "moves " : "", tinted ? "tints " : "",
				dark ? "darkens" : "");
	constexpr std::uint16_t kEmber = 52, kLeer = 43;
	PT_CHECK(moved && tinted == (move == kEmber) && dark == (move == kLeer));
}

}  // namespace

void drawnMoves(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	constexpr std::array<std::uint16_t, 5> kFirst{33, 10, 45, 52, 43};
	for (const std::uint16_t move : kFirst) {
		if (renderer) {
			drawnMove(image, tree, *renderer, move);
		}
	}
}

}  // namespace pt::battle_screen_test
