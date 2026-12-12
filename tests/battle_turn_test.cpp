// The battle turn on synthetic moves (docs/re/battle.md): the generator, the turn's draws and order, running, balls,
// items and refusals. With PT_ROM and PT_BATTLE_TURNS set (tools/harness/battle_turns.py writes the file), every
// recorded turn of the game is played by the engine from the same state and must end the same.

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <map>
#include <optional>
#include <span>
#include <set>
#include <tuple>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "battle_fixture.h"
#include "record_format.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/effects.h"
#include "sim/battle/party.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

void generator() {
	Lcg r{0};
	PT_CHECK(r.next() == 0 && r.state == 0x6073);
	Lcg s{1};
	PT_CHECK(s.next() == 0x41C6 && s.state == 0x41C6AEE0);
}

void turns() {
	const Data d = data();
	// Wild, two damaging moves: 1 choice + 4 + (crit, random, accuracy, 4) twice + 2 = 21 draws.
	BattleState s = wild(0x12345678);
	s.battlers[1].moves = {33, 0, 0, 0};
	s.battlers[1].pp = {35, 0, 0, 0};
	auto t = step(s, {}, d);
	PT_CHECK(t && t->actions.size() == 2 && t->actions[0].hit && t->actions[1].hit &&
	         s.rng.state == after(0x12345678, 21) && s.turns == 1);
	PT_CHECK(t && t->actions[0].battler == 0 && s.battlers[0].pp[0] == 34 && s.battlers[1].pp[0] == 34);
	// A miss is followed by one pair, not two.
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState m = wild(seed);
		m.battlers[1].moves = {33, 0, 0, 0};
		m.battlers[1].pp = {35, 0, 0, 0};
		auto mt = step(m, {}, d);
		PT_CHECK(mt.has_value());
		if (!mt || m.over)
			continue;
		PT_CHECK(m.rng.state == after(seed, 1 + 4 + 3 + (mt->actions[0].hit ? 4 : 2) + 3 +
		                                           (mt->actions[1].hit ? 4 : 2) + 2));
	}
	// Without critical-hit draws (the first trainer battle): 19.
	BattleState n = wild(0x12345678);
	n.criticals = false;
	n.battlers[1].moves = {33, 0, 0, 0};
	n.battlers[1].pp = {35, 0, 0, 0};
	auto nt = step(n, {}, d);
	PT_CHECK(nt && nt->actions[0].hit && nt->actions[1].hit && n.rng.state == after(0x12345678, 19));
	// A stat-lowering move draws for accuracy only; it lowers the stage when it hits.
	BattleState g = wild(0xF2A74DE4);
	auto gt = step(g, {.player = {Choice{.slot = 0}}, .enemySlot = 1}, d);
	PT_CHECK(gt && gt->actions.size() == 2 && gt->actions[1].move == 45);
	PT_CHECK(gt && g.rng.state == after(0xF2A74DE4, 1 + 4 + (gt->actions[0].hit ? 7 : 5) + (gt->actions[1].hit ? 5 : 3) + 2));
	PT_CHECK(gt && g.battlers[0].stages[Attack] == (gt->actions[1].hit ? 5 : 6));
	// Swift draws no accuracy: it hits at the lowest accuracy against the highest evasion (battle-moves.md,
	// Swift).
	for (std::uint32_t seed = 0; seed < 50; ++seed) {
		BattleState w = wild(seed);
		w.battlers[0].moves = {101, 0, 0, 0};
		w.battlers[0].stages[Accuracy] = 0;
		w.battlers[1].stages[Evasion] = 12;
		w.battlers[1].moves = {33, 0, 0, 0};
		w.battlers[1].pp = {35, 0, 0, 0};
		w.battlers[0].hp = w.battlers[0].maxHp = w.battlers[1].hp = w.battlers[1].maxHp = 200;
		auto wt = step(w, {}, d);
		PT_CHECK(wt && wt->actions.size() == 2 && wt->actions[0].move == 101 && wt->actions[0].hit);
		if (wt && wt->actions.size() == 2)
			PT_CHECK(w.rng.state == after(seed, 1 + 4 + 6 + 3 + (wt->actions[1].hit ? 4 : 2) + 2));
	}
	// Priority before speed.
	BattleState q = wild(3);
	q.battlers[1].moves = {99, 0, 0, 0};
	q.battlers[1].pp = {30, 0, 0, 0};
	auto qt = step(q, {}, d);
	PT_CHECK(qt && qt->actions[0].battler == 1);
	// Equal speeds: a draw after the choice, even the player first, then one before each move, and three around the
	// closing pair: 21 + 5 draws when both hit.
	int even = 0, odd = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState tie = wild(seed);
		tie.battlers[1].speed = tie.battlers[0].speed;
		tie.battlers[0].hp = tie.battlers[0].maxHp = tie.battlers[1].hp = tie.battlers[1].maxHp = 999;
		tie.battlers[1].moves = {33, 0, 0, 0};
		tie.battlers[1].pp = {35, 0, 0, 0};
		auto tt = step(tie, {}, d);
		PT_CHECK(tt && tt->actions.size() == 2);
		if (!tt || tt->actions.size() != 2)
			continue;
		Lcg r{seed};
		r.next();
		const bool playerFirst = r.next() % 2 == 0;
		(playerFirst ? even : odd) += 1;
		PT_CHECK(tt->actions[0].battler == (playerFirst ? 0 : 1));
		PT_CHECK(tie.rng.state == after(seed, 1 + 1 + 4 + 1 + 3 + (tt->actions[0].hit ? 4 : 2) + 1 + 3 +
		                                          (tt->actions[1].hit ? 4 : 2) + 2 + 2 + 1));
	}
	PT_CHECK(even > 50 && odd > 50);
	// A battle's start with equal speeds draws once more before the ability pass and once after.
	BattleState started = begin(Kind::Wild, wild(0).battlers[0], wild(0).battlers[0], 0x310CFF19, true);
	PT_CHECK(started.rng.state == after(0x310CFF19, 8));
	PT_CHECK(begin(Kind::Wild, wild(0).battlers[0], wild(0).battlers[1], 0x310CFF19, true).rng.state ==
	         after(0x310CFF19, 6));
	// Equal speeds with moves of different priority: the priority goes first, with no tie draw after the choice.
	BattleState tieQuick = wild(3);
	tieQuick.battlers[1].speed = tieQuick.battlers[0].speed;
	tieQuick.battlers[1].moves = {99, 0, 0, 0};
	tieQuick.battlers[1].pp = {30, 0, 0, 0};
	auto quick = step(tieQuick, {}, d);
	PT_CHECK(quick && !quick->actions.empty() && quick->actions[0].battler == 1);
	// Refused: an unmeasured effect, a forced slot without a move, a slot without PP, a finished battle.
	BattleState eff = wild(3);
	eff.battlers[0].moves[0] = 52;
	PT_CHECK(!step(eff, {}, d));
	BattleState forced = wild(3);
	PT_CHECK(!step(forced, {.player = {Choice{.slot = 0}}, .enemySlot = 2}, d));
	PT_CHECK(!step(forced, {.player = {Choice{.slot = 2}}}, d));
	BattleState ko = wild(3);
	ko.battlers[1].hp = 1;
	ko.battlers[1].moves = {33, 0, 0, 0};
	ko.battlers[1].pp = {35, 0, 0, 0};
	for (int i = 0; i < 30 && !ko.over; ++i)
		PT_CHECK(step(ko, {}, d).has_value());
	PT_CHECK(ko.over && ko.battlers[1].hp == 0 && !step(ko, {}, d));
	// With no move that has PP, the player's battler struggles whatever slot it chose: no PP spent, and a
	// quarter of its maximum HP lost after the hit (battle-moves.md, Struggle).
	BattleState tired = wild(3);
	tired.battlers[0].pp = {0, 0, 0, 0};
	auto struggled = step(tired, {.player = {Choice{.slot = 2}}}, d);
	PT_CHECK(struggled.has_value());
	if (struggled) {
		const auto mine = std::ranges::find_if(struggled->actions, [](const Action &a) { return a.battler == 0; });
		PT_CHECK(mine != struggled->actions.end() && mine->move == 165 && mine->hit &&
		         mine->recoiled == std::max(1, tired.battlers[0].maxHp / 4) && tired.battlers[0].pp[0] == 0);
	}
	// Roost heals half the maximum HP and takes Flying away only for the turn: the types are back after it
	// (battle-moves.md, Roost).
	BattleState roost = wild(3);
	roost.battlers[0].types = {raw(Type::Fire), raw(Type::Flying)};
	roost.battlers[0].moves = {355, 0, 0, 0};
	roost.battlers[0].pp = {10, 0, 0, 0};
	roost.battlers[0].hp = 1;
	PT_CHECK(step(roost, {}, d).has_value());
	PT_CHECK(roost.battlers[0].hp > 1 && roost.battlers[0].types[1] == raw(Type::Flying) &&
	         std::ranges::none_of(roost.roosted, [](const auto &kept) { return kept.has_value(); }));
	// Bounce: up on the first turn, with no damage and its move locked; down on the second, with no PP spent
	// (battle-moves.md, Bounce).
	BattleState bounce = wild(3);
	bounce.battlers[0].moves = {340, 0, 0, 0};
	bounce.battlers[0].pp = {10, 0, 0, 0};
	bounce.battlers[1].moves = {33, 0, 0, 0};  // Tackle: a status move at a battler in the air is refused
	bounce.battlers[1].pp = {35, 0, 0, 0};
	const std::uint16_t foeHp = bounce.battlers[1].hp;
	PT_CHECK(step(bounce, {}, d).has_value());
	PT_CHECK(bounce.battlers[1].hp == foeHp && airborne(bounce.battlers[0], d) && bounce.battlers[0].pp[0] == 9);
	PT_CHECK(step(bounce, {}, d).has_value());
	PT_CHECK(!airborne(bounce.battlers[0], d) && bounce.battlers[0].pp[0] == 9);
	// Dig (battle-moves.md, Dig): underground for a turn with the lock and the move-effect mark, then a hit
	// with no PP spent, the mark gone.
	BattleState dig = wild(3);
	dig.battlers[0].moves = {91, 0, 0, 0};
	dig.battlers[0].pp = {10, 0, 0, 0};
	dig.battlers[1].moves = {33, 0, 0, 0};  // Tackle: a status move at a battler underground is refused
	dig.battlers[1].pp = {35, 0, 0, 0};
	PT_CHECK(step(dig, {}, d).has_value());
	PT_CHECK((dig.battlers[0].moveEffects & kUnderground) != 0 && underground(dig.battlers[0], d));
	PT_CHECK(step(dig, {}, d).has_value());
	PT_CHECK((dig.battlers[0].moveEffects & kUnderground) == 0 && !underground(dig.battlers[0], d));
	PT_CHECK(dig.battlers[0].pp[0] == 9);
	// Brine (battle-moves.md, Brine): the same draws take more from a target at half its maximum HP.
	const auto brineLoss = [&](std::uint16_t hp) {
		BattleState brine = wild(5);
		brine.battlers[0].moves = {362, 0, 0, 0};
		brine.battlers[0].pp = {10, 0, 0, 0};
		brine.battlers[1].moves = {33, 0, 0, 0};
		brine.battlers[1].pp = {35, 0, 0, 0};
		brine.battlers[1].maxHp = 400;
		brine.battlers[1].hp = hp;
		PT_CHECK(step(brine, {}, d).has_value());
		return hp - brine.battlers[1].hp;
	};
	PT_CHECK(brineLoss(200) > brineLoss(201));
	// Psych Up (battle-moves.md, Psych Up): the target's stages and Focus Energy, with no failure.
	BattleState psych = wild(3);
	psych.battlers[0].moves = {244, 0, 0, 0};
	psych.battlers[0].pp = {10, 0, 0, 0};
	psych.battlers[1].moves = {33, 0, 0, 0};
	psych.battlers[1].pp = {35, 0, 0, 0};
	psych.battlers[1].hp = psych.battlers[1].maxHp = 200;
	psych.battlers[1].stages[Attack] = kNeutralStage + 2;
	psych.battlers[1].stages[Evasion] = kNeutralStage - 1;
	psych.battlers[1].condition |= kFocused;
	PT_CHECK(step(psych, {}, d).has_value());
	PT_CHECK(psych.battlers[0].stages == psych.battlers[1].stages);
	PT_CHECK((psych.battlers[0].condition & kFocused) != 0);
	// Wring Out (battle-moves.md, Wring Out): more damage at a target with more of its HP.
	{
		std::array<std::uint16_t, 2> dealt{};
		for (std::size_t i = 0; i < dealt.size(); ++i) {
			BattleState wring = wild(13);
			wring.battlers[0].moves = {378, 0, 0, 0};
			wring.battlers[0].pp = {5, 0, 0, 0};
			wring.battlers[1].moves = {45, 0, 0, 0};
			wring.battlers[1].pp = {40, 0, 0, 0};
			wring.battlers[1].maxHp = 999;
			wring.battlers[1].hp = i == 0 ? 999 : 100;
			const std::uint16_t before = wring.battlers[1].hp;
			auto played = step(wring, {}, d);
			PT_CHECK(played.has_value());
			dealt[i] = static_cast<std::uint16_t>(before - wring.battlers[1].hp);
		}
		PT_CHECK(dealt[0] > dealt[1]);
	}
	// Intimidate (battle.md, Abilities): a lead's lowers the foe's Attack as the battle begins, not past
	// Hyper Cutter.
	for (const Ability foes : {Ability::Overgrow, Ability::HyperCutter}) {
		Battler mine = wild(31).battlers[0], theirs = wild(31).battlers[1];
		theirs.ability = raw(Ability::Intimidate);
		mine.ability = raw(foes);
		const BattleState opened = begin(Kind::Wild, mine, theirs, 1, false);
		const int expected = foes == Ability::Overgrow ? kNeutralStage - 1 : kNeutralStage;
		PT_CHECK(opened.battlers[0].stages[Attack] == expected);
	}
	// Natural Cure (battle.md, Abilities): no status is kept as its battler leaves.
	{
		Battler cured = wild(37).battlers[0];
		cured.status = kPoisoned;
		PT_CHECK(statusKept(cured) == kPoisoned);
		cured.ability = raw(Ability::NaturalCure);
		PT_CHECK(statusKept(cured) == 0);
	}
	// Abilities (battle.md, Abilities): Static refuses the battle; Shed Skin only with a status.
	for (const auto &[ability, status, plays] : {std::tuple{Ability::Static, std::uint32_t{0}, false},
	                                             std::tuple{Ability::ShedSkin, std::uint32_t{0}, true},
	                                             std::tuple{Ability::ShedSkin, kPoisoned, false}}) {
		BattleState held = wild(29);
		held.battlers[1].ability = raw(ability);
		held.battlers[1].status = status;
		held.battlers[0].moves = {45, 0, 0, 0};
		held.battlers[0].pp = {40, 0, 0, 0};
		held.battlers[1].moves = {45, 0, 0, 0};
		held.battlers[1].pp = {40, 0, 0, 0};
		PT_CHECK(step(held, {}, d).has_value() == plays);
	}
	// SolarBeam (battle-moves.md, SolarBeam): no damage as it charges, damage the turn after; in sun at once.
	for (const Weather weather : {Weather::None, Weather::Sun}) {
		BattleState beam = wild(17);
		beam.weather = weather;
		beam.battlers[0].moves = {76, 0, 0, 0};
		beam.battlers[0].pp = {10, 0, 0, 0};
		beam.battlers[1].moves = {45, 0, 0, 0};
		beam.battlers[1].pp = {40, 0, 0, 0};
		beam.battlers[1].hp = beam.battlers[1].maxHp = 999;
		PT_CHECK(step(beam, {}, d).has_value());
		PT_CHECK((beam.battlers[1].hp < 999) == (weather == Weather::Sun));
		PT_CHECK(((beam.battlers[0].condition & kChargeLock) != 0) == (weather == Weather::None));
		if (weather == Weather::None) {
			PT_CHECK(step(beam, {}, d).has_value());
			PT_CHECK(beam.battlers[1].hp < 999);
			PT_CHECK(beam.battlers[0].pp[0] == 9);  // no PP as it strikes
		}
	}
	// Last Resort (battle-moves.md, Last Resort): it fails until the user's other move has been used.
	{
		BattleState last = wild(19);
		last.battlers[0].moves = {387, 33, 0, 0};
		last.battlers[0].pp = {5, 35, 0, 0};
		last.battlers[1].moves = {45, 0, 0, 0};
		last.battlers[1].pp = {40, 0, 0, 0};
		last.battlers[1].hp = last.battlers[1].maxHp = 999;
		PT_CHECK(step(last, {}, d).has_value());
		PT_CHECK(last.battlers[1].hp == 999);
		TurnInput tackle{};
		tackle.player[0].slot = 1;
		PT_CHECK(step(last, tackle, d).has_value());
		PT_CHECK(last.usedMoves[0][0] == 33 && last.usedMoves[0][1] == 0);
		const std::uint16_t before = last.battlers[1].hp;
		PT_CHECK(step(last, {}, d).has_value());
		PT_CHECK(last.battlers[1].hp < before);
		PT_CHECK(last.usedMoves[0][1] == 0);  // Last Resort itself is not counted
	}
	// Role Play (battle-moves.md, Role Play): the user takes the target's ability, unless it is Multitype.
	for (const Ability theirs : {Ability::KeenEye, Ability::Multitype}) {
		BattleState role = wild(23);
		role.battlers[0].ability = raw(Ability::Overgrow);
		role.battlers[1].ability = raw(theirs);
		role.battlers[0].moves = {272, 0, 0, 0};
		role.battlers[0].pp = {10, 0, 0, 0};
		role.battlers[1].moves = {45, 0, 0, 0};
		role.battlers[1].pp = {40, 0, 0, 0};
		PT_CHECK(step(role, {}, d).has_value());
		PT_CHECK(role.battlers[0].ability == raw(theirs == Ability::KeenEye ? theirs : Ability::Overgrow));
	}
	// Leaf Storm (battle-moves.md, Leaf Storm): after a hit the user's Special Attack falls by two, not past
	// the limit.
	for (const std::uint8_t start : {kNeutralStage, std::uint8_t(kMinStage + 1)}) {
		BattleState storm = wild(11);
		storm.battlers[0].moves = {437, 0, 0, 0};
		storm.battlers[0].pp = {5, 0, 0, 0};
		storm.battlers[0].stages[SpAttack] = start;
		storm.battlers[1].moves = {45, 0, 0, 0};
		storm.battlers[1].pp = {40, 0, 0, 0};
		storm.battlers[1].hp = storm.battlers[1].maxHp = 999;
		auto played = step(storm, {}, d);
		PT_CHECK(played.has_value());
		const auto mine = [](const Action &a) { return a.battler == 0 && a.hit; };
		const bool hit = played && std::ranges::any_of(played->actions, mine);
		const int fell = std::max<int>(start + kLeafStormFall, kMinStage);
		const auto want = static_cast<std::uint8_t>(hit ? fell : start);
		PT_CHECK(storm.battlers[0].stages[SpAttack] == want);
	}
	// Memento (battle-moves.md, Memento): the user faints whether or not it lands; the target's Attack and
	// Special Attack fall by two, nothing with both at the limit.
	for (const std::uint8_t start : {kNeutralStage, kMinStage}) {
		BattleState memento = wild(7);
		memento.battlers[0].moves = {262, 0, 0, 0};
		memento.battlers[0].pp = {10, 0, 0, 0};
		memento.battlers[1].moves = {45, 0, 0, 0};
		memento.battlers[1].pp = {40, 0, 0, 0};
		memento.battlers[1].stages[Attack] = memento.battlers[1].stages[SpAttack] = start;
		memento.battlers[0].speed = 50;
		PT_CHECK(step(memento, {}, d).has_value());
		const auto fell = static_cast<std::uint8_t>(start == kNeutralStage ? start + kMementoDrop : start);
		PT_CHECK(memento.battlers[0].hp == 0 && memento.battlers[1].stages[Attack] == fell &&
		         memento.battlers[1].stages[SpAttack] == fell);
	}
	// Petal Dance (battle-moves.md, Petal Dance): its first hit locks the user for 2 or 3 turns, PP spent
	// once; at the lock's end it is confused, unless it has Own Tempo.
	for (const bool tempo : {false, true}) {
		BattleState dance = wild(5);
		dance.battlers[0].moves = {80, 0, 0, 0};
		dance.battlers[0].pp = {20, 0, 0, 0};
		dance.battlers[0].ability = tempo ? raw(Ability::OwnTempo) : 0;
		dance.battlers[1].moves = {33, 0, 0, 0};
		dance.battlers[1].pp = {35, 0, 0, 0};
		for (Battler &b : std::span(dance.battlers).first(2))
			b.hp = b.maxHp = 500;
		PT_CHECK(step(dance, {}, d).has_value());
		const auto left = (dance.battlers[0].condition & kRampageTurns) / kRampageTurn;
		PT_CHECK(left == 1 || left == 2);
		for (auto i = left; i > 0; --i)
			PT_CHECK(step(dance, {}, d).has_value());
		PT_CHECK((dance.battlers[0].condition & kRampageTurns) == 0 && dance.battlers[0].pp[0] == 19);
		PT_CHECK(((dance.battlers[0].condition & kConfusionTurns) != 0) == !tempo);
	}
	// Recycle (battle-moves.md, Recycle): it fails with nothing used up, and gives back the item used up.
	BattleState recycle = wild(3);
	recycle.battlers[0].moves = {278, 0, 0, 0};
	recycle.battlers[0].pp = {10, 0, 0, 0};
	recycle.battlers[1].moves = {33, 0, 0, 0};
	recycle.battlers[1].pp = {35, 0, 0, 0};
	for (Battler &b : std::span(recycle.battlers).first(2))
		b.hp = b.maxHp = 200;
	PT_CHECK(step(recycle, {}, d).has_value());
	PT_CHECK(recycle.battlers[0].item == 0);
	recycle.usedItem[0] = 155;
	PT_CHECK(step(recycle, {}, d).has_value());
	PT_CHECK(recycle.battlers[0].item == 155 && recycle.usedItem[0] == 0);
	// Fling with nothing to throw (battle-moves.md, Fling): it fails, the target unhurt.
	BattleState fling = wild(3);
	fling.battlers[0].moves = {374, 0, 0, 0};
	fling.battlers[0].pp = {10, 0, 0, 0};
	fling.battlers[1].moves = {33, 0, 0, 0};
	fling.battlers[1].pp = {35, 0, 0, 0};
	const std::uint16_t flungAt = fling.battlers[1].hp;
	PT_CHECK(step(fling, {}, d).has_value());
	PT_CHECK(fling.battlers[1].hp == flungAt && fling.battlers[0].pp[0] == 9);
	// Yawn (battle-moves.md, Yawn): drowsy at the move, a turn off at its end, asleep at the next end.
	BattleState yawn = wild(3);
	yawn.battlers[0].moves = {281, 0, 0, 0};
	yawn.battlers[0].pp = {10, 0, 0, 0};
	yawn.battlers[1].moves = {33, 0, 0, 0};
	yawn.battlers[1].pp = {35, 0, 0, 0};
	yawn.battlers[1].hp = yawn.battlers[1].maxHp = 200;
	PT_CHECK(step(yawn, {}, d).has_value());
	PT_CHECK((yawn.battlers[1].moveEffects & kDrowsy) == kDrowsyTurn && yawn.battlers[1].status == 0);
	PT_CHECK(step(yawn, {}, d).has_value());
	PT_CHECK((yawn.battlers[1].moveEffects & kDrowsy) == 0 &&
	         (yawn.battlers[1].status & kSleepTurns) >= kSleepShortest);
	// Beat Up (battle-moves.md, Beat Up): a strike for the user and for each member behind it standing
	// with no status; a member with a status strikes only as the user.
	Data beatData = d;
	beatData.species[1].baseStats = {50, 60, 40, 50, 50, 50};
	BattleState beat = wild(3);
	beat.battlers[0].species = beat.battlers[1].species = 1;
	beat.battlers[0].moves = {251, 0, 0, 0};
	beat.battlers[0].pp = {10, 0, 0, 0};
	beat.battlers[1].hp = beat.battlers[1].maxHp = 200;
	beat.playerParty = 3;
	beat.playerReserves = 2;
	beat.playerBench = {beat.battlers[0], beat.battlers[0]};
	beat.playerBench[1].status = kPoisoned;
	beat.playerBenchMember = {1, 2};
	const auto beaten = step(beat, {}, beatData);
	PT_CHECK(beaten.has_value());
	if (beaten) {
		const auto by = std::ranges::find(beaten->actions, std::uint8_t{0}, &Action::battler);
		PT_CHECK(by != beaten->actions.end() && (!by->hit || by->strikes == 2));
	}
	// Toxic Spikes (battle-moves.md, Toxic Spikes): a layer on the foe's side each use, failing at two; the
	// trainer's next comes in badly poisoned at two layers, with one draw.
	BattleState spiky = wild(3);
	spiky.kind = Kind::Trainer;
	spiky.battlers[0].moves = {390, 0, 0, 0};
	spiky.battlers[0].pp = {20, 0, 0, 0};
	for (int use = 0; use < 3; ++use) {
		PT_CHECK(step(spiky, {}, d).has_value());
	}
	PT_CHECK(spiky.toxicSpikes[1] == kToxicSpikesMost && spiky.toxicSpikes[0] == 0);
	PT_CHECK(spiky.battlers[0].pp[0] == 17);
	spiky.battlers[1].hp = 0;
	spiky.over = true;
	spiky.reserves = 1;
	spiky.reserve[0] = spiky.battlers[1];
	spiky.reserve[0].hp = spiky.reserve[0].maxHp;
	spiky.reserve[0].status = 0;
	Lcg drawn = spiky.rng;
	drawn.next();
	drawn.next();
	drawn.next();
	PT_CHECK(sendInNext(spiky, d).has_value());
	PT_CHECK(spiky.battlers[1].status == kBadlyPoisoned && spiky.rng == drawn);
	// Dragon Dance (battle.md, Dragon Dance): Attack and Speed +1; with Attack at +6, Speed still rises.
	BattleState dance = wild(3);
	dance.battlers[0].moves = {349, 0, 0, 0};
	dance.battlers[0].pp = {20, 0, 0, 0};
	dance.battlers[0].stages[Attack] = kMaxStage;
	PT_CHECK(step(dance, {}, d).has_value());
	// Speed rose though Attack could not; the foe's Growl may then take Attack one below the limit.
	const auto &danced = dance.battlers[0].stages;
	PT_CHECK(danced[Speed] == kNeutralStage + 1 && danced[Attack] >= kMaxStage - 1);
	// Rest (battle-moves.md, Rest): the poison cleared, asleep with the counter at 3, healed in full; at full
	// HP it fails with its PP spent.
	BattleState rest = wild(3);
	rest.battlers[0].moves = {156, 0, 0, 0};
	rest.battlers[0].pp = {10, 0, 0, 0};
	rest.battlers[0].hp = 5;
	rest.battlers[0].status = kPoisoned;
	BattleState rested = rest;
	PT_CHECK(step(rested, {}, d).has_value());
	PT_CHECK(rested.battlers[0].status == kRestSleep);
	// Healed, then at most a Tackle.
	PT_CHECK(rested.battlers[0].hp + d.moves[33].power > rested.battlers[0].maxHp);
	rest.battlers[0].hp = rest.battlers[0].maxHp;
	rest.battlers[0].status = 0;
	PT_CHECK(step(rest, {}, d).has_value());
	PT_CHECK(rest.battlers[0].status == 0 && rest.battlers[0].pp[0] == 9);
	// U-turn with no member to send: a plain hit, and the user stays; with one, the player's needs the
	// member chosen, and it comes in (battle-moves.md, U-turn).
	BattleState uturn = wild(3);
	uturn.battlers[0].moves = {369, 0, 0, 0};
	uturn.battlers[0].pp = {20, 0, 0, 0};
	const Battler user = uturn.battlers[0];
	BattleState benched = uturn;
	PT_CHECK(step(uturn, {}, d).has_value());
	PT_CHECK(uturn.battlers[1].hp < foeHp && uturn.battlers[0].species == user.species);
	benched.playerReserves = 1;
	benched.playerParty = 2;
	benched.playerBench[0] = user;
	benched.playerBench[0].species = 7;
	benched.playerBenchMember[0] = 1;
	BattleState unchosen = benched;
	PT_CHECK(!step(unchosen, {}, d).has_value());
	auto sent = step(benched, {.player = {Choice{.slot = 0, .passTo = 1}}}, d);
	PT_CHECK(sent && sent->playerForcedIn == 1 && benched.battlers[0].species == 7);
	// A hit at a type it cannot touch plays, with no damage (battle.md, A type it cannot touch).
	BattleState ghost = wild(3);
	ghost.battlers[1].types = {raw(Type::Ghost), raw(Type::Ghost)};
	const std::uint16_t ghostHp = ghost.battlers[1].hp;
	auto spooked = step(ghost, {}, d);
	PT_CHECK(spooked.has_value() && ghost.battlers[1].hp == ghostHp);
	if (spooked) {
		const auto mine = std::ranges::find_if(spooked->actions, [](const Action &a) { return a.battler == 0; });
		PT_CHECK(mine != spooked->actions.end() && mine->damage == 0);
	}
	// A multi-strike move there too: no strike lands (battle.md, A type it cannot touch).
	BattleState twice = wild(3);
	twice.battlers[1].types = {raw(Type::Ghost), raw(Type::Ghost)};
	twice.battlers[0].moves = {119, 0, 0, 0};
	twice.battlers[0].pp = {10, 0, 0, 0};
	auto doubled = step(twice, {}, d);
	PT_CHECK(doubled.has_value() && twice.battlers[1].hp == ghostHp);
	if (doubled) {
		const auto mine = std::ranges::find_if(doubled->actions, [](const Action &a) { return a.battler == 0; });
		PT_CHECK(mine != doubled->actions.end() && mine->strikes == 0 && mine->damage == 0);
	}
}

