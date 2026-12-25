// The turn's end on the screen (docs/design/battle-view.md, The turn's end): each step's line, sound and drain in the
// order the turn gives them, and what a fall there brings.
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "battle_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

namespace {

using K = Beat::Kind;
using Step = sim::battle::Turn::EndStep;
using Shown = std::vector<std::pair<K, std::uint32_t>>;

// The beats that show or sound something: a line's entry, a sound's number, a drain's HP.
Shown shownOf(const std::deque<Beat> &beats) {
	Shown out;
	for (const Beat &b : beats) {
		if (b.kind != K::Wait) {
			out.emplace_back(b.kind, b.kind == K::Line ? b.entry : b.kind == K::Drain ? b.hp : b.kind == K::Sound ? b.number : 0u);
		}
	}
	return out;
}

apps::BattleScreen ended(const sim::battle::BattleState &state, const sim::battle::Turn &turn,
						 const std::optional<sim::battle::BattleState> &after,
						 std::optional<sim::wild::Outcome> outcome = std::nullopt, const apps::Pacing &pacing = {}) {
	apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
	s.beats.clear();
	apps::playTurn(s, turn, after, outcome, data(), text(), pacing);
	return s;
}

void losses() {
	const auto state = battle(sim::battle::Kind::Wild);
	auto after = state;
	after.battlers[0].hp = 18;
	after.battlers[1].hp = 13;
	sim::battle::Turn turn;
	turn.ends = {{.kind = Step::Kind::Poison, .battler = 1, .hp = 13}, {.kind = Step::Kind::Burn, .battler = 0, .hp = 18}};
	apps::BattleScreen s = ended(state, turn, after);
	PT_CHECK(shownOf(s.beats) == (Shown{{K::Line, 74}, {K::Sound, 1979}, {K::Drain, 13}, {K::Line, 95},
										{K::Sound, 2010}, {K::Drain, 18}}));
	PT_CHECK(s.beats[0].side == 1 && s.beats[0].frames == 56 && s.beats[2].frames == 92 && s.beats[3].kind == K::Drain);
	turn.ends = {{.kind = Step::Kind::Ring, .battler = 0, .hp = 23}};
	auto less = state;
	less.battlers[0].hp = 22;
	PT_CHECK(shownOf(ended(less, turn, state).beats) == (Shown{{K::Line, 1030}, {K::Sound, 1956}, {K::Drain, 23}}));
	turn.ends = {{.kind = Step::Kind::Poison, .battler = 1, .hp = 13}, {.kind = Step::Kind::Burn, .battler = 0, .hp = 18}};
	(void)runBeats(s, {});
	PT_CHECK(s.shown.battlers[0].hp == 18 && s.shown.battlers[1].hp == 13 && s.entering[0].empty() && s.entering[1].empty());

	// With the battle scene OFF the animations and their sounds are left out.
	apps::Pacing still;
	still.move = still.moveNoScene;
	PT_CHECK(shownOf(ended(state, turn, after, std::nullopt, still).beats) ==
			 (Shown{{K::Line, 74}, {K::Drain, 13}, {K::Line, 95}, {K::Drain, 18}}));

	// Sand says its move's name first, then who it hurts; Leech Seed drains, feeds, then has its line.
	turn.ends = {{.kind = Step::Kind::SandOn}, {.kind = Step::Kind::Sand, .battler = 1, .hp = 14},
				 {.kind = Step::Kind::Seed, .battler = 1, .hp = 13, .gainer = 0, .gainerHp = 18}};
	auto low = state;
	low.battlers[0].hp = 17;
	s = ended(low, turn, after);
	PT_CHECK(shownOf(s.beats) == (Shown{{K::Line, 805}, {K::Sound, 2022}, {K::Line, 286}, {K::Sound, 1790}, {K::Drain, 14},
										{K::Sound, 2003}, {K::Sound, 1956}, {K::Drain, 13}, {K::Drain, 18}, {K::Line, 297}}));
	const auto hurt = std::ranges::find(s.beats, 286, &Beat::entry);
	PT_CHECK(hurt != s.beats.end() && hurt->moveFirst && hurt->move == 201 && hurt->side == 1);

	// A curse has its animation before its line.
	turn.ends = {{.kind = Step::Kind::Curse, .battler = 0, .hp = 18}};
	after.battlers[1].hp = 15;
	PT_CHECK(shownOf(ended(state, turn, after).beats) ==
			 (Shown{{K::Sound, 1830}, {K::Sound, 1830}, {K::Sound, 1830}, {K::Line, 424}, {K::Drain, 18}}));
}

// A fall there has its cry and line; a trainer's Pokémon's experience shows where the turn has it.
void falls() {
	const auto wild = battle(sim::battle::Kind::Wild);
	sim::battle::Turn turn;
	turn.ends = {{.kind = Step::Kind::Poison, .battler = 1, .hp = 0}};
	turn.gains.push_back({.gain = {.experience = 9, .levels = 0, .learnt = {}}, .member = 0});
	PT_CHECK(shownOf(ended(wild, turn, std::nullopt, sim::wild::Outcome::Won).beats) ==
			 (Shown{{K::Line, 74}, {K::Sound, 1979}, {K::Drain, 0}, {K::Cry, 0}, {K::Line, 31}, {K::Victory, 0}, {K::Line, 1}}));

	const auto trainer = battle(sim::battle::Kind::Trainer);
	auto after = trainer;
	after.battlers[0].hp = 21;
	after.battlers[1] = {.species = 387, .types = {12, 12}, .level = 9, .hp = 29, .maxHp = 29};
	after.enemyMember = 1;
	turn.ends.push_back({.kind = Step::Kind::Gains});
	turn.ends.push_back({.kind = Step::Kind::Poison, .battler = 0, .hp = 21});
	apps::BattleScreen s = ended(trainer, turn, after);
	PT_CHECK(shownOf(s.beats) == (Shown{{K::Line, 75}, {K::Sound, 1979}, {K::Drain, 0}, {K::Cry, 0}, {K::Line, 32}, {K::Line, 1},
										{K::Line, 73}, {K::Sound, 1979}, {K::Drain, 21}, {K::Enter, 0}}));
	// A level's HP shows with the level, and the poison takes its loss from there.
	turn.gains[0].gain.levels = 1;
	turn.gain = turn.gains[0].gain;
	turn.gains[0].gain.experience = turn.gain->experience = 200;
	turn.ends[1] = {.kind = Step::Kind::Gains, .hp = 25, .maxHp = 25};
	turn.ends[2].hp = 22;
	after.battlers[0].hp = 22;
	after.battlers[0].maxHp = 25;
	after.battlers[0].level = 7;
	apps::BattleScreen grown = apps::openBattle(trainer, data(), text(), {});
	grown.beats.clear();
	grown.growth.emplace();
	for (std::size_t level = 0; level < grown.growth->size(); ++level) {
		(*grown.growth)[level] = static_cast<std::uint32_t>(level * level * level);
	}
	grown.exp = 216;
	apps::playTurn(grown, turn, after, std::nullopt, data(), text(), {});
	const auto level = std::ranges::find(grown.beats, K::Level, &Beat::kind);
	PT_CHECK(level != grown.beats.end() && level->hp == 25 && level->number == 25 && grown.shown.battlers[0].maxHp == 23);
	(void)runBeats(grown, {});
	PT_CHECK(grown.shown.battlers[0].hp == 22 && grown.shown.battlers[0].maxHp == 25 && grown.shown.battlers[0].level == 7);
	(void)runBeats(s, {});
	PT_CHECK(s.shown.battlers[0].hp == 21 && s.shown.battlers[1].species == 387 && s.shown.battlers[1].hp == 29);
}

void inADouble() {
	auto state = battle(sim::battle::Kind::Trainer);
	state.count = sim::battle::kDoubleCount;
	state.battlers[2] = state.battlers[0];
	state.battlers[3] = state.battlers[1];
	auto after = state;
	after.battlers[3].hp = 13;
	after.battlers[2].hp = 20;
	sim::battle::Turn turn;
	turn.ends = {{.kind = Step::Kind::Poison, .battler = 3, .hp = 13}, {.kind = Step::Kind::Poison, .battler = 2, .hp = 20}};
	apps::DoubleScreen s = apps::openDouble(state, data());
	apps::playDoubleTurn(s, turn, after, data(), text(), {});
	PT_CHECK(shownOf(s.beats) == (Shown{{K::Line, 75}, {K::Sound, 1979}, {K::Drain, 13}, {K::Line, 73},
										{K::Sound, 1979}, {K::Drain, 20}}));
	PT_CHECK(s.beats[0].side == 3);
}

}  // namespace

void turnsEnd() {
	losses();
	falls();
	inADouble();
}

}  // namespace pt::battle_screen_test
