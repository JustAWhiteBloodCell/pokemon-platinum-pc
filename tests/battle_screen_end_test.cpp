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

	// An ability that ended a status names itself and the status.
	turn.ends = {{.kind = Step::Kind::Cured, .battler = 1, .hp = 15, .cured = sim::battle::kPoisoned}};
	const auto cured = ended(state, turn, state).beats;
	PT_CHECK(shownOf(cured) == (Shown{{K::Line, 718}}) && cured.front().cured == sim::battle::kPoisoned);
	// Leech Seed at Liquid Ooze hurts who it would feed.
	turn.ends = {{.kind = Step::Kind::Seed, .battler = 1, .hp = 13, .gainer = 0, .gainerHp = 20, .oozed = true}};
	const auto oozed = shownOf(ended(state, turn, state).beats);
	PT_CHECK(std::ranges::contains(oozed, std::pair{K::Line, std::uint32_t{720}}) && !std::ranges::contains(oozed, std::pair{K::Line, std::uint32_t{297}}));
	// An uproar wakes one and keeps another awake.
	turn.ends = {{.kind = Step::Kind::Roused, .battler = 1, .hp = 15}, {.kind = Step::Kind::Sleepless, .battler = 0, .hp = 23}, {.kind = Step::Kind::KeptUp, .battler = 1, .hp = 15}};
	PT_CHECK(shownOf(ended(state, turn, state).beats) == (Shown{{K::Line, 306}, {K::Line, 323}, {K::Line, 327}}));
	// Yawn's sleep as it comes, or what keeps it off.
	turn.ends = {{.kind = Step::Kind::Dozes, .battler = 0, .hp = 23}, {.kind = Step::Kind::StaysAwake, .battler = 1, .hp = 15}};
	PT_CHECK(shownOf(ended(state, turn, state).beats) == (Shown{{K::Line, 47}, {K::Line, 330}}));
	turn.ends = {{.kind = Step::Kind::Poison, .battler = 1, .hp = 13}, {.kind = Step::Kind::Burn, .battler = 0, .hp = 18}};

	// With the battle scene OFF the animations and their sounds are left out.
	apps::Pacing still;
	still.move = still.moveNoScene;
	PT_CHECK(shownOf(ended(state, turn, after, std::nullopt, still).beats) ==
			 (Shown{{K::Line, 74}, {K::Drain, 13}, {K::Line, 95}, {K::Drain, 18}}));

	// Sand says its move's name first, then who it hurts; Leech Seed drains, feeds, then has its line.
	turn.ends = {{.kind = Step::Kind::WeatherOn, .weather = 1}, {.kind = Step::Kind::Sand, .battler = 1, .hp = 14},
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

// The steps with a second name or a number in their line, or with a line after the bar.
void named() {
	const auto state = battle(sim::battle::Kind::Wild);
	auto low = state;
	low.battlers[0].hp = 10;
	const auto shown = [&](Step step, apps::BattleScreen *kept = nullptr) {
		sim::battle::Turn turn;
		turn.ends = {step};
		auto after = low;
		after.battlers[step.battler].hp = step.hp;
		apps::BattleScreen s = ended(low, turn, after);
		if (kept != nullptr) {
			*kept = s;
		}
		return shownOf(s.beats);
	};
	const std::uint16_t foe = state.battlers[1].hp;
	PT_CHECK(shown({.kind = Step::Kind::WeatherOn, .hp = 10, .weather = 3}) == (Shown{{K::Line, 801}, {K::Sound, 2044}}));
	PT_CHECK(shown({.kind = Step::Kind::WeatherOff, .hp = 10, .weather = 2}) == (Shown{{K::Line, 809}}));
	PT_CHECK(shown({.kind = Step::Kind::Wish, .hp = 21}) ==
			 (Shown{{K::Line, 533}, {K::Sound, 1956}, {K::Drain, 21}, {K::Line, 184}}));
	PT_CHECK(shown({.kind = Step::Kind::Wish, .battler = 1, .hp = foe}) == (Shown{{K::Line, 534}, {K::Line, 188}}));
	PT_CHECK(shown({.kind = Step::Kind::Roots, .hp = 11}) ==
			 (Shown{{K::Sound, 1908}, {K::Sound, 1908}, {K::Sound, 1999}, {K::Sound, 1908}, {K::Line, 539}, {K::Drain, 11}}));
	apps::BattleScreen s;
	PT_CHECK(shown({.kind = Step::Kind::Hold, .battler = 1, .hp = 14, .move = 250}, &s) ==
			 (Shown{{K::Sound, 2045}, {K::Line, 263}, {K::Drain, 14}}));
	const auto held = std::ranges::find(s.beats, 263, &Beat::entry);
	PT_CHECK(held != s.beats.end() && held->move == 250 && !held->moveFirst && held->side == 1);
	PT_CHECK(shown({.kind = Step::Kind::Hold, .battler = 1, .hp = 14}) == (Shown{{K::Drain, 14}}));  // its move not known
	PT_CHECK(shown({.kind = Step::Kind::LetGo, .hp = 10, .move = 35}) == (Shown{{K::Line, 265}}));
	PT_CHECK(shown({.kind = Step::Kind::DryGain, .hp = 12}, &s) == (Shown{{K::Drain, 12}, {K::Line, 635}}) &&
			 std::ranges::find(s.beats, 635, &Beat::entry)->ability == 87);
	PT_CHECK(shown({.kind = Step::Kind::DryLoss, .hp = 8}) == (Shown{{K::Line, 1090}, {K::Sound, 1790}, {K::Drain, 8}}));
	PT_CHECK(shown({.kind = Step::Kind::Perish, .hp = 10, .count = 3}, &s) == (Shown{{K::Line, 439}}) &&
			 std::ranges::find(s.beats, 439, &Beat::entry)->number == 3);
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
										{K::Line, 73}, {K::Sound, 1979}, {K::Drain, 21}, {K::Enter, 0}, {K::NextFoe, 0}}));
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