// Running (battle.md, Running): faster or Run Away gets away with no draw; slower, the sixth draw of the turn (after
// the choice and the four opening ones) mod 256 against speed × 128 / the foe's + 30 × tries, kept to a byte.
void running() {
	const Data d = data();
	auto slow = [](std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[0].speed = 50;
		s.battlers[1].speed = 100;
		s.battlers[1].moves = {33, 0, 0, 0};
		s.battlers[1].pp = {35, 0, 0, 0};
		return s;
	};
	auto drawing = [](std::uint16_t value) { return before(std::uint32_t{value} << 16 | 0x1234, 6); };
	BattleState s = slow(drawing(0x013F));  // 63: below 64
	auto t = step(s, {.run = true}, d);
	PT_CHECK(t && t->actions.empty() && s.over && s.ran && s.escapes == 1 && s.rng.state == (0x013Fu << 16 | 0x1234));
	PT_CHECK(!step(s, {.run = true}, d));  // over

	BattleState f = slow(drawing(0x0040));  // 64 fails: the enemy moves, then the closing pair
	t = step(f, {.run = true}, d);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 1 && !f.ran && f.escapes == 1 && f.turns == 1);
	PT_CHECK(t && f.rng.state == after(0x0040u << 16 | 0x1234, 2 + 3 + (t->actions[0].hit ? 4 : 2) + 2));

	BattleState wrap = slow(drawing(0x0011));  // 64 + 30 × 7 = 274, 18 as a byte
	wrap.escapes = 7;
	PT_CHECK(step(wrap, {.run = true}, d) && wrap.ran);
	wrap = slow(drawing(0x0012));
	wrap.escapes = 7;
	PT_CHECK(step(wrap, {.run = true}, d) && !wrap.ran && wrap.escapes == 8);

	BattleState away = slow(0x5EED);
	away.battlers[0].ability = raw(Ability::RunAway);
	PT_CHECK(step(away, {.run = true}, d) && away.ran && away.escapes == 0 && away.rng.state == after(0x5EED, 5));
	BattleState fast = slow(0x5EED);
	fast.battlers[0].speed = 101;
	PT_CHECK(step(fast, {.run = true}, d) && fast.ran && fast.rng.state == after(0x5EED, 5));
	auto loaded = load(save(fast));
	PT_CHECK(loaded && *loaded == fast);

	BattleState tie = slow(0x5EED);
	tie.battlers[0].speed = 100;
	PT_CHECK(!step(tie, {.run = true}, d));
	BattleState trainer = slow(0x5EED);
	trainer.kind = Kind::Trainer;
	PT_CHECK(!step(trainer, {.run = true}, d));
}

