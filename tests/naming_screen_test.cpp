// The naming screen (docs/design/intro.md): the cursor's rules as the harness showed them (docs/re/intro.md), typing and
// deleting, the keys' reader on short code; with PT_ROM, the keys and the prompt box read from the player's ROM.

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "apps/naming_screen.h"
#include "rom_fixture.h"

using namespace pt;
using input::Action;

namespace {

// Keys numbered by place: page p, row r, column c is 0x1000 p + 0x100 r + c.
apps::NamingKeys numbered() {
	apps::NamingKeys k{};
	for (std::size_t p = 0; p < apps::kNamingPages; ++p) {
		for (std::size_t r = 0; r < apps::kKeyRows; ++r) {
			for (std::size_t c = 0; c < apps::kKeyColumns; ++c) {
				k[p][r][c] = static_cast<std::uint16_t>(0x1000 * p + 0x100 * r + c);
			}
		}
	}
	return k;
}

void press(apps::NamingScreen &s, const apps::NamingKeys &k, std::initializer_list<Action> actions) {
	for (const Action a : actions) {
		input::Actions pressed;
		pressed.set(static_cast<std::size_t>(a));
		apps::stepNaming(s, pressed, k);
	}
}

std::pair<int, int> at(const apps::NamingScreen &s) { return {s.column, s.row}; }

// The moves the harness recorded (intro.md, Cursor and keys).
void cursor() {
	const auto k = numbered();
	apps::NamingScreen s;
	press(s, k, {Action::Up});
	PT_CHECK(s.cursorShown && at(s) == std::pair(0, 1));
	press(s, k, {Action::Up});
	PT_CHECK(at(s) == std::pair(0, 0));
	for (const int column : {2, 4, 8, 11, 0, 2}) {
		press(s, k, {Action::Right});
		PT_CHECK(at(s) == std::pair(column, 0));
	}
	press(s, k, {Action::Down, Action::Up});
	PT_CHECK(at(s) == std::pair(2, 0));
	for (const int column : {1, 12, 10}) {
		press(s, k, {Action::Left});
		PT_CHECK(at(s) == std::pair(column, 0));
	}
	press(s, k, {Action::Down, Action::Down, Action::Down, Action::Down, Action::Down});
	PT_CHECK(at(s) == std::pair(10, 5));
	press(s, k, {Action::Down});
	PT_CHECK(at(s) == std::pair(10, 0));
	press(s, k, {Action::Left, Action::Left});
	PT_CHECK(at(s) == std::pair(3, 0));
	press(s, k, {Action::Right});
	PT_CHECK(at(s) == std::pair(4, 0));

	// Key rows wrap over 13 columns; under the gap, Up and Down pass the button row.
	apps::NamingScreen t;
	press(t, k, {Action::Confirm});
	for (int i = 0; i < 13; ++i) {
		press(t, k, {Action::Right});
	}
	PT_CHECK(at(t) == std::pair(0, 1));
	press(t, k, {Action::Left});
	PT_CHECK(at(t) == std::pair(12, 1));
	t.column = 6;
	press(t, k, {Action::Up});
	PT_CHECK(at(t) == std::pair(6, 5));
	t.column = 7;
	press(t, k, {Action::Down});
	PT_CHECK(at(t) == std::pair(7, 1));
}

void typing() {
	const auto k = numbered();
	apps::NamingScreen s;
	press(s, k, {Action::Confirm});
	PT_CHECK(s.name.empty());  // the first press only shows the cursor
	press(s, k, {Action::Confirm, Action::Down, Action::Down, Action::Down, Action::Confirm});
	PT_CHECK((s.name == std::vector<std::uint16_t>{0x0000, 0x0300}));
	press(s, k, {Action::Cancel});
	PT_CHECK((s.name == std::vector<std::uint16_t>{0x0000}));
	press(s, k, {Action::Item, Action::Confirm});  // the next page, as the DS's SELECT
	PT_CHECK(s.page == 1 && s.name.back() == 0x1300);
	press(s, k, {Action::Menu});  // OK, as the DS's START
	PT_CHECK(at(s) == std::pair(12, 0));
	press(s, k, {Action::Left, Action::Confirm});  // BACK
	PT_CHECK(s.name.size() == 1 && !s.done);
	press(s, k, {Action::Left, Action::Confirm});  // the others tab
	PT_CHECK(s.page == 2);

	// The seventh letter puts the cursor on OK; more are not typed. OK with no name stays.
	apps::NamingScreen full;
	press(full, k, {Action::Confirm});
	for (int i = 0; i < 7; ++i) {
		press(full, k, {Action::Confirm});
	}
	PT_CHECK(full.name.size() == 7 && at(full) == std::pair(12, 0));
	press(full, k, {Action::Down, Action::Confirm});
	PT_CHECK(full.name.size() == 7);
	apps::NamingScreen empty;
	press(empty, k, {Action::Confirm, Action::Menu, Action::Confirm});
	PT_CHECK(!empty.done);
	press(full, k, {Action::Menu, Action::Confirm});
	PT_CHECK(full.done);

	// A Pokémon's nickname: ten letters, and OK with none closes the screen (script-commands/100-199.md, Command 187).
	apps::NamingScreen nickname{.length = 10, .emptyKeeps = true};
	press(nickname, k, {Action::Confirm});
	for (int i = 0; i < 11; ++i) {
		press(nickname, k, {Action::Confirm});
	}
	PT_CHECK(nickname.name.size() == 10 && at(nickname) == std::pair(12, 0));
	apps::NamingScreen kept{.length = 10, .emptyKeeps = true};
	press(kept, k, {Action::Confirm, Action::Menu, Action::Confirm});
	PT_CHECK(kept.done && kept.name.empty());
	apps::NamingScreen typedFull{.length = 10};
	for (int i = 0; i < 12; ++i) {
		apps::typeNaming(typedFull, 0x12B);
	}
	PT_CHECK(typedFull.name.size() == 10);
}

// Letters typed on the PC's keyboard: the font's codes, wherever the cursor is; others give none.
void typed() {
	const auto k = numbered();
	PT_CHECK(apps::typedCode(U'A') == 0x12B && apps::typedCode(U'z') == 0x145 + 25 && apps::typedCode(U'7') == 0x128);
	PT_CHECK(apps::typedCode(U' ') == 0x1DE && !apps::typedCode(U'!') && !apps::typedCode(U'\u00E9'));
	apps::NamingScreen s;
	apps::typeNaming(s, 0x12B);
	PT_CHECK(s.cursorShown && s.name.size() == 1 && at(s) == std::pair(0, 1));
	for (int i = 0; i < 7; ++i) {
		apps::typeNaming(s, 0x12C);
	}
	PT_CHECK(s.name.size() == 7 && s.name.back() == 0x12C && at(s) == std::pair(12, 0));
	press(s, k, {Action::Confirm});
	PT_CHECK(s.done);
}

void reader() {
	constexpr std::size_t kPastLastRow = apps::kKeyRowAt[1][2] + 2 * apps::kKeyColumns;
	test::Blob arm9(kPastLastRow, 0);
	test::put16(arm9, apps::kKeyRowAt[1][2] + 4, 0x1234);
	auto keys = apps::readNamingKeys(arm9);
	PT_CHECK(keys.has_value() && (*keys)[1][2][2] == 0x1234);
	PT_CHECK(!apps::readNamingKeys(test::Blob(kPastLastRow - 1, 0)).has_value());  // short
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("naming_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readNamingArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::fprintf(stderr, "%s\n", art.error().message.c_str());
		return;
	}
	// The pages' first keys: A to J, a to j, then the digits 0 to 9 on each letter page's last row (intro.md, Keys).
	for (std::uint16_t c = 0; c < 10; ++c) {
		PT_CHECK(art->keys[0][0][c] == 0x12B + c && art->keys[1][0][c] == 0x145 + c);
		PT_CHECK(art->keys[0][4][c] == 0x121 + c && art->keys[1][4][c] == 0x121 + c);
	}
	// The prompt is the game's message box at the bottom, as on the game's top screen.
	apps::NamingScreen s;
	const render::Picture picture = apps::namingPicture(*art, s, art->playerPrompt);
	const render::Picture box = apps::messagePicture(art->playerPrompt, 0, art->font, art->box);
	PT_CHECK(picture.extent.width == 256 && picture.extent.height == 192 && box.extent.width == 256);
	bool same = box.extent.height == 48;
	for (std::size_t i = 0; same && i < box.rgba.size(); i += 4) {
		const std::size_t j = i + std::size_t{144} * 256 * 4;
		same = box.rgba[i + 3] == 0 || std::equal(box.rgba.begin() + static_cast<std::ptrdiff_t>(i),
												  box.rgba.begin() + static_cast<std::ptrdiff_t>(i + 4),
												  picture.rgba.begin() + static_cast<std::ptrdiff_t>(j));
	}
	PT_CHECK(same);

	// Pictures to look at, written to the folder PT_NAMING_PICTURES names.
	if (const char *folder = std::getenv("PT_NAMING_PICTURES")) {
		press(s, art->keys, {Action::Confirm, Action::Confirm, Action::Right, Action::Confirm, Action::Up});
		for (const bool rival : {false, true}) {
			const render::Picture p = apps::namingPicture(*art, s, rival ? art->rivalPrompt : art->playerPrompt);
			const std::string name = std::string(folder) + (rival ? "/engine_rival.ppm" : "/engine_player.ppm");
			if (std::FILE *f = std::fopen(name.c_str(), "wb")) {
				std::fprintf(f, "P6 %u %u 255\n", p.extent.width, p.extent.height);
				for (std::size_t i = 0; i < p.rgba.size(); i += 4) {
					std::fwrite(&p.rgba[i], 1, 3, f);
				}
				std::fclose(f);
			}
		}
	}
}

}  // namespace

