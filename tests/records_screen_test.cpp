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
#include "apps/records_screen_frontier.h"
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

	// 712: the Castle's page opens and B closes it; A 3 at the Castle closes at once.
	options.scripts.towerRecord.reset();
	options.scripts.frontierRecord = script::FrontierRecord{0, 4, 1};
	auto frontierGame = apps::Game::create(*image, options);
	auto frontier = apps::FrontierRecordPlay::create(tree);
	PT_CHECK(frontierGame && frontier);
	if (!frontierGame || !frontier) {
		return;
	}
	apps::Game &f = **frontierGame;
	PT_CHECK(frontier->step(f, {}) && frontier->open());
	PT_CHECK(frontier->step(f, press({Action::Cancel})) && !frontier->open() && !f.scripts().frontierRecord);
	PT_CHECK(frontier->sounds() == std::vector<std::uint16_t>{apps::kFrontierSound});
	options.scripts.frontierRecord = script::FrontierRecord{3, 4, 1};
	auto unexplained = apps::Game::create(*image, options);
	PT_CHECK(unexplained.has_value());
	if (unexplained) {
		PT_CHECK(!frontier->step(**unexplained, {}) && !(*unexplained)->scripts().frontierRecord);
	}
}

// 712's pages: B picks the facility (0, 6, 7 and above the Arcade), A 3 only the Tower's; each page's numbers come
// from its records by id, as records_frontier_values.py showed them.
void frontierPages() {
	using apps::Facility;
	PT_CHECK(apps::frontierPage(0, 1, 0)->facility == Facility::Tower);
	PT_CHECK(apps::frontierPage(0, 2, 0)->facility == Facility::Factory);
	PT_CHECK(apps::frontierPage(0, 3, 0)->facility == Facility::Factory);
	PT_CHECK(apps::frontierPage(0, 4, 0)->facility == Facility::Castle);
	PT_CHECK(apps::frontierPage(0, 5, 0)->facility == Facility::Hall);
	PT_CHECK(apps::frontierPage(0, 0, 0)->facility == Facility::Arcade && !apps::frontierPage(0, 0, 0)->arcadeWindows);
	PT_CHECK(apps::frontierPage(0, 6, 0)->arcadeWindows && apps::frontierPage(0, 9, 0)->facility == Facility::Arcade);
	PT_CHECK(apps::frontierPage(3, 1, 0) && !apps::frontierPage(3, 2, 0) && !apps::frontierPage(4, 1, 0));

	std::array<std::uint16_t, 100> records{};
	for (std::size_t id = 0; id < records.size(); ++id) {
		records[id] = static_cast<std::uint16_t>(1000 + id);
	}
	records[0x24] = 1;  // the Hall's single species
	const auto numbers = [&](std::uint8_t a, std::uint8_t b) {
		return apps::frontierShown(*apps::frontierPage(a, b, 1), records).numbers;
	};
	using N = std::vector<std::uint32_t>;
	PT_CHECK((numbers(0, 1) == N{1001, 1000}));
	PT_CHECK((numbers(2, 1) == N{1005, 1004, 1007, 1006} && numbers(3, 1) == N{1007, 1006, 1007, 1006}));
	PT_CHECK((numbers(0, 2) == N{1011, 1013, 1010, 1012, 1015, 1017, 1014, 1016}));
	PT_CHECK((numbers(2, 2) == N{1027, 1029, 1026, 1028, 1031, 1033, 1030, 1032}));
	PT_CHECK((numbers(0, 4) == N{1071, 1072, 1070, 1074} && numbers(1, 4) == N{1079, 1080, 1078, 1082}));
	PT_CHECK((numbers(0, 5) == N{1035, 0} && numbers(2, 5) == N{0, 0}));
	PT_CHECK((numbers(0, 6) == N{1095, 1094} && numbers(1, 0) == N{1097, 1096}));
	for (std::uint8_t a = 0; a < 3; ++a) {
		for (std::uint8_t b = 0; b < 7; ++b) {
			const auto page = apps::frontierPage(a, b, 1);
			PT_CHECK(apps::frontierShown(*page, records).numbers.size() == apps::frontierNumbers(*page));
		}
	}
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
	frontierPages();
	inPlay();
	return test::finish("records_screen_test");
}
