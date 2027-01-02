// What the battle says as a Pokémon comes in (docs/design/battle-view.md, What is said as one comes in).

#include <cstdint>
#include <utility>
#include <vector>

#include "apps/battle_screen_arrivals.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Ability;
using sim::battle::Arrival;
using Lines = std::vector<std::uint16_t>;

constexpr std::uint16_t kHp = 20;

// The beats as battler `b` comes in, of a trainer's battle, with `arrival`.
std::vector<Beat> told(std::uint8_t b, Arrival arrival, const apps::Pacing &pacing = {}) {
	auto state = battle(sim::battle::Kind::Trainer);
	arrival.species = arrival.species != 0 ? arrival.species : state.battlers[b].species;
	state.arrivals[b] = arrival;
	apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
	s.beats.clear();
	const auto words = text();
	const std::array<std::uint8_t, 1> foes{static_cast<std::uint8_t>(b ^ 1)};
	apps::battle_parts::tellComing(apps::battle_parts::tellerOf(s, words, pacing), b, foes, state, kHp);
	return {s.beats.begin(), s.beats.end()};
}

Lines linesOf(const std::vector<Beat> &beats) {
	Lines out;
	for (const Beat &b : beats) {
		if (b.kind == Beat::Kind::Line) {
			out.push_back(b.entry);
		}
	}
	return out;
}

Arrival named(Ability ability, std::uint16_t shown = 0) {
	return {.ability = std::to_underlying(ability), .told = shown};
}

void abilities() {
	PT_CHECK(linesOf(told(0, named(Ability::Pressure))) == Lines{1238} && linesOf(told(1, named(Ability::Pressure))) == Lines{1240});
	PT_CHECK(linesOf(told(0, named(Ability::MoldBreaker))) == Lines{1087} && linesOf(told(1, named(Ability::Drizzle))) == Lines{621});
	const Beat shudders = told(0, named(Ability::Anticipation)).front(), alerted = told(1, named(Ability::Forewarn, 33)).front(),
			   found = told(0, named(Ability::Frisk, 17)).front();
	PT_CHECK(shudders.entry == 1106 && shudders.moveFirst && shudders.ability == std::to_underlying(Ability::Anticipation));
	PT_CHECK(alerted.entry == 1111 && alerted.move == 33 && alerted.ability == std::to_underlying(Ability::Forewarn));
	PT_CHECK(found.entry == 1118 && found.item == 17 && found.ability == 0);
	const Arrival copied{.traced = std::to_underlying(Ability::Pressure), .tracedFrom = 1, .ability = std::to_underlying(Ability::Pressure)};
	const auto both = told(0, copied);
	PT_CHECK((linesOf(both) == Lines{681, 1238}) && both[0].other == 1 && both[0].otherAbility == std::to_underlying(Ability::Pressure));
	// The weather plays before its line, and not with the battle scene off.
	const auto rain = told(0, named(Ability::Drizzle));
	PT_CHECK(rain.size() == 4 && rain[1].kind == Beat::Kind::Sound && rain[1].number == 2044 && rain[3].entry == 619);
	apps::Pacing still;
	still.move = still.moveNoScene;
	PT_CHECK(told(0, named(Ability::Drizzle), still).size() == 1);
	PT_CHECK(told(0, named(Ability::KeenEye)).empty() && told(0, {}).empty());
}

// The spikes come before the rocks, and both before the ability; another Pokémon's arrival says nothing.
void hazards() {
	Arrival all = named(Ability::Pressure);
	all.rocks = 3;
	using sim::battle::SpikesMet;
	all.spikes = SpikesMet::Poisoned;
	const auto beats = told(0, all);
	PT_CHECK((linesOf(beats) == Lines{63, 1079, 1238}));
	const auto drain = std::ranges::find(beats, Beat::Kind::Drain, &Beat::kind);
	PT_CHECK(drain != beats.end() && drain->hp == kHp - 3 && std::next(drain)->entry == 1079);
	all.pricked = 2;  // Spikes, before the rocks
	const auto both = told(0, all);
	PT_CHECK((linesOf(both) == Lines{63, 429, 1079, 1238}) && std::ranges::find(both, Beat::Kind::Drain, &Beat::kind)->hp == kHp - 2);
	all.pricked = 0;
	all.spikes = SpikesMet::BadlyPoisoned;
	PT_CHECK(linesOf(told(0, all)).front() == 79 && linesOf(told(1, all)) == (Lines{81, 1081, 1240}));
	all.spikes = SpikesMet::TakenUp;
	PT_CHECK(linesOf(told(0, all)).front() == 1065 && linesOf(told(1, all)).front() == 1066);
	all.spikes = SpikesMet::KeptOff;
	PT_CHECK(linesOf(told(0, all)).front() == 650 && linesOf(told(1, all)).front() == 652);
	all.species = 1;
	PT_CHECK(told(0, all).empty());
}

