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

}  // namespace

void begun() {
	begins();
	holds();
	costs();
}

}  // namespace pt::battle_screen_test
