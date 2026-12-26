// What a move begins, costs and gives, on the battle screens (docs/design/battle-view.md, What a move begins).

#include <cstdint>
#include <utility>
#include <vector>

#include "apps/battle_screen_begins.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Action;
using sim::battle::Effect;

constexpr std::uint16_t kMove = 45, kWrap = 35, kFireSpin = 83;

struct Told {
	std::vector<std::uint16_t> lines, drains;
	std::vector<Beat> beats;
	bool operator==(const Told &) const = default;
};

// Battler `by`'s move `move`, of `effect`, against a wild Pokémon, which did `action`.
Told told(Effect effect, std::uint8_t by, Action action = {}, std::uint16_t move = kMove) {
	auto d = data();
	if (d.moves.size() <= move) {
		d.moves.resize(move + 1u);
	}
	d.moves[move].effect = static_cast<std::uint16_t>(std::to_underlying(effect));
	d.moves[move].power = 0;
	const auto state = battle(sim::battle::Kind::Wild);
	apps::BattleScreen s = apps::openBattle(state, d, text(), {});
	s.beats.clear();
	action.battler = by;
	action.target = by ^ 1;
	action.move = move;
	action.hit = true;
	std::array<std::uint16_t, 2> hp{state.battlers[0].hp, state.battlers[1].hp};
	const apps::Pacing pacing;
	const auto words = text();
	const auto teller = apps::battle_parts::tellerOf(s, words, pacing);
	apps::battle_parts::tellBegun(teller, action, d, hp);
	apps::battle_parts::tellSpent(teller, action, hp);
	Told out;
	for (const Beat &b : s.beats) {
		if (b.kind == Beat::Kind::Line) {
			out.lines.push_back(b.entry);
			out.beats.push_back(b);
		} else if (b.kind == Beat::Kind::Drain) {
			out.drains.push_back(b.hp);
		}
	}
	return out;
}

using Lines = std::vector<std::uint16_t>;

void begins() {
	struct Row {
		Effect effect;
		std::uint16_t byPlayer, byWild;
	};
	const std::vector<Row> rows{
		{Effect::RainDance, 799, 799}, {Effect::Reflect, 194, 195}, {Effect::Safeguard, 198, 199}, {Effect::StealthRock, 1078, 1077},
		{Effect::Protect, 282, 283}, {Effect::Taunt, 501, 500}, {Effect::LeechSeed, 291, 290}, {Effect::Yawn, 546, 548},
		{Effect::LockOn, 379, 381},
	};
	for (const Row &row : rows) {
		PT_CHECK(told(row.effect, 0).lines == Lines{row.byPlayer} && told(row.effect, 1).lines == Lines{row.byWild});
	}
	const Beat screen = told(Effect::Reflect, 0).beats.front(), barred = told(Effect::Disable, 0, {.told = 33}).beats.front();
	PT_CHECK(screen.move == kMove && screen.moveFirst);
	PT_CHECK(barred.entry == 367 && barred.side == 1 && barred.move == 33 && !barred.moveFirst);
	const Beat piled = told(Effect::Stockpile, 0, {.told = 2}).beats.front();
	PT_CHECK(piled.entry == 317 && piled.number == 2);
	PT_CHECK(told(Effect::HealBell, 0, {}, 215).lines == Lines{821} && told(Effect::HealBell, 0, {}, 312).lines == Lines{592});
	PT_CHECK(told(Effect::OneHitKnockOut, 0, {.damage = 9}).lines == Lines{775});
	PT_CHECK(told(Effect::PlainDamage, 0).lines.empty());
}

void holds() {
	PT_CHECK(told(Effect::Trap, 0, {.holds = true}, kWrap).lines == Lines{251});
	PT_CHECK(told(Effect::Trap, 1, {.holds = true}, kWrap).lines == Lines{249});
	PT_CHECK(told(Effect::Trap, 0, {.holds = true}, kFireSpin).lines == Lines{243});
	PT_CHECK(told(Effect::Trap, 0, {}, kWrap).lines.empty());
}

