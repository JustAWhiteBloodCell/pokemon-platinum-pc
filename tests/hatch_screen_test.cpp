// Command 428's scene (docs/design/field-menus.md, The hatch scene): its timeline against the frames the harness's
// pictures change on, the messages, the list and the answer; with PT_ROM, the art and the shakes read from the
// player's ROM and drawn.
#include <cstdio>
#include <cstdlib>

#include "apps/hatch_screen.h"
#include "apps/menu_draw.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

// Shakes as overlay 119 holds them (tools/harness/menu_hatch.py): x steps, y steps, scales.
std::array<apps::HatchShake, apps::kHatchShakes> shakes() {
	std::array<apps::HatchShake, apps::kHatchShakes> out;
	out[0] = {{-1, 1, 1, -1, -1, 1, 1, -1}, {0}, {1.0f}, {1.0f}};
	out[1] = {{-2, 2, 2, -2, -2, 2, 2, -2}, {0, 0, 1, 1, 0, -1, -1, 0, 0}, {1.0f, 1.0f, 1.1f}, {1.0f, 1.0f, 0.9f}};
	out[2] = out[3] = {{-3, 3, 3, -3, -3, 3}, {0, 0, 1, 1, 1, -1, -1, -1, 0, 0}, {1.0f}, {1.0f}};
	return out;
}

void timeline() {
	const auto s = shakes();
	const auto at = [&](std::uint32_t frame) { return apps::hatchShotAt(s, frame); };
	// The fade in from black: 16 sixteenths, then 13 from 32, 0 from 42.
	PT_CHECK(at(10).black == 16 && at(31).black == 16 && at(32).black == 13 && at(34).black == 10 && at(42).black == 0);
	// The egg's stages, and the first shake's steps from 106: -1, then back to 0, then +1.
	PT_CHECK(at(103).eggAnimation == 0 && at(104).eggAnimation == 1 && at(276).eggAnimation == 5);
	PT_CHECK(at(105).eggX == 0 && at(106).eggX == -1 && at(108).eggX == 0 && at(110).eggX == 1);
	// The second shake: y and scale move on its third step.
	PT_CHECK(at(152).eggX == -2 && at(156).eggY == 1 && at(156).scaleX > 1.0f && at(156).scaleY < 1.0f);
	PT_CHECK(at(285).egg && !at(286).egg);
	// The streaks stand until 306, move 4 rows a tick, and go past their ends.
	PT_CHECK(at(60).topStreak && at(60).streakTop == -16 && at(60).streakBottom == 144);
	PT_CHECK(at(306).streakTop == -16 && at(308).streakTop == -20 && at(308).streakBottom == 148);
	PT_CHECK(at(321).topStreak && !at(322).topStreak && at(329).bottomStreak && !at(330).bottomStreak);
	// The white flash: up from 304 to 16 at 320, back down from 388 to 0 at 404; the Pokémon's from 390 to 0 at 422.
	PT_CHECK(at(305).white == 0 && at(306).white == 2 && at(320).white == 16 && at(389).white == 16);
	PT_CHECK(at(390).white == 14 && at(404).white == 0);
	PT_CHECK(at(338).pokemon && !at(337).pokemon && at(391).pokemonWhite == 16 && at(392).pokemonWhite == 15);
	PT_CHECK(at(422).pokemonWhite == 0);
}

formats::Message word(std::size_t letters) {
	formats::Message m;
	for (std::size_t i = 0; i < letters; ++i) {
		m.tokens.push_back({formats::Token::Kind::Character, 0x12B, {}});
	}
	return m;
}

void screen() {
	constexpr std::uint8_t kEach = 4;
	apps::HatchScreen hatch({word(3), word(2), word(1), word(1)}, {0x12B}, kEach);
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds;
	std::uint32_t cry = 0;
	while (hatch.frame() < 1000 && !hatch.list()) {
		hatch.step({}, {});
		for (const std::uint16_t s : hatch.sounds()) {
			sounds.emplace_back(hatch.frame(), s);
		}
		if (hatch.cried()) {
			cry = hatch.frame();
		}
		PT_CHECK(!hatch.message() || hatch.frame() >= 424);
		PT_CHECK(hatch.message() != 1 || hatch.frame() >= 736);
	}
	PT_CHECK((sounds == std::vector<std::pair<std::uint32_t, std::uint16_t>>{
				  {97, 0x714}, {123, 0x714}, {159, 0x714}, {211, 0x714}, {273, 0x707}}));
	PT_CHECK(cry == 424);
	// Entry 1 shows at 736 and its two letters print 4 frames apart; then the list, its cursor on YES.
	PT_CHECK(hatch.list() == 0 && hatch.message() == 1 && hatch.frame() < 750);
	input::Actions down, cancel;
	down.set(static_cast<std::size_t>(input::Action::Down));
	cancel.set(static_cast<std::size_t>(input::Action::Cancel));
	hatch.step(down, down);
	PT_CHECK(hatch.list() == 1);
	hatch.step(cancel, cancel);
	PT_CHECK(!hatch.list() && hatch.answer() == false && hatch.sounds() == std::vector<std::uint16_t>{0x5DC});
	const std::uint32_t answered = hatch.frame();
	while (!hatch.ended()) {
		hatch.step({}, {});
	}
	// The fade to black: its first step 9 frames on, 16 sixteenths 10 frames later.
	PT_CHECK(hatch.frame() == answered + 19 && hatch.shot(shakes()).black == 16);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("hatch_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readHatchArt(*image, tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::printf("hatch_screen_test: %s\n", art.error().message.c_str());
		return;
	}
	const auto &shake = art->shakes;
	PT_CHECK((shake[0].xs == std::vector<std::int16_t>{-1, 1, 1, -1, -1, 1, 1, -1}));
	PT_CHECK(shake[0].ys == std::vector<std::int16_t>{0});
	PT_CHECK((shake[1].ys == std::vector<std::int16_t>{0, 0, 1, 1, 0, -1, -1, 0, 0}));
	PT_CHECK((shake[2].xs == std::vector<std::int16_t>{-3, 3, 3, -3, -3, 3}) && shake[3].xs == shake[2].xs);
	PT_CHECK(shake[0].scaleX == std::vector<float>{1.0f} && shake[1].scaleX.size() == shake[1].scaleY.size());
	// The scene drawn before the Pokémon shows: the egg in the middle, the streaks black at the top and the bottom.
	apps::HatchScreen hatch({word(1), word(1), word(1), word(1)}, {}, 1);
	for (int i = 0; i < 60; ++i) {
		hatch.step({}, {});
	}
	const render::Picture picture = apps::hatchPicture({&*art}, hatch);
	const auto pixel = [&](std::size_t x, std::size_t y) { return &picture.rgba[(y * apps::kScreenWidth + x) * 4]; };
	PT_CHECK(pixel(128, 2)[0] == 0 && pixel(128, 180)[0] == 0 && pixel(128, 40)[1] > pixel(128, 40)[0]);
}

}  // namespace

int main() {
	timeline();
	screen();
	playersRom();
	return pt::test::finish("hatch_screen_test");
}
