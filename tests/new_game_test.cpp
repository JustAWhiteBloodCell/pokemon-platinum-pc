// A new game's save (docs/re/new-game.md): the seeds, the day count, the twister, refusals, and with PT_ROM and
// PT_NEWGAME (the directory of the dumps tools/harness/save_new_game.py writes for runs newgame1 and newgame2) both blocks
// of both runs byte for byte against the game.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "formats/save.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/new_game.h"
#include "sim/rng.h"

using namespace pt;

namespace {

// The inputs of harness run newgame1: the clock fixed at 2026-01-01 12:00:00 when the title state was saved.
sim::new_game::NewGame run1() {
	sim::new_game::NewGame g;
	g.name = {0x12B, 0x12B, 0x12B, 0x12B, 0x12B, 0x12B, 0x12B, 0xFFFF};  // A typed until full
	g.rivalName = g.name;
	g.firmware.mac = {0x00, 0x09, 0xBF, 0x12, 0x34, 0x56};
	g.firmware.birthMonth = 6;
	g.firmware.birthDay = 23;
	g.start = {.year = 26, .month = 1, .day = 1, .weekday = 4, .hour = 12, .minute = 0, .second = 42};
	g.startFrames = 2421;
	g.section12Frames = 2423;
	g.section20Key = 0x0A08;
	g.afterIntro = {.year = 26, .month = 1, .day = 1, .weekday = 4, .hour = 12, .minute = 4, .second = 33};
	g.afterIntroFrames = 16066;
	g.onlineId = {0x19, 0x0E, 0x00, 0x00, 0xE6, 0x32, 0x7E, 0xB7, 0xBF, 0xDF, 0xD4, 0x3A};
	return g;
}

// Run newgame2: the clock fixed at 2031-07-19 15:43:27, and 37 frames more at the title.
sim::new_game::NewGame run2() {
	sim::new_game::NewGame g = run1();
	g.start = {.year = 31, .month = 7, .day = 19, .weekday = 6, .hour = 15, .minute = 44, .second = 10};
	g.startFrames = 2459;
	g.section12Frames = 2461;
	g.section20Key = 0x2E2E;
	g.afterIntro = {.year = 31, .month = 7, .day = 19, .weekday = 6, .hour = 15, .minute = 48, .second = 0};
	g.afterIntroFrames = 16104;
	g.onlineId = {0x19, 0x0E, 0x00, 0x00, 0xE6, 0x32, 0x7E, 0xB7, 0x3A, 0xB4, 0xD3, 0x5E};
	return g;
}

void seeds() {
	const sim::new_game::NewGame g = run1();
	PT_CHECK(sim::new_game::reseed(g.start, g.startFrames) == 722209167u);
	PT_CHECK(sim::new_game::reseed(g.afterIntro, g.afterIntroFrames) == 638336732u);
	PT_CHECK(sim::new_game::reseed(run2().start, run2().startFrames) == 3138324922u);
	PT_CHECK(sim::new_game::reseed(run2().afterIntro, run2().afterIntroFrames) == 3037675271u);
	sim::Twister reference(5489);  // MT19937's own test seed
	PT_CHECK(reference.next() == 3499211612u);
	sim::Twister after(638336732u);
	PT_CHECK(after.next() == 0x2BC290ECu && after.next() == 0xA6AFAB3Au);  // section 17's seed, then the trainer id
}

void days() {
	PT_CHECK(sim::new_game::dayCount({.year = 0, .month = 1, .day = 1}) == 0u);
	PT_CHECK(sim::new_game::dayCount({.year = 0, .month = 3, .day = 1}) == 60u);  // 2000 is a leap year
	PT_CHECK(sim::new_game::dayCount({.year = 26, .month = 1, .day = 1, .weekday = 4}) == 9497u);
	PT_CHECK(sim::new_game::dayCount({.year = 31, .month = 7, .day = 19, .weekday = 6}) == 11522u);
	PT_CHECK(!sim::new_game::dayCount({.year = 100}).has_value());
	PT_CHECK(!sim::new_game::dayCount({.year = 1, .month = 13, .day = 1}).has_value());
	PT_CHECK(!sim::new_game::dayCount({.year = 1, .month = 1, .day = 32}).has_value());
	PT_CHECK(!sim::new_game::dayCount({.year = 1, .month = 1, .day = 1, .weekday = 7}).has_value());
}

std::vector<std::uint8_t> readFile(const std::string &path) {
	std::ifstream in(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}

void compare(const char *what, const std::vector<std::uint8_t> &ours, const std::vector<std::uint8_t> &game) {
	PT_CHECK(ours.size() == game.size());
	std::size_t differ = 0, first = 0;
	for (std::size_t i = 0; i < std::min(ours.size(), game.size()); ++i) {
		if (ours[i] != game[i] && differ++ == 0) {
			first = i;
		}
	}
	if (differ != 0) {
		std::fprintf(stderr, "new_game_test: %s: %zu bytes differ, first at %#zx (ours %02x, the game's %02x)\n", what,
		             differ, first, ours[first], game[first]);
	}
	PT_CHECK(differ == 0);
}

void againstTheGame() {
	const char *romPath = std::getenv("PT_ROM");
	if (romPath == nullptr) {
		return;
	}
	auto image = rom::Image::load(romPath);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto tables = sim::new_game::readRomTables(tree);
	PT_CHECK(tables.has_value());
	if (!tables) {
		std::fprintf(stderr, "new_game_test: %s\n", tables.error().message.c_str());
		return;
	}
	sim::new_game::NewGame g = run1();
	auto blocks = sim::new_game::newGameBlocks(*tables, g);
	PT_CHECK(blocks.has_value());
	if (!blocks) {
		std::fprintf(stderr, "new_game_test: %s\n", blocks.error().message.c_str());
		return;
	}
	PT_CHECK(blocks->block0.size() == sim::new_game::kBlock0DataSize && blocks->block1.size() == sim::new_game::kBlock1DataSize);

	auto save = formats::readSave(sim::new_game::firstSaveChip(*blocks));
	PT_CHECK(save.has_value());
	if (save) {
		PT_CHECK(save->halves[0] == 1 && save->halves[1] == 1 && save->footers[0].first == 1 && save->footers[1].first == 1);
		PT_CHECK(save->name == g.name && save->rivalName == g.rivalName && save->trainerId == 0xA6AFAB3Au);
		PT_CHECK(save->money == 3000 && save->party.empty() && save->currentBox == 0);
		PT_CHECK(save->playHours == 0 && save->playMinutes == 0 && save->playSeconds == 0);
	}

	// pt_play --new-game's file: the name given, an empty rival's name, the trainer id from the clock.
	auto file = sim::new_game::newGameFile(*tables, {}, {.name = {0x12B, 0x12C}, .girl = true});
	auto fromFile = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(fromFile.has_value());
	if (fromFile) {
		PT_CHECK(fromFile->name[0] == 0x12B && fromFile->name[1] == 0x12C && fromFile->name[2] == 0xFFFF);
		PT_CHECK(fromFile->gender == 1 && fromFile->zone == 415 && fromFile->x == 4 && fromFile->y == 6);
	}
	PT_CHECK(!sim::new_game::newGameFile(*tables, {}, {.name = std::vector<std::uint16_t>(8, 0x12B)}).has_value());

	g.gender = 2;
	PT_CHECK(!sim::new_game::newGameBlocks(*tables, g).has_value());
	g = run1();
	g.afterIntro.month = 0;
	PT_CHECK(!sim::new_game::newGameBlocks(*tables, g).has_value());

	const char *dumps = std::getenv("PT_NEWGAME");
	if (dumps == nullptr) {
		return;
	}
	for (const auto &[name, inputs] : {std::pair{"newgame1", run1()}, std::pair{"newgame2", run2()}}) {
		auto ours = sim::new_game::newGameBlocks(*tables, inputs);
		PT_CHECK(ours.has_value());
		if (!ours) {
			continue;
		}
		const std::string prefix = std::string(dumps) + "/" + name;
		compare((prefix + " block 0").c_str(), ours->block0, readFile(prefix + ".b0"));
		compare((prefix + " block 1").c_str(), ours->block1, readFile(prefix + ".b1"));
	}
}

}  // namespace

int main() {
	seeds();
	days();
	againstTheGame();
	return test::finish("new_game_test");
}