// Catching (battle.md, Catching): the catch value and the shake threshold as the harness measured them, a draw a
// shake until one fails, a Master Ball that catches whatever its draws, and no draw at a value of 255 or more.
void catching() {
	Data d = data();
	d.species.resize(400);
	d.species[396].catchRate = 255;
	Battler foe;
	foe.species = 396;
	foe.maxHp = 16;
	auto value = [&](std::uint16_t hp, std::uint16_t ball, std::uint32_t status = 0) {
		foe.hp = hp;
		auto v = catchValue(foe, ball, 255, status);
		return v ? *v : 0xFFFFFFFFu;
	};
	PT_CHECK(value(16, kPokeBall) == 85 && value(8, kPokeBall) == 170 && value(1, kPokeBall) == 244);
	PT_CHECK(value(13, kGreatBall) == 175 && value(12, kUltraBall) == 255 && value(16, kUltraBall) == 170);
	PT_CHECK(value(12, kPokeBall, 1) == 2 * 127 && value(16, kPokeBall, kFreezeBit) == 170 && value(16, kPokeBall, 0x40) == 127);
	PT_CHECK(value(16, 6) == 0xFFFFFFFFu);  // a Net Ball: not measured
	foe.hp = 14;
	auto onix = catchValue(foe, kGreatBall, 45, 0);  // 45 × 15 ÷ 10 = 67 first: 67 × 20 ÷ 48 = 27, not 28
	PT_CHECK(onix && *onix == 27 && shakeThreshold(27) == 0x9248);
	foe.maxHp = 0;
	PT_CHECK(!catchValue(foe, kPokeBall, 255, 0));
	PT_CHECK(shakeThreshold(85) == 0xC30B && shakeThreshold(170) == 0xF0F0 && shakeThreshold(233) == 0xFFFF);
	PT_CHECK(shakeThreshold(95) == 0xCCCC && shakeThreshold(116) == 0xD793 && shakeThreshold(138) == 0xE38D);
	PT_CHECK(shakeThreshold(1) == 0x4103 && shakeThreshold(0) == 0x4103);

	auto ready = [&](std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[1].species = 396;
		return s;
	};
	// The shakes after the choice and the four opening draws: the sixth draw on.
	auto shakesFrom = [](std::uint32_t seed, std::uint16_t below) {
		Lcg r{after(seed, 5)};
		int n = 0;
		while (n < 4 && r.next() < below)
			++n;
		return n;
	};
	int caught = 0, failed = 0;
	for (std::uint32_t k = 0; k < 64; ++k) {
		const std::uint32_t seed = 0x9E3779B9u * (k + 1);
		BattleState s = ready(seed);
		auto t = step(s, {.ball = kPokeBall}, d);
		const int want = shakesFrom(seed, 0xC30B);
		PT_CHECK(t && t->thrown && t->thrown->shakes == want && t->thrown->caught == (want == 4) && s.caught == (want == 4));
		if (!t || !t->thrown)
			continue;
		if (want == 4) {
			++caught;
			PT_CHECK(s.over && t->actions.empty() && s.rng.state == after(seed, 9) && s.turns == 1);
			PT_CHECK(!step(s, {.ball = kPokeBall}, d));
		} else {
			++failed;
			PT_CHECK(!s.over && t->actions.size() == 1 && t->actions[0].battler == 1 && s.turns == 1);
		}
	}
	PT_CHECK(caught > 0 && failed > 0);

	BattleState master = ready(before(0xFFFF0000, 6));  // its first shake fails
	auto t = step(master, {.ball = kMasterBall}, d);
	PT_CHECK(t && t->thrown && t->thrown->shakes == 0 && t->thrown->caught && master.caught && master.over);
	PT_CHECK(master.rng.state == 0xFFFF0000);
	auto loaded = load(save(master));
	PT_CHECK(loaded && *loaded == master);

	BattleState instant = ready(0x5EED);
	instant.battlers[1].hp = 1;
	t = step(instant, {.ball = kUltraBall}, d);  // 244 × 2 = 488
	PT_CHECK(t && t->thrown && t->thrown->shakes == 4 && instant.caught && instant.rng.state == after(0x5EED, 5));

	BattleState trainer = ready(0x5EED);
	trainer.kind = Kind::Trainer;
	PT_CHECK(!step(trainer, {.ball = kPokeBall}, d));
	BattleState both = ready(0x5EED);
	PT_CHECK(!step(both, {.run = true, .ball = kPokeBall}, d));
	BattleState tie = ready(0x5EED);
	tie.battlers[0].speed = tie.battlers[1].speed;
	PT_CHECK(!step(tie, {.ball = kPokeBall}, d));
	BattleState net = ready(0x5EED);
	PT_CHECK(!step(net, {.ball = 6}, d) && net == ready(0x5EED));
}

