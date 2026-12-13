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

}  // namespace pt::play_test
