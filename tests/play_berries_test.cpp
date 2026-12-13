// The berry patches in play: kept from the save and back, read by the scripts, and changed as they ask
// (docs/design/berries.md, Commands).

#include <algorithm>
#include <cstdio>

#include "apps/play.h"
#include "rom_fixture.h"
#include "sim/berries.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

namespace fb = formats::berries;

// Records read, an unreadable one kept as saved; the scripts' view of a patch; the pick, the mulch and the planting.
void gardenKept() {
	fb::PatchRecords records{};
	records[fb::kPatchBytes * 2] = 3;  // patch 2: berry 3 at stage 4 with 7 ready, moisture 60, mulch 2
	records[fb::kPatchBytes * 2 + 1] = 4;
	records[fb::kPatchBytes * 2 + 8] = 7;
	records[fb::kPatchBytes * 2 + 0xA] = 60;
	records[fb::kPatchBytes * 2 + 0xC] = 2;
	records[fb::kPatchBytes * 120] = 108;  // patch 120: berry 108, as a new game leaves it, no berry
	records[fb::kPatchBytes * 120 + 1] = 5;
	apps::Garden g = apps::gardenOf(records);
	PT_CHECK(!g.unread[2] && g.unread[120] && g.patches[2].berry == 3 && g.patches[120] == fb::Patch{});
	PT_CHECK(apps::gardenRecords(g, records) == records);
	PT_CHECK(apps::treeOf(g, 2) == (script::BerryTree{3, 4, 2, 60, 7}) && !apps::treeOf(g, 120) && !apps::treeOf(g, 128));
	fb::GrowthTable growth{};
	growth.fill(fb::Growth{3, 15, 1});
	script::ScriptState s;
	s.berriesPicked = true;
	s.mulchLaid = 1;
	s.berriesPlanted = {5};
	PT_CHECK(apps::takeTreeChanges(g, s, 2, growth).has_value());
	PT_CHECK(g.patches[2].berry == 5 && g.patches[2].stage == sim::berries::kStagePlanted && g.patches[2].mulch == 1);
	PT_CHECK(g.patches[2].berries == 0 && g.patches[2].active && !s.berriesPicked && !s.mulchLaid && s.berriesPlanted.empty());
	s.berriesPicked = true;
	PT_CHECK(apps::takeTreeChanges(g, s, 2, growth) && g.patches[2] == fb::Patch{});
	s.mulchLaid = 3;
	PT_CHECK(apps::takeTreeChanges(g, s, 120, growth) && !g.unread[120] && g.patches[120].mulch == 3);
	s.mulchLaid = 3;
	PT_CHECK(!apps::takeTreeChanges(g, s, std::nullopt, growth));
	script::ScriptState none;
	PT_CHECK(apps::takeTreeChanges(g, none, std::nullopt, growth).has_value());
	// 649's Poffins go to the case's first free slots; none free is an error.
	apps::PoffinCase poffins = apps::emptyPoffinCase();
	poffins[0] = 3;
	script::ScriptState made;
	made.poffinsMade = {{5, 10, 20, 0, 0, 0, 7, 0}, {6, 0, 9, 0, 0, 0, 1, 0}};
	PT_CHECK(apps::takePoffins(poffins, made) && made.poffinsMade.empty() && formats::poffinsIn(poffins) == 3);
	PT_CHECK(poffins[8] == 5 && poffins[9] == 10 && poffins[16] == 6 && poffins[24] == formats::kNoPoffin);
	poffins.fill(0);
	made.poffinsMade = {{5, 10, 20, 0, 0, 0, 7, 0}};
	PT_CHECK(!apps::takePoffins(poffins, made));
}

