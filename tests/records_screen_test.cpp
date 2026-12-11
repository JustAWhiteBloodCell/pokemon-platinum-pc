// Command 437's records screen (docs/design/records-screen.md): its menus by operand, the cursor and pages, the
// player's own values, and the screen in play on the player's ROM.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include "apps/records_screen.h"
#include "apps/records_screen_tower.h"
#include "rom_fixture.h"

using namespace pt;
using input::Action;

namespace {

input::Actions press(std::initializer_list<Action> actions) {
	input::Actions out;
	for (const Action a : actions) {
		out.set(static_cast<std::size_t>(a));
	}
	return out;
}

// The operand modulo 3 picks 6, 4 or 3 records, from records 0, 6 and 10.
void menus() {
	PT_CHECK(apps::openRecords(0).list.count == 6 && apps::openRecords(0).list.first == 0);
	PT_CHECK(apps::openRecords(4).list.count == 4 && apps::openRecords(4).list.first == 6);
	PT_CHECK(apps::openRecords(5).list.count == 3 && apps::openRecords(5).list.first == 10);
}

// Up and down stop at the ends; A opens a record and goes back; A on the way out or B closes; each press that does
// something plays the sound.
void moves() {
	apps::RecordsScreen s = apps::openRecords(2);
	auto r = apps::stepRecords(s, press({Action::Up}));
	PT_CHECK(s.cursor == 0 && r.sounds.empty() && !r.closed);
	r = apps::stepRecords(s, press({Action::Down}));
	PT_CHECK(s.cursor == 1 && r.sounds == std::vector<std::uint16_t>{apps::kRecordsSound});
	r = apps::stepRecords(s, press({Action::Confirm}));
	PT_CHECK(s.page == 11 && !r.closed && r.sounds.size() == 1);
	r = apps::stepRecords(s, press({Action::Down}));
	PT_CHECK(s.page == 11 && s.cursor == 1 && r.sounds.empty());
	r = apps::stepRecords(s, press({Action::Cancel}));
	PT_CHECK(!s.page && !r.closed && r.sounds.size() == 1);
	for (int i = 0; i < 5; ++i) {
		(void)apps::stepRecords(s, press({Action::Down}));
	}
	PT_CHECK(s.cursor == 3);  // the way out
	r = apps::stepRecords(s, press({Action::Confirm}));
	PT_CHECK(r.closed && r.sounds.size() == 1);
	apps::RecordsScreen b = apps::openRecords(0);
	PT_CHECK(apps::stepRecords(b, press({Action::Cancel})).closed);
}

// The Tower's best streaks from the frontier's even u16s; the game's records, the average, the contests' sum and
// percentage; each capped.
void values() {
	std::array<std::uint16_t, 10> frontier{};
	frontier[0] = 12;
	frontier[8] = 10050;
	std::vector<std::uint32_t> records(0x60, 0);
	records[0x1D] = 50;
	records[0xF] = 6;
	records[0x29] = 1234567;
	records[9] = 31;
	records[0x5C] = 3;
	records[0x5D] = 1;
	records[0x5A] = 5;
	records[0x5B] = 3;
	records[0x5E] = 70000;
	PT_CHECK(apps::ownRecord(0, frontier, records) == 12 && apps::ownRecord(4, frontier, records) == 9999);
	PT_CHECK(apps::ownRecord(5, frontier, records) == 7);  // 50 / 6 is 8, capped at 7
	PT_CHECK(apps::ownRecord(6, frontier, records) == 999999 && apps::ownRecord(7, frontier, records) == 31);
	PT_CHECK(apps::ownRecord(10, frontier, records) == 4 && apps::ownRecord(11, frontier, records) == 50);
	PT_CHECK(apps::ownRecord(12, frontier, records) == 65535);
	records[0xF] = 0;
	records[0x5A] = records[0x5B] = 0;
	PT_CHECK(apps::ownRecord(5, frontier, records) == 0 && apps::ownRecord(11, frontier, records) == 0);
}

// On the player's ROM: the art reads, the menu and a page draw over a clear field, and the screen in play opens with
// 437's operand, takes the presses and closes it.
void inPlay() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("records_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readRecordsArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::fprintf(stderr, "%s\n", art.error().message.c_str());
		return;
	}
	const auto alpha = [](const render::Picture &p, std::size_t x, std::size_t y) {
		return p.rgba[(y * p.extent.width + x) * render::kRgbaBytes + render::kAlpha];
	};
	apps::RecordsScreen s = apps::openRecords(0);
	const render::Picture menu = apps::recordsPicture(*art, s, {});
	// The menu's window from (24, 0), the field clear right of it, the message box below.
	PT_CHECK(alpha(menu, 100, 60) != 0 && alpha(menu, 250, 60) == 0 && alpha(menu, 100, 160) != 0);
	s.page = 0;
	const render::Picture page = apps::recordsPicture(*art, s, {});
	PT_CHECK(alpha(page, 100, 60) != 0 && page.rgba != menu.rgba);

	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 3;
	options.scripts.recordsScreen = std::uint8_t{1};
	auto game = apps::Game::create(*image, options);
	auto play = apps::RecordsPlay::create(tree);
	PT_CHECK(game && play);
	if (!game || !play) {
		return;
	}
	apps::Game &g = **game;
	PT_CHECK(play->step(g, {}) && play->open());
	PT_CHECK(play->step(g, press({Action::Confirm})) && g.scripts().recordsScreen);  // a page
	PT_CHECK(play->step(g, press({Action::Cancel})) && play->open());               // back to the menu
	PT_CHECK(play->step(g, press({Action::Cancel})) && !play->open() && !g.scripts().recordsScreen);
	PT_CHECK(!play->step(g, {}));