void costs() {
	const std::uint16_t own = battle(sim::battle::Kind::Wild).battlers[0].hp;
	const auto less = [&](int by) { return Lines{static_cast<std::uint16_t>(own + by)}; };
	const Told recoil = told(Effect::Recoil, 0, {.damage = 9, .recoiled = 3});
	PT_CHECK(recoil.lines == Lines{279} && recoil.drains == less(-3));
	const Told drain = told(Effect::Drain, 0, {.damage = 4, .drained = 2});
	PT_CHECK(drain.lines == Lines{83} && drain.drains == less(2));
	const Told heal = told(Effect::Recover, 0, {.drained = 2});
	PT_CHECK(heal.lines == Lines{184} && heal.drains == less(2));
	// A Ghost's Curse has its line, another's none.
	PT_CHECK(told(Effect::Curse, 0, {.recoiled = 2}).lines == Lines{418} && told(Effect::Curse, 0).lines.empty());
	// The user falls by its own recoil.
	const Told falls = told(Effect::Recoil, 0, {.damage = 9, .recoiled = own}), blast = told(Effect::Selfdestruct, 0, {.damage = 9, .spent = true});
	PT_CHECK((falls.lines == Lines{279, 30}) && falls.drains == Lines{0} && blast.lines == Lines{30} && blast.drains == Lines{0});
}

// A hit a substitute takes says so and drains no HP; one that ends it then says that too.
void decoys() {
	auto d = data();
	const auto state = battle(sim::battle::Kind::Wild);
	const auto words = text();
	const apps::Pacing pacing;
	const auto lines = [&](std::uint8_t by, Action::Decoy decoy, std::uint32_t factor = 100) {
		apps::BattleScreen s = apps::openBattle(state, d, words, {});
		s.beats.clear();
		std::array<std::uint16_t, 2> hp{state.battlers[0].hp, state.battlers[1].hp};
		const auto before = hp;
		apps::battle_parts::tellHit(apps::battle_parts::tellerOf(s, words, pacing),
									{.battler = by, .target = static_cast<std::uint8_t>(by ^ 1), .hit = true, .decoy = decoy}, factor, hp, [] {});
		Lines out;
		for (const Beat &b : s.beats) {
			PT_CHECK(b.kind != Beat::Kind::Drain);
			if (b.kind == Beat::Kind::Line) {
				out.push_back(b.entry);
			}
		}
		PT_CHECK(hp == before);
		return out;
	};
	PT_CHECK(lines(1, Action::Decoy::Hit) == Lines{354} && lines(0, Action::Decoy::Hit) == Lines{355});
	PT_CHECK((lines(0, Action::Decoy::Gone) == Lines{355, 358} && lines(1, Action::Decoy::Hit, 200) == Lines{354, 780}));
}

// Rough Skin's and Aftermath's cost, told of the holder and the mover; true at the mover's last HP.
void touches() {
	auto d = data();
	const auto state = battle(sim::battle::Kind::Trainer);
	const auto words = text();
	const apps::Pacing pacing;
	const auto cost = [&](std::uint8_t mover, sim::battle::Ability ability, std::uint16_t left) {
		apps::BattleScreen s = apps::openBattle(state, d, words, {});
		s.beats.clear();
		std::array<std::uint16_t, 2> hp{state.battlers[0].hp, state.battlers[1].hp};
		sim::battle::Turn turn;
		turn.touchLosses.push_back({.action = 1, .battler = mover, .by = static_cast<std::uint8_t>(mover ^ 1),
									.ability = std::to_underlying(ability), .hp = left});
		const auto teller = apps::battle_parts::tellerOf(s, words, pacing);
		PT_CHECK(!apps::battle_parts::tellTouchLosses(teller, turn, 0, hp) && s.beats.empty());
		PT_CHECK(apps::battle_parts::tellTouchLosses(teller, turn, 1, hp) == (left == 0));
		PT_CHECK(s.beats.size() == 2 && s.beats[0].kind == Beat::Kind::Drain && s.beats[0].side == mover && s.beats[0].hp == left);
		PT_CHECK(hp[mover] == left && s.beats[1].ability == std::to_underlying(ability) && s.beats[1].other == mover);
		return s.beats[1].entry;
	};
	PT_CHECK(cost(0, sim::battle::Ability::RoughSkin, 5) == 677 && cost(1, sim::battle::Ability::RoughSkin, 5) == 674);
	PT_CHECK(cost(0, sim::battle::Ability::Aftermath, 0) == 1104 && cost(1, sim::battle::Ability::Aftermath, 5) == 1101);
}

}  // namespace

void begun() {
	begins();
	holds();
	costs();
	decoys();
	touches();
}

}  // namespace pt::battle_screen_test
