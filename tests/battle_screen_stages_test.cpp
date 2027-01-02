// The lines of stat stages and of Intimidate on the battle screens (docs/design/battle-view.md, Stat changes).

#include <array>
#include <utility>
#include <vector>

#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_arrivals.h"
#include "apps/battle_screen_stages.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Ability;
using Note = sim::battle::StageNote;
using Kind = Note::Kind;

constexpr std::uint16_t kGrowl = 45, kUsed = 3 * kGrowl;  // the "used" line of the player's; + 1 the wild one's, + 2 a trainer's
constexpr std::uint16_t kRise = 2059, kFall = 2058;

struct Heard {
	std::uint16_t what;  // a line's entry, or a stage's sound
	std::uint8_t side;   // the battler named first
	bool operator==(const Heard &) const = default;
};

// The lines and the stages' sounds of `beats`, in order.
template <typename Beats>
std::vector<Heard> heard(const Beats &beats) {
	std::vector<Heard> out;
	for (const Beat &b : beats) {
		if (b.kind == Beat::Kind::Line) {
			out.push_back({b.entry, b.side});
		} else if (b.kind == Beat::Kind::Sound && (b.number == kRise || b.number == kFall)) {
			out.push_back({static_cast<std::uint16_t>(b.number), 0});
		}
	}
	return out;
}

struct Case {
	std::vector<Note> notes;
	std::vector<Heard> lines;  // after the "used" line
	Ability foes{};
};

// A status move of the player's at a wild Pokémon.
std::vector<Beat> played(const Case &c, const apps::Pacing &pacing) {
	const auto d = data();
	auto state = battle(sim::battle::Kind::Wild);
	state.battlers[1].ability = std::to_underlying(c.foes);
	apps::BattleScreen s = apps::openBattle(state, d, text(), pacing);
	s.beats.clear();
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .target = 1, .move = kGrowl, .hit = true}};
	turn.actions[0].stages = c.notes;
	apps::playTurn(s, turn, state, std::nullopt, d, text(), pacing);
	return {s.beats.begin(), s.beats.end()};
}

void singles() {
	using enum sim::battle::Stage;
	const std::vector<Case> cases{
		{{{Kind::Moved, 1, Attack, -1}}, {{kFall, 0}, {763, 1}}},
		{{{Kind::Moved, 1, Defence, -2}}, {{kFall, 0}, {766, 1}}},
		{{{Kind::Moved, 0, Attack, 2}}, {{kRise, 0}, {753, 0}}},
		// the second stage of one move has no sound
		{{{Kind::Moved, 0, Attack, 1}, {Kind::Moved, 0, Defence, 1}}, {{kRise, 0}, {750, 0}, {750, 0}}},
		{{{Kind::Limit, 1, Attack, -1}}, {{146, 1}}},
		{{{Kind::Limit, 0, Attack, 1}}, {{142, 0}}},
		{{{Kind::BothLimit, 0, Attack, 1}}, {{768, 0}}},
		{{{Kind::Limit, 1, Attack, -1}, {Kind::Moved, 1, Defence, -1}}, {{146, 1}, {kFall, 0}, {763, 1}}},
		{{{Kind::Kept, 1, Attack, -1}}, {{705, 1}}, Ability::HyperCutter},
		{{{Kind::Kept, 1, Attack, -1}}, {{670, 1}}, Ability::ClearBody},
	};
	const apps::Pacing pacing;
	for (const Case &c : cases) {
		std::vector<Heard> want{{kUsed, 0}};
		want.insert(want.end(), c.lines.begin(), c.lines.end());
		PT_CHECK(heard(played(c, pacing)) == want);
	}
	// 86 frames from the sound to the line; with the battle scene off, neither.
	constexpr std::uint32_t kSoundToLine = 86;
	const std::vector<Beat> fell = played(cases[0], pacing);
	PT_CHECK(fell.size() == 4 && fell[2].kind == Beat::Kind::Wait && fell[2].frames == kSoundToLine);
	PT_CHECK(fell.size() == 4 && fell[3].stat == Attack);
	apps::Pacing still = pacing;
	still.move = still.moveNoScene;
	PT_CHECK(played(cases[0], still).size() == 2);
	// One that stays has its line at once, not after an animation.
	PT_CHECK(played(cases[4], pacing)[0].frames < fell[0].frames);
}

// One move at two foes: each has its lines at its place among the targets.
void twoTargets() {
	const apps::Pacing pacing;
	const auto d = data();
	const auto one = battle(sim::battle::Kind::Trainer);
	auto state = one;
	state.count = sim::battle::kDoubleCount;
	state.battlers = {one.battlers[0], one.battlers[1], one.battlers[0], one.battlers[1]};
	state.battlers[1].ability = std::to_underlying(Ability::HyperCutter);
	const auto lines = [&](bool keptFirst) {
		apps::DoubleScreen s = apps::openDouble(state, d);
		s.beats.clear();
		sim::battle::Action kept{.battler = 0, .target = 1, .move = kGrowl, .hit = true};
		sim::battle::Action fell{.battler = 0, .target = 3, .move = kGrowl, .hit = true};
		kept.stages = {{Kind::Kept, 1, sim::battle::Attack, -1}};
		fell.stages = {{Kind::Moved, 3, sim::battle::Attack, -1}};
		sim::battle::Turn turn;
		turn.actions = keptFirst ? std::vector{kept, fell} : std::vector{fell, kept};
		apps::playDoubleTurn(s, turn, state, d, text(), pacing);
		return heard(s.beats);
	};
	PT_CHECK((lines(true) == std::vector<Heard>{{kUsed, 0}, {706, 1}, {kFall, 0}, {764, 3}}));
	PT_CHECK((lines(false) == std::vector<Heard>{{kUsed, 0}, {kFall, 0}, {764, 3}, {706, 1}}));
}

