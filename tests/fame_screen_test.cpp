// Command 176's Hall of Fame scene (docs/design/field-menus.md, The Hall of Fame): its timeline against the frames
// the harness's pictures change on (tools/harness/menu_fame.py), its lines and the press that ends it; with PT_ROM,
// the art read from the player's ROM and drawn.
#include <cstdio>
#include <map>
#include <cstdlib>

#include "apps/fame_screen.h"
#include "apps/fame_screen_save.h"
#include "apps/menu_draw.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

constexpr std::uint16_t kLetter = 0x12B;

formats::Message word(std::size_t letters) {
	formats::Message m;
	for (std::size_t i = 0; i < letters; ++i) {
		m.tokens.push_back({formats::Token::Kind::Character, kLetter, {}});
	}
	return m;
}

// Bank 351 as the scene uses it: entry 0 two lines, entries 1-3 and 13 with buffers, entry 5 a line and a place.
std::array<formats::Message, apps::kFameEntries> entries() {
	std::array<formats::Message, apps::kFameEntries> out;
	out.fill(word(1));
	using Kind = formats::Token::Kind;
	out[0].tokens.push_back({Kind::Layout, formats::text::newline, {}});
	out[0].tokens.push_back({Kind::Character, kLetter, {}});
	constexpr std::uint16_t kBuffer = 0x100;
	for (const std::size_t e : {std::size_t{1}, std::size_t{2}, std::size_t{3}}) {
		out[e] = {{{Kind::Command, kBuffer, {0, 0}}, {Kind::Command, kBuffer, {1, 0}}}};
	}
	out[5] = {{{Kind::Character, kLetter, {}}, {Kind::Layout, formats::text::newline, {}},
			   {Kind::Command, kBuffer, {0, 0}}}};
	out[13] = {{{Kind::Command, kBuffer, {0, 0}}, {Kind::Command, kBuffer, {1, 0}}, {Kind::Command, kBuffer, {2, 0}},
				{Kind::Command, kBuffer, {3, 0}}}};
	return out;
}

apps::FameScreen scene() {
	std::vector<apps::FameMember> members{
		{387, {1, 2}, {3}, 5, 0, 5, {9, 9}},
		{390, {4}, {5}, 7, 2, std::nullopt, {}},
	};
	return apps::FameScreen(entries(), members, {7, 7}, {{7}, 29045, 0, 2});
}

apps::FameShot at(std::uint32_t frame, std::uint32_t press = 0) {
	apps::FameScreen s = scene();
	for (std::uint32_t f = 1; f <= frame; ++f) {
		input::Actions pressed{};
		if (f == press) {
			pressed.set(static_cast<std::size_t>(input::Action::Confirm));
		}
		s.step(pressed);
	}
	return s.shot();
}

void members() {
	// The fade in from black: 16 to 21, a 16th every 2 frames.
	PT_CHECK(at(10).black == 16 && at(21).black == 16 && at(23).black == 15 && at(60).black == 0);
	// Member 0 slides in from 58 to 85: the window from the left to 24-120, the sprite from 192 to 72.
	PT_CHECK(at(57).window.empty() && !at(58).window.empty() && at(58).window.right == 4);
	PT_CHECK((at(85).window == apps::FameWindow{24, 120, 32, 160}));
	PT_CHECK(at(58).sprites.size() == 1 && at(58).sprites[0].x == 187 && at(85).sprites[0].x == 72);
	PT_CHECK(at(85).sprites[0].y == 96 && at(85).lines.empty() && !at(85).group);
	// Its text in three pieces: the heading's two lines, the name and species line, the trainer and the origin.
	PT_CHECK(at(127).lines.empty() && at(128).lines.size() == 2 && at(172).lines.size() == 4 &&
			 at(213).lines.size() == 7);
	const auto shown = at(213).lines;
	PT_CHECK(shown[0].left == 120 && shown[0].width == 136 && shown[0].y == 16 && shown[1].y == 32);
	PT_CHECK((shown[2].codes == std::vector<std::uint16_t>{1, 2}) && shown[2].y == 48);
	// The species line: the species' name, then the level in digits.
	PT_CHECK(shown[3].y == 64 && shown[3].codes.size() == 2 && shown[3].codes[0] == 3);
	PT_CHECK(shown[4].y == 96 && shown[5].y == 112 && (shown[6].codes == std::vector<std::uint16_t>{9, 9}));
	// It leaves from 281: the window and the text rise; by 308 both are gone, the sprite at 311.
	PT_CHECK(at(281).window.top == 25 && at(281).lines[0].y < 16);
	PT_CHECK(at(308).window.empty() && at(308).lines.empty() && at(310).sprites.size() == 1 && at(311).sprites.empty());
	// Member 1 from 372, on the other side: the window ends 136-232, the text's column at 0; no origin line.
	PT_CHECK((at(400).window == apps::FameWindow{136, 232, 32, 160}) && at(400).sprites[0].x == 184);
	PT_CHECK(at(528).lines.size() == 5 && at(528).lines[0].left == 0);
}