// A level's line, its jingle, then the window of what the stats gained and of what they are; a press ends each.
void levels() {
	const auto state = battle(sim::battle::Kind::Wild);
	sim::battle::Turn turn;
	turn.ends = {{.kind = Step::Kind::Poison, .battler = 1, .hp = 0}};
	turn.gains.push_back({.gain = {.experience = 200, .levels = 1, .learnt = {}}, .member = 0});
	turn.gains[0].gain.stats = {{23, 14, 13, 11, 13, 9}, {25, 16, 14, 12, 15, 10}};
	turn.gain = turn.gains[0].gain;
	apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
	s.beats.clear();
	s.growth.emplace();
	for (std::size_t level = 0; level < s.growth->size(); ++level) {
		(*s.growth)[level] = static_cast<std::uint32_t>(level * level * level);
	}
	s.exp = 216;
	apps::playTurn(s, turn, std::nullopt, sim::wild::Outcome::Won, data(), text(), {});
	const auto level = std::ranges::find(s.beats, K::Level, &Beat::kind);
	s.beats.erase(s.beats.begin(), level);
	PT_CHECK(shownOf(s.beats) == (Shown{{K::Level, 0}, {K::Line, 3}, {K::Sound, 1155}, {K::Stats, 0}, {K::Sound, 1500},
										{K::Stats, 0}, {K::Sound, 1500}, {K::Exp, 0}}));
	const auto window = std::ranges::find(s.beats, K::Stats, &Beat::kind);
	PT_CHECK(window != s.beats.end() && window->number == 1 && window->stats == (std::array<std::uint16_t, 6>{2, 2, 1, 1, 2, 1}));
	s.beats.erase(s.beats.begin(), window);
	(void)apps::stepBattleScreen(s, press({Action::Confirm}), {});
	PT_CHECK(!s.beats.empty() && s.beats.front().kind == K::Sound);
	(void)apps::stepBattleScreen(s, {}, {});
	PT_CHECK(!s.beats.empty() && s.beats.front().kind == K::Stats && s.beats.front().number == 0 &&
			 s.beats.front().stats == turn.gain->stats[1]);
}

// What runs out on a side: a screen's line has its move's name first, the others their own words.
void sidesRunOut() {
	const auto state = battle(sim::battle::Kind::Trainer);
	const auto over = [&](std::uint16_t move, std::uint8_t side) {
		sim::battle::Turn turn;
		turn.ends = {{.kind = Step::Kind::Over, .battler = side, .move = move}};
		const auto s = ended(state, turn, state);
		const auto line = std::ranges::find(s.beats, K::Line, &Beat::kind);
		PT_CHECK(line != s.beats.end() && line->moveFirst == (line->entry == 288 || line->entry == 289) &&
				 line->move == (line->moveFirst ? move : 0));
		return line != s.beats.end() ? line->entry : std::uint16_t{0};
	};
	PT_CHECK(over(115, 0) == 288 && over(113, 1) == 289 && over(54, 0) == 288 && over(219, 0) == 203 && over(219, 1) == 204);
	PT_CHECK(over(366, 0) == 1232 && over(366, 1) == 1233 && over(381, 1) == 1086 && over(356, 0) == 1004);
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
	named();
	falls();
	levels();
	sidesRunOut();
	inADouble();
}

}  // namespace pt::battle_screen_test