// An item on the fighter (battle.md, Healing items): healed at once within its maximum, then the four opening draws,
// a pair, the enemy's move and the closing pair (their draws: the replay of the game's turns); 0 for an item used on
// another member.
void healing() {
	const Data d = data();
	BattleState s = wild(0x5EED);
	s.battlers[0].hp = 10;
	auto t = step(s, {.heal = 20}, d);
	PT_CHECK(t && t->healed == 13 && t->actions.size() == 1 && t->actions[0].battler == 1 && s.turns == 1);
	PT_CHECK(t && s.battlers[0].hp == 23 - t->actions[0].damage);
	BattleState other = wild(0x5EED);
	t = step(other, {.heal = 0}, d);  // the fighter at full HP: the item went to another member
	PT_CHECK(t && t->healed == 0 && other.turns == 1);
	BattleState full = wild(0x5EED);
	PT_CHECK(!step(full, {.heal = 20}, d) && full == wild(0x5EED));
	BattleState both = wild(0x5EED);
	both.battlers[0].hp = 10;
	PT_CHECK(!step(both, {.ball = kPokeBall, .heal = 20}, d));
	BattleState tie = wild(0x5EED);
	tie.battlers[0].hp = 10;
	tie.battlers[0].speed = tie.battlers[1].speed;
	PT_CHECK(!step(tie, {.heal = 20}, d));
	BattleState trainer = wild(0x5EED);  // items are played in trainer battles too
	trainer.kind = Kind::Trainer;
	trainer.battlers[0].hp = 10;
	PT_CHECK(step(trainer, {.heal = 20}, d).has_value());
}