	// 473's streaks: the page is the whole screen, the multi rooms' differs in its title and names; A closes it.
	auto towerArt = apps::readTowerArt(tree);
	PT_CHECK(towerArt.has_value());
	if (!towerArt) {
		return;
	}
	const render::Picture rooms0 = apps::towerPicture(*towerArt, {0}, {});
	const render::Picture rooms1 = apps::towerPicture(*towerArt, {1}, {});
	PT_CHECK(alpha(rooms0, 0, 0) != 0 && alpha(rooms0, 255, 191) != 0 && rooms0.rgba != rooms1.rgba);
	options.scripts.recordsScreen.reset();
	options.scripts.towerRecord = script::TowerRecord{0, 1};
	auto towerGame = apps::Game::create(*image, options);
	auto tower = apps::TowerRecordPlay::create(tree);
	PT_CHECK(towerGame && tower);
	if (!towerGame || !tower) {
		return;
	}
	apps::Game &t = **towerGame;
	PT_CHECK(tower->step(t, {}) && tower->open());
	PT_CHECK(tower->step(t, press({Action::Down})) && tower->open() && tower->sounds().empty());
	PT_CHECK(tower->step(t, press({Action::Confirm})) && !tower->open() && !t.scripts().towerRecord);
	PT_CHECK(tower->sounds() == std::vector<std::uint16_t>{apps::kTowerSound});
}

// 473's rooms: B 0 the single (u16s 0, 1) and double (2, 3) rooms, B 1 the multi (4, 5) and link (6, 7).
void towerRooms() {
	const std::array<std::uint16_t, 10> frontier{10, 11, 12, 13, 14, 15, 16, 17, 18, 19};
	const apps::TowerStreaks a = apps::towerStreaks({0}, frontier), b = apps::towerStreaks({1}, frontier);
	PT_CHECK(a.best[0] == 10 && a.previous[0] == 11 && a.best[1] == 12 && a.previous[1] == 13);
	PT_CHECK(b.best[0] == 14 && b.previous[0] == 15 && b.best[1] == 16 && b.previous[1] == 17);
}

}  // namespace

int main() {
	menus();
	moves();
	values();
	towerRooms();
	inPlay();
	return test::finish("records_screen_test");
}