// A new game starts with overlay 57's patches; a save's patches are kept and written back.
void gardenStarts(const rom::Image &image, const apps::PlayOptions &base) {
	auto fresh = apps::Game::create(image, base);
	PT_CHECK(fresh.has_value());
	if (!fresh) {
		return;
	}
	const fb::Patch &first = (*fresh)->garden().patches[0];
	PT_CHECK(first.berry == 7 && first.stage == fb::kLastStage && first.berries == 1 && !first.active);
	PT_CHECK((*fresh)->garden().patches[fb::kStartingPatches] == fb::Patch{});
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.name.fill(0xFFFF);
	save.patchRecords[fb::kPatchBytes * 4] = 9;
	save.patchRecords[fb::kPatchBytes * 4 + 1] = 2;
	save.patchRecords[fb::kPatchBytes * 125] = 200;  // unreadable: kept
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	PT_CHECK((*game)->garden().patches[4].berry == 9 && (*game)->garden().patches[0] == fb::Patch{});
	PT_CHECK((*game)->liveSave().patchRecords == save.patchRecords);
	std::printf("play_test: the berry patches: the new game's first holds berry %u\n", first.berry);
}

// The clock ticks from the save's record as the counted frames move the RTC (tools/harness/berry_clock.py): whole
// minutes grow an active patch, a new day clears the daily flags, and the garden and clock are in play's saved state.
void clockTicks(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.name.fill(0xFFFF);
	save.clock = {true, {26, 1, 1, 4, 12, 0, 0}, 9497};
	const std::size_t at = fb::kPatchBytes * 4;  // patch 4: berry 9 at stage 2, 10 minutes left, active
	save.patchRecords[at] = 9;
	save.patchRecords[at + 1] = 2;
	save.patchRecords[at + 2] = 10;
	save.patchRecords[at + 0xA] = 100;
	save.patchRecords[at + 0xB] = 5;
	save.patchRecords[at + 0xD] = 1;
	save.flags[sim::clock::kFirstDailyFlag / 8] |= 1;
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	const auto steps = [&](int n) {
		for (int i = 0; i < n; ++i) {
			PT_CHECK(g.step(sim::FieldInput{}).has_value());
		}
	};
	const auto frames = [&](std::uint64_t n) {
		for (std::uint64_t i = 0; i < n; ++i) {
			g.countFrame();
		}
	};
	steps(8);
	PT_CHECK(g.garden().patches[4].minutesLeft == 10 && g.clock().last.minute == 0);
	frames(19745);  // 330 s of DS frames: 12:05:30
	steps(8);
	PT_CHECK(g.garden().patches[4].minutesLeft == 5 && (g.clock().last == sim::clock::Moment{26, 1, 1, 4, 12, 5, 30}));
	PT_CHECK(script::flag(g.scripts(), sim::clock::kFirstDailyFlag) == true);
	frames(std::uint64_t{86400} * 33513982 / 560190 + 2);  // a day on
	steps(2);
	PT_CHECK(g.clock().days == 9498 && script::flag(g.scripts(), sim::clock::kFirstDailyFlag) == false);
	PT_CHECK(g.liveSave().clock.days == 9498 && g.liveSave().clock.reading[2] == 2);
	auto other = apps::Game::create(image, options);
	PT_CHECK(other && (*other)->load(g.save()).has_value());
	PT_CHECK(other && (*other)->garden() == g.garden() && (*other)->clock() == g.clock());
}

// 702's counts from the save (script-commands/700-799.md, Command 702): the Pokédex past 482 outside the skipped 11, a
// section 23 value at an even index, and section 12's word's low 20 bits.
void starsCounted() {
	sim::wild::DexBits caught{}, seen{};
	std::array<std::uint16_t, 10> values{};
	PT_CHECK(apps::savedStars(caught, seen, values, 0) == 0);
	for (std::size_t bit = 0; bit < 493; ++bit) {  // species bit + 1
		if (bit + 1 != 151 && bit + 1 != 493) {
			caught[bit / 8] = static_cast<std::uint8_t>(caught[bit / 8] | 1u << bit % 8);
		}
	}
	PT_CHECK(apps::savedStars(caught, seen, values, 0) == 0);  // caught but not seen
	seen = caught;
	PT_CHECK(apps::savedStars(caught, seen, values, 0) == 1);
	caught[0] = static_cast<std::uint8_t>(caught[0] & ~1);  // species 1 missing: 481
	values[1] = 100;
	PT_CHECK(apps::savedStars(caught, seen, values, 49 | 0xFFF00000u) == 0);
	values[8] = 100;
	PT_CHECK(apps::savedStars(caught, seen, values, 50) == 2 && apps::savedStars({}, {}, {}, 0) == 0);
}

}  // namespace pt::play_test