// PT_BATTLE_TURNS: lines from battle_turns.py. "case NAME KIND FLAGS CRITS SEED FORCED ACTION", two "battler" lines,
// then one "turn" line per turn the game played: the generator and both battlers after it, and who moved first (2: the
// player ran away). ACTION is "move" (slot 0), "run", "turn1" (a switch to the "member" line's Pokémon on the first turn,
// then slot 0), "faint" (slot 0, and the member sent in after the player's faints, before the next turn's line) or
// "enemy" (slot 0, and the trainer's member sent in after its first faints: the "member" line's, or with "reserve"
// lines, the one nextMember picks of those).
struct Recorded {
	std::string name;
	BattleState start;
	std::optional<std::uint8_t> forced;
	bool run = false;
	std::string action;
	std::optional<Battler> member;
	struct Reserve {
		std::uint16_t species;
		std::array<std::uint16_t, 4> moves;
		std::uint32_t personality;
		std::optional<std::uint8_t> ability;  // the case's own, else the copied entry's
	};
	std::vector<Reserve> reserves;
	std::vector<Reserve> mine;  // the player's members after the first, copies of it (battle_turns.py)
	struct After {
		std::uint32_t rng;
		std::array<Battler, 2> battlers;
		int first;
	};
	std::vector<After> turns;
	bool growth = false;  // format 3: the battlers' experience, IVs and move-effect words are recorded
};

