// Trainer sight beside the companion in play (battle-doubles.md, Command 229 under the companion; trainer-sight.md).
#include <algorithm>
#include <cstdio>

#include "apps/play.h"
#include "rom_fixture.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {

// Beside the companion (battle-doubles.md, Command 229 under the companion): in Eterna Forest (zone 203), at (38, 67)
// between trainer 201 (looking right) and 204 (looking left), with Cheryl walking with the player, both see the
// player and the battle is a multi one beside her, played to its end; with 204 beaten, 201 alone fights a single
// battle.
void companionPair(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kForest = 203, kPartnerVariable = 0x403F, kCheryl = 608, kSecond = 204;
	constexpr std::int32_t kX = 38, kZ = 67;
	constexpr int kFrames = 3000, kPressEvery = 8, kTurns = 100;
	sim::battle::Battler member;  // as doublesThrough's
	member.species = 387;
	member.level = 30;
	member.attack = member.defence = member.spAttack = member.spDefence = 60;
	member.speed = 40;
	member.hp = member.maxHp = 90;
	member.moves = {33, 110, 0, 0};
	member.pp = {42, 40, 0, 0};
	member.ppUps = {1, 0, 0, 0};
	for (const bool beaten : {false, true}) {
		apps::PlayOptions options = base;
		options.party = {member, member, member};
		options.zone = kForest;
		options.at = std::array<std::int32_t, 2>{kX, kZ};
		options.facing = sim::Facing::Left;
		PT_CHECK(script::setFlag(options.scripts, script::kCompanionFlag, true).has_value());
		PT_CHECK(script::setVariable(options.scripts, kPartnerVariable, kCheryl).has_value());
		PT_CHECK(script::setFlag(options.scripts, sim::kFirstBeatenFlag + kSecond, beaten).has_value());
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		int sightings = 0, frame = 0;
		for (; frame < kFrames && !g.battle() && !g.doubles(); ++frame) {
			auto stepped = g.step({}, frame % kPressEvery == 0);
			PT_CHECK(stepped.has_value());
			if (!stepped) {
				std::fprintf(stderr, "play_test: companion pair: %s\n", stepped.error().message.c_str());
				break;
			}
			sightings = std::max(sightings, int{g.scripts().sightings[0].has_value()} +
			                                    int{g.scripts().sightings[1].has_value()});
		}
		std::printf("play_test: companion pair%s: %d seen, battle at %d (%s)\n", beaten ? " (204 beaten)" : "",
		            sightings, frame, g.doubles() ? "multi" : g.battle() ? "single" : "none");
		PT_CHECK(sightings == (beaten ? 1 : 2));
		PT_CHECK(beaten ? g.battle() && !g.doubles() : g.doubles() && g.doubles()->multi);
		if (beaten || !g.doubles())
			continue;
		int turns = 0;
		for (; turns < kTurns && g.doubles(); ++turns) {
			const auto &d = *g.doubles();
			if (d.replacing != sim::battle::kNoBattler) {
				PT_CHECK(g.replaceDouble(static_cast<std::uint8_t>(1 + turns % 2)).has_value());
				continue;
			}
			const std::uint8_t foe = d.battlers[1].hp > 0 ? 1 : 3;
			auto turn = g.chooseDouble({sim::battle::Choice{0, foe}, sim::battle::Choice{0, foe}});
			PT_CHECK(turn.has_value());
			if (!turn) {
				std::fprintf(stderr, "play_test: companion pair: %s\n", turn.error().message.c_str());
				break;
			}
		}
		std::printf("play_test: companion pair: multi played %d turns, %s\n", turns,
		            g.doubles() ? "not over" : g.wild().last == sim::wild::Outcome::Won ? "won" : "not won");
		PT_CHECK(!g.doubles() && g.wild().last == sim::wild::Outcome::Won);
		PT_CHECK(g.scripts().battleResult == script::battleEnd::kWon);
		// After it the party is whole again (field_companion_heal.py).
		for (const sim::battle::Battler &b : g.wild().party) {
			PT_CHECK(b.hp == b.maxHp && b.status == 0 && b.pp[0] == member.pp[0] && b.pp[1] == member.pp[1]);
		}
	}
}

}  // namespace pt::play_test
