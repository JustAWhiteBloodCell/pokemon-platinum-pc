// What is left of the clerk's message once their script is over (script-commands/000-099.md, Command 53): with PT_ROM, a
// mart's clerk talked to until the shop opens, and that script then ended in a zone whose level script waits and before
// a trainer who looks at the player; after a shop, and as after a 53 with none, also where a signboard was read before. What a save made there holds.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>

#include "apps/play.h"
#include "formats/save.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "script/state.h"
#include "sim/new_game.h"

using namespace pt;

namespace {

// A new game's save file, for a play that can save.
void givenSave(const rom::Image &image, apps::PlayOptions &options) {
	constexpr std::uint16_t kCapitalA = 0x12B;
	const auto tables = sim::new_game::readRomTables(fs::Tree(image));
	auto file = tables ? sim::new_game::newGameFile(*tables, {}, {.name = {kCapitalA}}) : std::unexpected(tables.error());
	const auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (save) {
		PT_CHECK(apps::startFromSave(*save, options).has_value());
		options.saveFile = std::move(*file);
	}
}

constexpr int kTalkFrames = 400, kPressEvery = 8, kEndFrames = 60;

// Pastoria City's mart, before the clerk at 3,5, over the counter.
std::optional<script::ScriptState> atTheOpenMart(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kMart = 121;
	options.zone = kMart;
	options.at = std::array<std::int32_t, 2>{3, 7};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	for (int k = 0; game && k < kTalkFrames; ++k) {
		PT_CHECK((*game)->step({}, k % kPressEvery == 0, false).has_value());
		if ((*game)->scripts().shop) {
			// 53 has run: the window is closed, its picture still there.
			PT_CHECK(!(*game)->scripts().windowOpen && (*game)->scripts().message && (*game)->box().shown);
			const auto bytes = (*game)->saveBytes();
			const auto save = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
			apps::PlayOptions next = options;
			if (!save) {
				std::fprintf(stderr, "mart_box_test: %s\n", save.error().message.c_str());
			}
			PT_CHECK(save && apps::startFromSave(*save, next).has_value() && !next.scripts.message);
			return (*game)->scripts();
		}
	}
	PT_CHECK(false);
	return std::nullopt;
}

// The clerk's script ends where `options` puts the player; then the field starts script `number` by itself.
void goesOn(const rom::Image &image, apps::PlayOptions options, const script::ScriptState &open, bool shop, std::uint16_t number,
			bool signRead = false) {
	options.scripts.contexts = open.contexts;
	options.scripts.message = open.message;
	options.scripts.windowOpen = open.windowOpen;
	options.scripts.shop = shop ? open.shop : std::nullopt;
	if (signRead) {
		// 56's close leaves the board built (script-commands/000-099.md, Signboards).
		options.scripts.board = script::Board{0, 1, script::boardRequest::kNone, 0, false};
	}
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &game = **made;
	if (shop) {
		PT_CHECK(game.step({}).has_value() && game.box().shown);
		game.closeShop();
		PT_CHECK(!game.box().shown && !game.scripts().message);
		// A state kept here loads: its box is its scripts' message.
		PT_CHECK(game.load(game.save()).has_value());
	}
	bool ended = false;
	for (int k = 0; k < kEndFrames; ++k) {
		PT_CHECK(game.step({}).has_value());
		if (!ended && game.scripts().contexts.empty()) {
			ended = true;
			PT_CHECK(!game.box().shown && !game.scripts().message);
		} else if (ended && !game.scripts().contexts.empty()) {
			PT_CHECK(game.scripts().number == number && game.scriptError().empty());
			return;
		}
	}
	std::fprintf(stderr, "mart_box_test: zone %u, shop %d: ended %d, script %u did not start\n", game.state().zone, shop, ended, number);
	PT_CHECK(false);
}

void all(const char *rom) {
	const auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.party = {{.species = 387, .level = 6, .defence = 90, .speed = 40, .spDefence = 90, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	apps::PlayOptions saved;
	saved.rules = options.rules;
	givenSave(*image, saved);
	const auto open = atTheOpenMart(*image, saved);
	if (!open) {
		return;
	}
	for (const bool shop : {true, false}) {
		// Sandgem Town's row: script 3 on an idle frame while its variable is 1 (field-movement.md, Level scripts).
		constexpr std::uint16_t kRowZone = 418, kRowVariable = 0x4071, kRowScript = 3;
		apps::PlayOptions row = options;
		row.zone = kRowZone;
		PT_CHECK(script::setVariable(row.scripts, kRowVariable, 1).has_value());
		goesOn(*image, row, *open, shop, kRowScript);
		// Route 218's trainer at 80,753 looks down, 4 tiles far.
		constexpr std::uint16_t kRoute218 = 388;
		apps::PlayOptions seen = options;
		seen.zone = kRoute218;
		seen.at = std::array<std::int32_t, 2>{80, 755};
		goesOn(*image, seen, *open, shop, sim::kSightScript);
		goesOn(*image, seen, *open, shop, sim::kSightScript, true);
	}
	// A state kept by a play that left the box there: a step frees it.
	apps::PlayOptions stuck = options;
	stuck.zone = 418;
	stuck.scripts.message = open->message;
	auto game = apps::Game::create(*image, stuck);
	PT_CHECK(game && (*game)->step({}).has_value() && !(*game)->box().shown && !(*game)->scripts().message);
}

}  // namespace

int main() {
	if (const char *rom = std::getenv("PT_ROM")) {
		all(rom);
	}
	return test::failures == 0 ? 0 : 1;
}