// A battler's words; with `growth` (format 3), the eleven after the condition word too.
bool readBattler(std::istringstream &in, Battler &b, bool growth) {
	unsigned v[41];
	for (std::size_t i = 0; i < (growth ? 41u : 30u); ++i)
		if (!(in >> v[i]))
			return false;
	b.species = std::uint16_t(v[0]);
	b.types = {std::uint8_t(v[1]), std::uint8_t(v[2])};
	b.level = std::uint8_t(v[3]);
	b.attack = std::uint16_t(v[4]);
	b.defence = std::uint16_t(v[5]);
	b.speed = std::uint16_t(v[6]);
	b.spAttack = std::uint16_t(v[7]);
	b.spDefence = std::uint16_t(v[8]);
	b.hp = std::uint16_t(v[9]);
	b.maxHp = std::uint16_t(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = std::uint16_t(v[11 + i]);
		b.pp[i] = std::uint8_t(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i)
		b.stages[i] = std::uint8_t(v[19 + i]);
	b.ability = std::uint8_t(v[27]);
	b.status = v[28];
	b.condition = v[29];
	if (growth) {
		b.personality = v[30];
		b.ivs = v[31];
		b.experience = v[32];
		for (std::size_t i = 0; i < 6; ++i)
			b.effort[i] = std::uint8_t(v[33 + i]);
		b.trainerId = v[39];
		b.moveEffects = v[40];
	}
	return true;
}

// The record's formats (tools/harness/battle_turns.py, FORMAT), the newest first, and the words of each line
// that carries battlers: a file of another version, or a line of another length, is refused whole rather than
// misread. Version 3 adds the personality, IVs, experience, effort values, trainer id and move-effect word.
constexpr std::string_view kFormat = "format battle_turns 3", kFormatTwo = "format battle_turns 2";
std::map<std::string, std::size_t> lineWords(std::size_t battlerWords) {
	return {{"battler", 2 + battlerWords}, {"member", 1 + battlerWords}, {"turn", 3 + 2 * battlerWords}};
}

std::vector<Recorded> readTurns(const char *path) {
	std::vector<Recorded> out;
	std::ifstream file(path);
	std::string line;
	const int version = pt::test::recordFormatOf(file, {kFormat, kFormatTwo}, path);
	if (version < 0) {
		PT_CHECK(false);
		return out;
	}
	const bool growth = version == 0;
	const auto kLineWords = lineWords(growth ? 41 : 30);
	for (std::size_t number = 2; std::getline(file, line); ++number) {
		std::istringstream in(line);
		std::string word;
		in >> word;
		if (auto words = kLineWords.find(word); words != kLineWords.end()) {
			std::istringstream count(line);
			const auto n = static_cast<std::size_t>(std::distance(std::istream_iterator<std::string>(count),
			                                                      std::istream_iterator<std::string>()));
			if (n != words->second) {
				std::printf("battle_turn_test: %s line %zu: %zu words, not %zu: record it again\n", path,
				            number, n, words->second);
				PT_CHECK(false);
				return {};
			}
		}
		if (word == "case") {
			Recorded r;
			std::string kind, forced, action;
			unsigned flags = 0, crits = 0, seed = 0;
			in >> r.name >> kind >> std::hex >> flags >> std::dec >> crits >> std::hex >> seed >> std::dec >> forced >> action;
			r.run = action == "run";
			r.action = action;
			r.start.kind = kind == "trainer" ? Kind::Trainer : Kind::Wild;
			r.start.aiFlags = flags;
			r.start.criticals = crits != 0;
			r.start.rng.state = seed;
			r.growth = growth;
			if (forced != "-")
				r.forced = std::uint8_t(std::stoi(forced));
			out.push_back(r);
		} else if (word == "member" && !out.empty()) {
			Battler m;
			PT_CHECK(readBattler(in, m, growth));
			out.back().member = m;
		} else if ((word == "reserve" || word == "mine") && !out.empty()) {
			unsigned species = 0, personality = 0;
			std::array<unsigned, 4> moves{};
			in >> species >> moves[0] >> moves[1] >> moves[2] >> moves[3] >> personality;
			unsigned ability = 0;
			// a reserve's own ability, when the case gives one
			std::optional<std::uint8_t> own;
			if (in >> ability)
				own = std::uint8_t(ability);
			(word == "mine" ? out.back().mine : out.back().reserves)
			    .push_back({std::uint16_t(species),
			                {std::uint16_t(moves[0]), std::uint16_t(moves[1]), std::uint16_t(moves[2]),
			                 std::uint16_t(moves[3])},
			                personality, own});
		} else if (word == "battler" && !out.empty()) {
			int i = 0;
			in >> i;
			PT_CHECK(readBattler(in, out.back().start.battlers[i & 1], growth));
		} else if (word == "turn" && !out.empty()) {
			Recorded::After a{};
			in >> std::hex >> a.rng >> std::dec >> a.first;
			PT_CHECK(readBattler(in, a.battlers[0], growth) && readBattler(in, a.battlers[1], growth));
			out.back().turns.push_back(a);
		}
	}
	return out;
}

void gamesTurns() {
	const char *rom = std::getenv("PT_ROM"), *turnsPath = std::getenv("PT_BATTLE_TURNS");
	if (rom == nullptr || turnsPath == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::size_t played = 0, same = 0, refused = 0, criticals = 0, misses = 0, faints = 0, forcedAway = 0, runs = 0,
	            escapes = 0, switches = 0, sentIn = 0, switchedOut = 0, throws = 0, caught = 0, shakes = 0, heals = 0,
	            paralyses = 0, fullyParalysed = 0, confused = 0, hurt = 0, drains = 0, inflicted = 0, slept = 0, frozen = 0, flinches = 0, strikes = 0, recoils = 0, residuals = 0, squeezes = 0, drops = 0, bides = 0;
	for (const Recorded &r : readTurns(turnsPath)) {
		BattleState s = r.start;
		bool enemySent = false;  // the trainer has one more
		const std::size_t switchesBefore = switches;
		// Each reserve: the member's copy with its species, types and moves (battle_turns.py). The ability stays the
		// copied entry's, as the game's battler shows, unless the case wrote its own.
		std::vector<Battler> reserves;
		for (const Recorded::Reserve &v : r.reserves) {
			Battler b = *r.member;
			b.species = v.species;
			b.types = d->species[v.species].types;
			b.moves = v.moves;
			b.ability = v.ability.value_or(b.ability);
			reserves.push_back(b);
		}
		if (r.action == "enemy" && r.member && reserves.empty())
			reserves.push_back(*r.member);
		s.reserves = static_cast<std::uint8_t>(reserves.size());
		s.enemyParty = static_cast<std::uint8_t>(1 + reserves.size());
		// The player's members after the first, on the bench as the battle begins, built as the trainer's
		// are.
		for (std::size_t i = 0; i < r.mine.size() && r.member; ++i) {
			Battler b = *r.member;
			b.species = r.mine[i].species;
			b.types = d->species[r.mine[i].species].types;
			b.moves = r.mine[i].moves;
			s.playerBench[i] = b;
			s.playerBenchMember[i] = static_cast<std::uint8_t>(i + 1);
		}
		if (!r.mine.empty()) {
			s.playerReserves = static_cast<std::uint8_t>(r.mine.size());
			s.playerParty = static_cast<std::uint8_t>(1 + r.mine.size());
		}
		for (std::size_t i = 0; i < reserves.size(); ++i) {
			s.reserve[i] = reserves[i];
			s.reserveMember[i] = static_cast<std::uint8_t>(i + 1);
		}
		for (std::size_t k = 0; k < r.turns.size(); ++k) {
			auto want = r.turns[k];
			std::optional<Battler> switchTo;
			if (r.action == "turn1" && k == 0)
				switchTo = r.member;
			std::optional<std::uint16_t> ball, heal;
			if (r.action.starts_with("ball"))
				ball = std::uint16_t(std::stoi(r.action.substr(4)));
			// A heal case uses its item whenever the fighter is hurt (battle_turns.py); the amounts are the items' (items.md).
			if (r.action.starts_with("heal") && s.battlers[0].hp < s.battlers[0].maxHp) {
				const std::map<int, std::uint16_t> amounts{{17, 20}, {26, 50}, {25, 200}, {24, 0xFFFF}, {23, 0xFFFF}};
				heal = amounts.at(std::stoi(r.action.substr(4)));
			}
			// A baton case picks the second member on the party screen after the player's Baton Pass.
			const auto passTo = r.action == "baton" ? std::optional<std::uint8_t>{1} : std::nullopt;
			const std::array<std::array<std::uint8_t, 4>, 2> ppBefore{s.battlers[0].pp, s.battlers[1].pp};
			const std::array<bool, 2> dancing{(s.battlers[0].condition & kRampageTurns) != 0,
			                                  (s.battlers[1].condition & kRampageTurns) != 0};
			const bool struggling = std::ranges::any_of(ppBefore, [](const auto &pp) {
				return std::ranges::all_of(pp, [](std::uint8_t v) { return v == 0; });
			});
			auto t = step(s,
			              {.player = {Choice{.slot = 0, .passTo = passTo}}, .enemySlot = r.forced,
			               .run = r.run, .switchTo = switchTo, .ball = ball, .heal = heal},
			              *d);
			switches += switchTo.has_value();
			faints += t && s.over && !s.ran && !s.caught;
			// With format 3 the fighter gains as the foe faints, as sim::wild gives it, before the next comes
			// in and before the record's line (battle.md, Experience; The trainer's next Pokémon). A format 2
			// record has no experience to replay.
			const bool foeDown =
				t && s.over && !s.ran && !s.caught && s.battlers[1].hp == 0 && s.battlers[0].hp > 0;
			const bool sending = foeDown && r.action == "enemy" && r.member && !enemySent;
			if (r.growth && foeDown) {
				PT_CHECK(switches == switchesBefore);  // the fighter alone took part
				// The save's own Turtwig: never traded. At the battle's last faint the record's line is taken
				// as the entry's experience is written, before the battler's level rises: only the experience
				// and effort values are compared then.
				Battler risen = s.battlers[0];
				PT_CHECK(gain(risen, s.battlers[1], s.kind, *d, false).has_value());
				if (sending) {
					s.battlers[0] = risen;
				} else {
					s.battlers[0].experience = risen.experience;
					s.battlers[0].effort = risen.effort;
				}
			}
			if (sending) {
				enemySent = true;
				PT_CHECK(sendInNext(s, *d).has_value());
				++sentIn;
			}
			switchedOut += t && t->enemySwitched.has_value();
			if (t && r.action == "faint" && r.member && s.over && s.battlers[0].hp == 0 && s.battlers[1].hp > 0) {
				PT_CHECK(sendIn(s, *r.member).has_value());
				++sentIn;
			}
			++played;
			if (!t) {
				++refused;
				std::printf("battle_turn_test: %s turn %zu refused: %s\n", r.name.c_str(), k + 1, t.error().message.c_str());
				break;
			}
			for (const Action &a : t->actions) {
				criticals += a.critical;
				misses += !a.hit;
				paralyses += a.paralysedTarget;
				confused += a.confusedTarget;
				drains += a.drained > 0;
				inflicted += a.statusTarget;
				drops += a.lowered;
				bides += a.move == 117 && a.damage > 0;
				strikes += a.strikes;
				recoils += a.recoiled > 0;
			}
			slept += std::size_t{t->slept[0]} + t->slept[1];
			frozen += std::size_t{t->frozen[0]} + t->frozen[1];
			flinches += std::size_t{t->flinched[0]} + t->flinched[1];
			residuals += std::size_t{t->residual[0] > 0} + (t->residual[1] > 0);
			squeezes += std::size_t{t->squeezed[0] > 0} + (t->squeezed[1] > 0);
			fullyParalysed += std::size_t{t->fullyParalysed[0]} + t->fullyParalysed[1];
			hurt += std::size_t{t->hurtItself[0]} + t->hurtItself[1];
			runs += r.run;
			escapes += s.ran;
			forcedAway += r.forced && *r.forced != t->enemyChoice;
			throws += t->thrown.has_value();
			heals += t->healed.has_value();
			caught += s.caught;
			if (t->thrown)
				shakes += t->thrown->shakes;
			// A battle that ends in a faint is compared without the generator (battle.md, Fainting).
			int first = s.ran ? 2 : s.caught ? 3 : t->actions.empty() ? -1 : t->actions.front().battler;
			// The recorder takes the first mover as the first side whose PP falls (battle_turns.py): in
			// Petal Dance's later turns, which spend none, the dancer is passed over when the other side's
			// PP falls. SolarBeam's strike turn, which spends none either, is recorded by turn order.
			const auto spent = [&](int b) {
				const auto i = static_cast<std::size_t>(b);
				return b >= 0 && b < 2 && s.battlers[i].pp != ppBefore[i];
			};
			const bool dancer = first >= 0 && first < 2 && dancing[static_cast<std::size_t>(first)];
			if (dancer && !struggling && !spent(first) && spent(first ^ 1)) {
				first ^= 1;
			}
			// A format 2 record has no move-effect word (+0x80): Ingrain's roots show in the HP and draws.
			for (std::size_t b = 0; b < 2 && !r.growth; ++b) {
				want.battlers[b].moveEffects = s.battlers[b].moveEffects;
			}
			const bool ok = s.battlers[0] == want.battlers[0] && s.battlers[1] == want.battlers[1] && ((s.over && !s.ran && !s.caught) || s.rng.state == want.rng) &&
			                first == want.first;
			same += ok;
			if (!ok) {
				std::printf("battle_turn_test: %s turn %zu differs: hp %u/%u vs %u/%u, rng %08x vs %08x, first %d vs %d\n",
				            r.name.c_str(), k + 1, s.battlers[0].hp, s.battlers[1].hp, want.battlers[0].hp,
				            want.battlers[1].hp, s.rng.state, want.rng, first, want.first);
				break;
			}
		}
	}
	PT_CHECK(played > 0 && same == played);
	std::printf("battle_turn_test: the game's turns: %zu played, %zu the same, %zu refused; among them %zu critical hits, %zu "
	            "misses, %zu faints, %zu forced against the AI's choice, %zu runs, %zu escapes, %zu switches, %zu sent in "
	            "after a faint, %zu trainer switches out, %zu balls thrown, %zu shakes, %zu caught, %zu items used, %zu "
	            "kParalysed, %zu fully kParalysed, %zu confused, %zu hurt in confusion, %zu drains, %zu statuses given by a move, %zu turns asleep, %zu turns frozen, %zu flinch chances passed, %zu strikes of multi-hit moves, %zu recoils, %zu losses to poison or a burn, %zu to a hold, %zu stat drops by chance, %zu Bide releases\n",
	            played, same, refused, criticals, misses, faints, forcedAway, runs, escapes, switches, sentIn, switchedOut,
	            throws, shakes, caught, heals, paralyses, fullyParalysed, confused, hurt, drains, inflicted, slept, frozen, flinches, strikes, recoils, residuals, squeezes, drops, bides);
}

}  // namespace

// With PT_ROM and PT_BATTLE_MARSH set (tools/harness/battle_marsh.py writes the file), each recorded Great
// Marsh battle plays from its start: after each action the generator has made the recorded draws, the catch
// and flee bytes and the balls are as the next action found them, and the battle ends where the record does.
void gamesMarsh() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_MARSH");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::ifstream in(path);
	if (!pt::test::recordFormat(in, "format battle_marsh 1", path)) {
		PT_CHECK(false);
		return;
	}
	struct Step {
		char action = 0;
		std::vector<std::array<unsigned, 4>> draws;  // return address, catch byte, flee byte, balls
	};
	struct Case {
		std::string name;
		std::uint32_t seed = 0;
		unsigned species = 0, level = 0, hp = 0, maxHp = 0, balls = 0, catchByte = 0, fleeByte = 0;
		std::vector<Step> steps;
		bool over = false;
	};
	std::vector<Case> cases;
	for (std::string line; std::getline(in, line);) {
		std::istringstream l(line);
		std::string word;
		l >> word;
		if (word == "case") {
			cases.emplace_back();
			l >> cases.back().name;
		} else if (cases.empty()) {
			continue;
		} else if (word == "seed") {
			l >> std::hex >> cases.back().seed;
		} else if (word == "foe") {
			l >> cases.back().species >> cases.back().level >> cases.back().hp >> cases.back().maxHp;
		} else if (word == "start") {
			l >> cases.back().balls >> cases.back().catchByte >> cases.back().fleeByte;
		} else if (word == "action") {
			Step st;
			l >> st.action;
			for (std::string draw; l >> draw;) {
				std::array<unsigned, 4> v{};
				if (std::sscanf(draw.c_str(), "%x:%u:%u:%u", &v[0], &v[1], &v[2], &v[3]) == 4)
					st.draws.push_back(v);
			}
			cases.back().steps.push_back(st);
		} else if (word == "over") {
			int over = 0;
			l >> over;
			cases.back().over = over == 1;
		}
	}
	const std::map<char, MarshAction> actions{
		{'b', MarshAction::Ball}, {'t', MarshAction::Bait}, {'m', MarshAction::Mud}, {'r', MarshAction::Run}};
	std::size_t played = 0, same = 0, caught = 0, fled = 0, out = 0, ran = 0;
	for (const Case &c : cases) {
		BattleState s{.kind = Kind::Wild};
		s.marsh = true;
		s.balls = static_cast<std::uint16_t>(c.balls);
		s.marshCatch = static_cast<std::uint8_t>(c.catchByte);
		s.marshFlee = static_cast<std::uint8_t>(c.fleeByte);
		s.battlers[0] = s.battlers[1];
		// The lead's speed and the wild Pokemon's in battle_marsh.py's state; a tie case makes them equal.
		constexpr std::uint16_t kLeadSpeed = 9, kWildSpeed = 6;
		s.battlers[0].speed = kLeadSpeed;
		s.battlers[0].hp = s.battlers[0].maxHp = 1;  // standing, so the sorts compare it
		s.battlers[1].speed = c.name.starts_with("marsh-tie") ? kLeadSpeed : kWildSpeed;
		s.battlers[1].species = static_cast<std::uint16_t>(c.species);
		s.battlers[1].level = static_cast<std::uint8_t>(c.level);
		s.battlers[1].hp = static_cast<std::uint16_t>(c.hp);
		s.battlers[1].maxHp = static_cast<std::uint16_t>(c.maxHp);
		s.rng.state = c.seed;
		Lcg want{c.seed};
		for (std::size_t k = 0; k < c.steps.size(); ++k) {
			const Step &st = c.steps[k];
			++played;
			std::string why;
			if (!st.draws.empty() && (st.draws[0][1] != s.marshCatch || st.draws[0][2] != s.marshFlee ||
			                          st.draws[0][3] != s.balls))
				why += std::format(" bytes {} {} balls {} for {} {} {}", s.marshCatch, s.marshFlee, s.balls,
				                   st.draws[0][1], st.draws[0][2], st.draws[0][3]);
			auto t = step(s, {.marsh = actions.at(st.action)}, *d);
			if (!t) {
				std::printf("battle_turn_test: %s action %zu refused: %s\n", c.name.c_str(), k + 1,
				            t.error().message.c_str());
				break;
			}
			for (std::size_t i = 0; i < st.draws.size(); ++i)
				want.next();
			if (s.rng.state != want.state)
				why += std::format(" generator {:08x} for {:08x}", s.rng.state, want.state);
			// The battle ended in the case's last action when no touch after it drew, or when the action did
			// not end with the next menu's flee draw.
			constexpr unsigned kMenuFleeDraw = 0x02260B47;
			const bool last = k + 1 == c.steps.size();
			const bool ended = last && (c.over || st.draws.empty() || st.draws.back()[0] != kMenuFleeDraw);
			if (s.over != ended)
				why += std::format(" over {} for {}", s.over, ended);
			caught += s.caught;
			ran += s.ran;
			fled += t->marsh && t->marsh->fled;
			out += t->marsh && t->marsh->ballsOut;
			same += why.empty();
			if (!why.empty())
				std::printf("battle_turn_test: %s action %zu differs:%s\n", c.name.c_str(), k + 1,
				            why.c_str());
			if (s.over)
				break;
		}
	}
	std::printf("battle_turn_test: %zu of %zu Great Marsh actions the same; %zu caught, %zu fled, "
	            "%zu out of balls, %zu ran\n",
	            same, played, caught, fled, out, ran);
	PT_CHECK(played > 0 && same == played);
}