// Intimidate: whose it is and at whom choose the line; a double's foes are told of the fastest first.
void intimidates() {
	const apps::Pacing pacing;
	const apps::BattleText words = text();
	const auto d = data();
	auto state = battle(sim::battle::Kind::Trainer);
	state.count = sim::battle::kDoubleCount;
	state.battlers = {state.battlers[0], state.battlers[1], state.battlers[0], state.battlers[1]};
	state.speedOrder = {3, 1, 0, 2};
	state.battlers[0].ability = std::to_underlying(Ability::Intimidate);
	state.battlers[1].ability = std::to_underlying(Ability::HyperCutter);
	const auto told = [&](const sim::battle::BattleState &at) {
		apps::DoubleScreen s = apps::openDouble(at, d);
		s.beats.clear();
		apps::battle_parts::tellOpeners(apps::battle_parts::tellerOf(s, words, pacing), at);
		return std::pair{heard(s.beats), std::vector<Beat>(s.beats.begin(), s.beats.end())};
	};
	const auto [lines, beats] = told(state);
	PT_CHECK((lines == std::vector<Heard>{{kFall, 0}, {664, 0}, {732, 1}}));
	PT_CHECK(beats.size() == 4 && beats[2].other == 3 && beats[2].stat == sim::battle::Attack && beats[3].other == 0);
	auto foes = state;
	foes.battlers[0].ability = 0;
	foes.battlers[3].ability = std::to_underlying(Ability::Intimidate);
	PT_CHECK((told(foes).first == std::vector<Heard>{{kFall, 0}, {667, 3}, {kFall, 0}, {667, 3}}));
	auto low = state;
	low.battlers[3].stages[sim::battle::Attack] = sim::battle::kMinStage;
	PT_CHECK((told(low).first == std::vector<Heard>{{732, 1}}));
	auto misted = state;
	misted.mist[1] = 1;
	PT_CHECK(told(misted).first.empty());
}

}  // namespace

// A line the menu makes gets its letters' time and a hold; a line that has its time, and one of several, are left alone.
static void menuLines() {
	const apps::Pacing pacing;
	constexpr std::uint32_t kLetters = 60;
	auto words = text();
	words.battle[40].tokens.assign(kLetters, {formats::Token::Kind::Character, 0x12B, {}});
	words.battle[40].tokens.push_back({formats::Token::Kind::Layout, formats::text::pageWait, {}});
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), words, pacing);
	const auto teller = apps::battle_parts::tellerOf(s, words, pacing);
	const Beat barred{.kind = Beat::Kind::Line, .bank = 368, .entry = 40, .side = 1, .frames = 1,
					  .ability = std::to_underlying(Ability::ShadowTag)};
	s.beats = {barred};
	apps::battle_parts::timeMenuLine(teller);
	PT_CHECK(s.beats.size() == 1 && s.beats[0].entry == 40 && s.beats[0].side == 1 && s.beats[0].ability == barred.ability);
	PT_CHECK(s.beats[0].out == kLetters * pacing.letter && s.beats[0].frames == s.beats[0].out + pacing.waited);
	const auto timed = s.beats;
	apps::battle_parts::timeMenuLine(teller);
	PT_CHECK(s.beats == timed);
	s.beats = {barred, barred};
	apps::battle_parts::timeMenuLine(teller);
	PT_CHECK(s.beats.size() == 2 && s.beats[0] == barred);
}

// Skull Bash's charge: its line, with no "used" line, then its Defence's rise.
void chargeRises() {
	constexpr std::uint16_t kCharges = 217;
	auto d = data();
	d.moves[kGrowl].effect = raw(sim::battle::Effect::SkullBash);
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .target = 0, .move = kGrowl, .hit = true}};
	turn.actions[0].stages = {{Kind::Moved, 0, sim::battle::Defence, 1}};
	const std::vector<Heard> lines{{kCharges, 0}, {kRise, 0}, {750, 0}};
	const auto state = battle(sim::battle::Kind::Wild);
	apps::BattleScreen s = apps::openBattle(state, d, text(), {});
	s.beats.clear();
	apps::playTurn(s, turn, state, std::nullopt, d, text(), {});
	PT_CHECK(heard(s.beats) == lines);
}

void stages() {
	chargeRises();
	menuLines();
	singles();
	twoTargets();
	intimidates();
}

}  // namespace pt::battle_screen_test