void group() {
	// The group scene from 629: the trainer rises to 104 as the window drops, then the window widens.
	PT_CHECK(at(628).sprites.empty() && !at(628).trainerY && at(629).group && at(629).trainerY == 232);
	PT_CHECK(at(657).trainerY == 104 && (at(657).window == apps::FameWindow{88, 168, 24, 168}));
	PT_CHECK((at(711).window == apps::FameWindow{0, 255, 24, 168}));
	// Entry 12 at the top, entry 13 at the bottom with the name, the id in five digits, the hours and the minutes.
	PT_CHECK(at(710).lines.empty() && at(711).lines.size() == 1 && at(711).lines[0].y == 4);
	const auto line = at(714).lines.at(1);
	PT_CHECK(line.y == 172 && line.codes.size() == 1 + 5 + 1 + 2);
	// The members slide in, one every 10 frames, 8 steps of 2 frames each, from the left and the right.
	PT_CHECK(at(756).sprites.empty() && at(757).sprites.size() == 1 && at(757).sprites[0].x == -40);
	PT_CHECK(at(759).sprites[0].x == -15 && at(773).sprites[0].x == 160 && at(767).sprites.at(1).x == 296);
	PT_CHECK(at(783).sprites[1].x == 96 && at(783).sprites[1].y == 96);
}

void ending() {
	apps::FameScreen early = scene();
	for (std::uint32_t f = 1; f <= 2000; ++f) {
		input::Actions pressed{};
		if (f == 859) {
			pressed.set(static_cast<std::size_t>(input::Action::Confirm));  // a frame before it is read
		}
		early.step(pressed);
	}
	PT_CHECK(!early.ended() && early.shot().black == 0);
	// A press from 860: the window closes from 864, 3 rows a frame; black in two steps; the music's fade.
	PT_CHECK(at(864, 860).window.top == 24 && at(865, 860).window.top == 27 && at(888, 860).window.empty());
	PT_CHECK(at(891, 860).black == 0 && at(892, 860).black == 8 && at(894, 860).black == 16);
	apps::FameScreen s = scene();
	for (std::uint32_t f = 1; f <= 922; ++f) {
		input::Actions pressed{};
		if (f == 860) {
			pressed.set(static_cast<std::size_t>(input::Action::Cancel));
		}
		s.step(pressed);
		PT_CHECK(!s.ended() || f == 922);
	}
	PT_CHECK(s.ended());
}

void cries() {
	apps::FameScreen s = scene();
	std::vector<std::pair<std::uint32_t, std::uint16_t>> heard;
	for (std::uint32_t f = 1; f <= 700; ++f) {
		s.step({});
		if (s.cry()) {
			heard.emplace_back(f, *s.cry());
		}
	}
	PT_CHECK((heard == std::vector<std::pair<std::uint32_t, std::uint16_t>>{{127, 387}, {442, 390}}));
}

// The save's screen (field-menus.md, The game clear's save) with a saving line of 3 letters and a saved line of 2, at
// 4 frames a letter: the box at 54, the letters at 55, 58 and 62 with the clock from 55, a picture every 16 frames;
// the saved line's first letter at 62 + 128 + 2 with the clock, which goes the frame after; its last letter at 195,
// the sound at 200, the fade out from 243 to black at 257, and the credits at 264.
void clearSave() {
	apps::ClearSaveScreen s({false, false, false}, {false, false}, 4);
	std::map<std::uint32_t, apps::ClearSaveShot> shots;
	std::vector<std::uint32_t> sounds;
	std::uint32_t ended = 0;
	for (std::uint32_t f = 1; f <= 300 && !ended; ++f) {
		s.step();
		shots[f] = s.shot();
		if (s.sound()) {
			PT_CHECK(*s.sound() == apps::kClearSavedSound);
			sounds.push_back(f);
		}
		ended = s.ended() ? f : 0;
	}
	PT_CHECK(!shots[53].box && shots[54].box && shots[54].letters == 0 && !shots[54].clock);
	PT_CHECK(shots[55].letters == 1 && shots[55].clock == 0u && shots[57].letters == 1 && shots[58].letters == 2);
	PT_CHECK(shots[62].letters == 3 && shots[70].clock == 0u && shots[71].clock == 1u && shots[183].clock == 0u);
	PT_CHECK(!shots[191].result && shots[191].letters == 3 && shots[192].result && shots[192].letters == 1);
	PT_CHECK(shots[192].clock.has_value() && !shots[193].clock && shots[195].letters == 2);
	PT_CHECK(sounds == std::vector<std::uint32_t>{200});
	PT_CHECK(shots[242].black == 0 && shots[243].black == 2 && shots[244].black == 2 && shots[257].black == 16);
	PT_CHECK(ended == 264);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("fame_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readFameArt(tree);
	auto trainer = apps::trainerFront(tree, 0);
	PT_CHECK(art.has_value() && trainer.has_value());
	if (!art || !trainer) {
		std::printf("fame_screen_test: %s\n", (!art ? art.error() : trainer.error()).message.c_str());
		return;
	}
	PT_CHECK(trainer->width == 80 && trainer->height == 80);
	// Member 0's backdrop inside the window, black around it.
	apps::FameScreen s = scene();
	for (int i = 0; i < 100; ++i) {
		s.step({});
	}
	const render::Picture picture = apps::famePicture({&*art, {}, &*trainer, nullptr}, s);
	const auto pixel = [&](std::size_t x, std::size_t y) { return &picture.rgba[(y * apps::kScreenWidth + x) * 4]; };
	PT_CHECK(pixel(200, 100)[1] == 0 && pixel(30, 40)[1] > pixel(30, 40)[0]);
}

}  // namespace

int main() {
	members();
	group();
	ending();
	cries();
	clearSave();
	playersRom();
	return pt::test::finish("fame_screen_test");
}