// With PT_ROM and PT_RANK_MOVES set, the moves the engine refuses ranked by the trainers that hold them, single
// battles first (battle-moves.md, The refused moves by use): each move's id, effect, the party slots that know
// it, the trainers it holds up and those it alone holds up, held items left aside. Ids and counts only.
void rankRefusedMoves() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr || std::getenv("PT_RANK_MOVES") == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(Error{"no ROM"}));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	struct Use {
		int slots = 0, trainers = 0, alone = 0;
	};
	std::map<std::uint16_t, Use> singles, doubles;
	int playable = 0, counted = 0;
	for (std::uint16_t t = 1; t < d->trainers.size(); ++t) {
		auto party = trainerParty(t, *d);
		if (!party || party->empty())
			continue;
		++counted;
		auto &uses = d->trainers[t].battleKind == 2 ? doubles : singles;
		std::set<std::uint16_t> refused;
		for (const Battler &b : *party) {
			for (std::uint16_t m : b.moves) {
				if (m != 0 && !played(m, *d)) {
					uses[m].slots += 1;
					refused.insert(m);
				}
			}
		}
		for (std::uint16_t m : refused) {
			uses[m].trainers += 1;
			uses[m].alone += refused.size() == 1;
		}
		playable += refused.empty();
	}
	std::printf("battle_turn_test: %d trainers, %d with no refused move\n", counted, playable);
	// Every kind of refusal a party holds up front: its moves, its held items and abilities the engine does
	// not play (battle.md, Abilities), and in a party of more than one the abilities the switch-out test and
	// the estimate after a faint refuse (ai_switch.cpp).
	std::map<std::string, Use> kinds;
	int clear = 0;
	for (std::uint16_t t = 1; t < d->trainers.size(); ++t) {
		auto party = trainerParty(t, *d);
		if (!party || party->empty() || d->trainers[t].battleKind == 2)
			continue;
		std::set<std::string> refused;
		for (const Battler &b : *party) {
			for (std::uint16_t m : b.moves) {
				if (m != 0 && !played(m, *d))
					refused.insert(std::format("move {} (effect {})", m, d->moves[m].effect));
			}
			if (!holdPlayed(b.item, *d) || (!holdInert(b.item, *d) && b.ability == kKlutz))
				refused.insert(std::format("item {}", b.item));
			if (!abilityPlayed(b, false))
				refused.insert(std::format("ability {}", b.ability));
			if (party->size() > 1 && (b.ability == Ability::Adaptability || b.ability == Ability::Normalize ||
			                          b.ability == Ability::WonderGuard))
				refused.insert(std::format("ability {} (switch or estimate)", b.ability));
		}
		for (const std::string &k : refused) {
			kinds[k].trainers += 1;
			kinds[k].alone += refused.size() == 1;
		}
		clear += refused.empty();
	}
	std::printf("battle_turn_test: single battles with nothing refused up front: %d\n", clear);
	std::vector<std::pair<std::string, Use>> top(kinds.begin(), kinds.end());
	std::ranges::sort(top, [](const auto &a, const auto &b) {
		return std::tie(b.second.trainers, b.second.alone) < std::tie(a.second.trainers, a.second.alone);
	});
	for (std::size_t i = 0; i < std::min<std::size_t>(top.size(), 30); ++i)
		std::printf("refused single %s: %d trainers, %d alone\n", top[i].first.c_str(),
		            top[i].second.trainers, top[i].second.alone);
	for (const auto &[kind, uses] : {std::pair{"single", &singles}, std::pair{"double", &doubles}}) {
		std::vector<std::pair<std::uint16_t, Use>> ranked(uses->begin(), uses->end());
		std::ranges::sort(ranked, [](const auto &a, const auto &b) {
			return std::tie(b.second.trainers, b.second.slots) < std::tie(a.second.trainers, a.second.slots);
		});
		for (const auto &[m, u] : ranked)
			std::printf("refused %s move %u effect %u: %d slots, %d trainers, %d alone\n", kind, m, d->moves[m].effect,
			            u.slots, u.trainers, u.alone);
	}
}

int main() {
	generator();
	turns();
	running();
	catching();
	healing();
	gamesTurns();
	gamesMarsh();
	rankRefusedMoves();
	return test::finish("battle_turn_test");
}
