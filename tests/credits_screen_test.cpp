// Command 176's credits (docs/design/field-menus.md, The credits): their timeline in passes of their main against the
// passes the harness logs (tools/harness/menu_credits.py) and the press that ends FIN; with PT_ROM, the art and the
// lines read from the player's ROM and drawn.
#include <array>
#include <cstdio>
#include <cstdlib>

#include "apps/credits_screen.h"
#include "apps/menu_draw.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

// The frame of each pass: the first at 4, the second at 11, then one every 2 frames.
std::uint32_t frameOf(std::uint32_t pass) { return pass < 2 ? 4 * pass : 11 + 2 * (pass - 2); }

apps::CreditsShot at(std::uint32_t pass) {
	apps::CreditsScreen s;
	while (s.frame() < frameOf(pass)) {
		s.step({});
	}
	return s.shot();
}

void scenes() {
	// Scene 0: the first backdrop fades in over 24 passes; the text's top row is 242 behind the pass.
	PT_CHECK(at(1).backdrop == 0u && at(1).black == 16 && at(30).black == 0);
	PT_CHECK(at(146).textAt == -96 && at(1654).textAt == 1412);
	PT_CHECK(at(1820).black == 0 && at(1856).black == 16 && at(1820).scroll[0] == -28);
	// Scene 1's pictures, each held, then the gap between them in black.
	PT_CHECK(at(1857).picture == 0u && at(1857).black == 16 && at(2251).black == 0);
	PT_CHECK(at(2300).picture == 0u && at(2300).black == 16 && at(2322).picture == 1u && at(4327).picture == 6u);
	// Scene 2's backdrop drifts up; scene 3's pictures; scene 4's stars from pass 7620.
	PT_CHECK(at(4817).backdrop == 1u && at(5233).scroll[1] == 9 && at(6027).picture == 7u && at(6693).picture == 9u);
	PT_CHECK(at(6964).backdrop == 2u && at(7023).stars == 0 && at(7628).stars == 2 && at(7700).stars == 7);
	// Scene 5: the text is gone; each picture mixes into the next over 16 passes.
	PT_CHECK(at(8006).final == 0u && !at(8006).textAt && at(8087).final == 1u && at(8087).mix == 6);
	PT_CHECK(at(8147).final == 3u && at(8147).mix == 0 && at(8203).black == 16);
	// Scene 6: FIN fades in over 30 passes.
	PT_CHECK(at(8204).fin && at(8204).allBlack == 16 && at(8234).allBlack == 0);
}

void ending() {
	// Without a press FIN fades out from pass 10082 over 45.
	apps::CreditsScreen idle;
	while (!idle.ended() && idle.frame() < frameOf(10200)) {
		idle.step({});
	}
	PT_CHECK(idle.ended() && idle.frame() == frameOf(10129));
	// A press before FIN shows does nothing; one after starts the fade.
	apps::CreditsScreen pressed;
	input::Actions a;
	a.set(static_cast<std::size_t>(input::Action::Confirm));
	while (pressed.frame() < frameOf(8300)) {
		pressed.step(pressed.frame() + 1 == frameOf(8210) || pressed.frame() + 1 == frameOf(8300) ? a : input::Actions{});
	}
	PT_CHECK(!pressed.ended() && pressed.shot().allBlack == 0);
	while (!pressed.ended()) {
		pressed.step({});
	}
	PT_CHECK(pressed.frame() == frameOf(8347));
}

// START at `pass`, and nothing after it, up to `until`.
apps::CreditsShot skipped(std::uint32_t pass, std::uint32_t until, bool clearedBefore, input::Action key) {
	apps::CreditsScreen s(clearedBefore);
	input::Actions a;
	a.set(static_cast<std::size_t>(key));
	while (s.frame() < frameOf(until)) {
		s.step(s.frame() + 1 == frameOf(pass) ? a : input::Actions{});
	}
	return s.shot();
}

// The skip as menu_credits_skip.py logs it: black in six steps, then FIN, which waits as it does without a skip.
void skip() {
	using input::Action;
	constexpr std::array<std::uint8_t, 7> kSteps{0, 2, 5, 7, 10, 13, 16};
	for (const std::uint32_t pass : {6u, 501u, 2401u, 8101u}) {
		for (std::uint32_t k = 0; k < kSteps.size(); ++k) {
			const auto shot = skipped(pass, pass + k, true, Action::Menu);
			PT_CHECK(!shot.fin && shot.allBlack == kSteps[k] && shot.textAt.has_value() == (pass < 8006));
		}
		const auto fin = skipped(pass, pass + 7, true, Action::Menu), shown = skipped(pass, pass + 37, true, Action::Menu);
		PT_CHECK(fin.fin && fin.allBlack == 16 && !fin.textAt && shown.fin && shown.allBlack == 0);
	}
	PT_CHECK(skipped(501, 10080, true, Action::Menu).allBlack == 0 && skipped(501, 10127, true, Action::Menu).allBlack == 16);
	// Not on a first clear, and not with A.
	PT_CHECK(skipped(501, 700, false, Action::Menu) == at(700) && skipped(501, 700, true, Action::Confirm) == at(700));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("credits_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	PT_CHECK(font.has_value());
	if (!font) {
		return;
	}
	for (const bool girl : {false, true}) {
		auto art = apps::readCreditsArt(tree, girl, font->glyphs.size());
		PT_CHECK(art.has_value());
		if (!art) {
			std::printf("credits_screen_test: %s\n", art.error().message.c_str());
			return;
		}
		// 236 lines down the scroll, the first two centred, then FIN alone.
		PT_CHECK(art->lines.size() == 236 && art->lines[0].centred && art->lines[1].centred && !art->lines[2].centred);
		PT_CHECK(art->lines[0].y == 0 && art->lines[1].y == 16 && art->lines.back().y == 7565 && !art->fin.empty());
		PT_CHECK(art->pictures.size() == 10 && art->finals.size() == 4);
		// Picture 0 inside its frame, black below it; FIN white on black.
		const render::Picture picture = apps::creditsPicture(*art, *font, at(2251));
		const auto pixel = [](const render::Picture &p, std::size_t x, std::size_t y) {
			return &p.rgba[(y * apps::kScreenWidth + x) * 4];
		};
		PT_CHECK(pixel(picture, 5, 180)[0] == 0 && pixel(picture, 128, 100)[0] != 0);
		const render::Picture fin = apps::creditsPicture(*art, *font, at(8300));
		PT_CHECK(pixel(fin, 5, 5)[0] == 0);
	}
}

}  // namespace

int main() {
	scenes();
	ending();
	skip();
	playersRom();
	return pt::test::finish("credits_screen_test");
}