// 187's fades and its name window (script-commands/100-199.md, Command 187; field-menus.md, Naming a member): black for
// 25 frames, then a sixteenth lighter every 2; after OK the prompt darkens from 3 frames, the rest from 37.
void fades() {
	PT_CHECK(apps::namingFadeIn(0) == 16 && apps::namingFadeIn(24) == 16 && apps::namingFadeIn(25) == 15);
	PT_CHECK(apps::namingFadeIn(26) == 15 && apps::namingFadeIn(27) == 14 && apps::namingFadeIn(53) == 1);
	PT_CHECK(apps::namingFadeIn(55) == 0 && apps::namingFadeIn(1000) == 0);
	PT_CHECK((apps::namingFadeOut(2) == apps::NamingFadeOut{0, 0} && apps::namingFadeOut(3) == apps::NamingFadeOut{1, 0}));
	PT_CHECK((apps::namingFadeOut(33) == apps::NamingFadeOut{16, 0} && apps::namingFadeOut(37) == apps::NamingFadeOut{16, 1}));
	PT_CHECK((apps::namingFadeOut(apps::kNamingClosing - 1) == apps::NamingFadeOut{16, 16}));
	render::Picture p{{1, 2}, {255, 255, 255, 255, 255, 255, 255, 255}};
	apps::darkenRows(p, 8, 1, 2);
	PT_CHECK(p.rgba[0] == 255 && p.rgba[4] < 255 && p.rgba[4] > 0 && p.rgba[7] == 255);
	const apps::NamingWindow seven = apps::namingNameWindow(7), ten = apps::namingNameWindow(10);
	PT_CHECK(seven.x == 72 && seven.width == 112 && seven.height == 32);
	PT_CHECK(ten.x == 60 && ten.width == 136 && ten.height == 32);
}

int main() {
	cursor();
	fades();
	typing();
	typed();
	reader();
	playersRom();
	return test::finish("naming_screen_test");
}
