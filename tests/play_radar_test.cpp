// The Poké Radar in play (docs/re/encounters.md, The Poké Radar).
#include <algorithm>
#include <cstdio>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "assets/zone.h"
#include "play.h"
#include "rom_fixture.h"

namespace pt::play_test {

// The three looks of a patch (sim::radar::Shake), each as long as its shake.
void patchLooks(const rom::Image &image) {
	const fs::Tree tree(image);
	for (std::size_t look = 0; look < apps::kPatchLooks.size(); ++look) {
		const auto patch =
			assets::loadPosedModel(tree, nullptr, apps::kSurfArchive, apps::kPatchModel, apps::kPatchLooks[look]);
		PT_CHECK(patch.has_value() && !patch->batches.empty() && patch->notes.empty());
		if (!patch) {
			std::fprintf(stderr, "play_test: a patch's look: %s\n", patch.error().message.c_str());
			continue;
		}
		std::size_t groups = 0;
		for (const assets::ZoneBatch &b : patch->batches) {
			groups = std::max<std::size_t>(groups, b.group.value_or(0) + 1);
		}
		PT_CHECK(groups >= sim::radar::kShakeSteps[look]);
	}
}

// USE on Route 201's grass, as encounter_radar.py's `told` and `step`: at 49 steps a script says that one is missing;
// at 50 the one patch of the seed shakes and holds the player for 80 frames, and a step onto it begins a battle.
void pokeRadar(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoute = 342, kNotCharged = 0x230A;
	constexpr std::int32_t kX = 116, kZ = 854;
	constexpr std::uint32_t kPatchRight = 0x0000A715;
	constexpr int kShake = 80, kFrames = 200;
	apps::PlayOptions options = base;
	options.zone = kRoute;
	options.at = std::array<std::int32_t, 2>{kX, kZ};
	options.facing = sim::Facing::Right;
	sim::battle::Battler member;
	member.species = 393;
	member.level = 6;
	member.hp = member.maxHp = 23;
	options.party = {member};
	patchLooks(image);
	options.radar.charge = sim::radar::kFullCharge - 1;
	auto early = apps::Game::create(image, options);
	PT_CHECK(early.has_value());
	if (!early) {
		return;
	}
	const auto used = (*early)->useRadar();
	PT_CHECK(used.has_value() && (*early)->scripts().number == kNotCharged && !(*early)->idle());
	if (!used) {
		std::fprintf(stderr, "play_test: the Poké Radar: %s\n", used.error().message.c_str());
	}
	PT_CHECK((*early)->wild().radar.charge == sim::radar::kFullCharge - 1);
	bool told = false;
	for (int frame = 0; frame < kFrames && !told; ++frame) {
		PT_CHECK((*early)->step({}).has_value());
		told = (*early)->scripts().message.has_value();
	}
	PT_CHECK(told);

	options.radar.charge = sim::radar::kFullCharge;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	PT_CHECK(g.checkRadar() == sim::fishing::Check::Allowed);
	g.pin({.field = kPatchRight});
	PT_CHECK(g.useRadar().has_value());
	const sim::radar::Radar &radar = g.wild().radar;
	PT_CHECK(radar.active && radar.charge == 0);
	PT_CHECK(std::ranges::count(radar.patches, true, &sim::radar::Patch::counts) == 1);
	PT_CHECK(sim::radar::patchAt(radar, kX + 1, kZ).has_value());
	int held = 0;
	while (g.wild().radar.shaking != 0 && held < kFrames) {
		PT_CHECK(g.step({.dx = 1}).has_value());
		++held;
		PT_CHECK(g.state().x == kX && g.state().motion == sim::Motion::Stand);
	}
	PT_CHECK(held == kShake);
	for (int frame = 0; frame < kFrames && !g.battle(); ++frame) {
		const auto stepped = g.step({.dx = 1});
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::fprintf(stderr, "play_test: a step onto a patch: %s\n", stepped.error().message.c_str());
			break;
		}
	}
	PT_CHECK(g.battle() && g.wild().onPatch && g.wild().radar.chain.length == 1 && g.state().x == kX + 1);
}

}  // namespace pt::play_test