// A turn's switch of the trainer's: the newcomer is drawn as it was on the bench, then loses to the rocks.
void inATurn() {
	auto before = battle(sim::battle::Kind::Trainer);
	before.reserves = 1;
	before.reserve[0] = before.battlers[1];
	before.reserve[0].species = 399;
	before.reserveMember[0] = 1;
	auto after = before;
	std::swap(after.battlers[1], after.reserve[0]);
	std::swap(after.enemyMember, after.reserveMember[0]);
	after.battlers[1].hp -= 2;
	after.arrivals[1] = {.species = 399, .rocks = 2};
	sim::battle::Turn turn;
	turn.enemySwitched = 1;
	apps::BattleScreen s = apps::openBattle(before, data(), text(), {});
	s.beats.clear();
	apps::playTurn(s, turn, after, std::nullopt, data(), text(), {});
	PT_CHECK(s.entering[1].size() == 1 && s.entering[1].front().hp == 15);
	PT_CHECK(std::ranges::count(s.beats, Beat::Kind::Drain, &Beat::kind) == 1);
	PT_CHECK(std::ranges::contains(linesOf({s.beats.begin(), s.beats.end()}), 1081));
	(void)runBeats(s, {});
	PT_CHECK(s.shown.battlers[1].species == 399 && s.shown.battlers[1].hp == 13);
}

// Who Roar drags out is told of before what its arrival says; who else a move brings in has only the latter.
void brought() {
	auto state = battle(sim::battle::Kind::Trainer);
	state.arrivals[1] = named(Ability::Pressure);
	state.arrivals[1].species = state.battlers[1].species;
	state.arrivals[1].rocks = 3;
	const auto words = text();
	const apps::Pacing pacing;
	for (const bool dragged : {true, false}) {
		apps::BattleScreen s = apps::openBattle(state, data(), words, {});
		s.beats.clear();
		std::array<std::uint16_t, 2> hp{kHp, kHp};
		apps::battle_parts::tellBrought(apps::battle_parts::tellerOf(s, words, pacing), 1, dragged, std::array<std::uint8_t, 1>{0}, state, hp);
		PT_CHECK(linesOf({s.beats.begin(), s.beats.end()}) == (dragged ? Lines{605, 1081, 1240} : Lines{1081, 1240}) && hp[1] == kHp - 3);
	}
}

// Who Healing Wish brings in has its bar filled before what lies on its side is told.
void wished() {
	auto state = battle(sim::battle::Kind::Trainer);
	state.arrivals[1] = {.species = state.battlers[1].species, .rocks = 3};
	const auto words = text();
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(state, data(), words, {});
	s.beats.clear();
	std::array<std::uint16_t, 2> hp{kHp, 4};
	const auto teller = apps::battle_parts::tellerOf(s, words, pacing);
	apps::battle_parts::tellWished(teller, 1, hp);
	PT_CHECK(hp[1] == 0);
	apps::battle_parts::tellWish(teller, 1, hp);
	PT_CHECK(hp[1] == state.battlers[1].maxHp);
	apps::battle_parts::tellBrought(teller, 1, false, std::array<std::uint8_t, 1>{0}, state, hp);
	const auto lines = linesOf({s.beats.begin(), s.beats.end()});
	PT_CHECK(lines.size() == 3 && lines[1] == 1005 && lines[2] == 1081 && hp[1] == state.battlers[1].maxHp - 3);
}

}  // namespace

void arrivals() {
	wished();
	brought();
	abilities();
	hazards();
	inATurn();
}

}  // namespace pt::battle_screen_test
