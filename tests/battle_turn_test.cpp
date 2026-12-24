// The battle turn on synthetic moves (docs/re/battle.md): the generator, the turn's draws and order, and
// refusals. Running, catching, healing and the Great Marsh are in battle_turn_actions_test.cpp, the replay
// of recorded turns and the rank of refusals in battle_turn_record_test.cpp; one executable.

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
#include "battle_turn.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/effects.h"
#include "sim/battle/party.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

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
	BattleState started = begin(Kind::Wild, wild(0).battlers[0], wild(0).battlers[0], 0x310CFF19, true, d);
	PT_CHECK(started.rng.state == after(0x310CFF19, 8));
	PT_CHECK(begin(Kind::Wild, wild(0).battlers[0], wild(0).battlers[1], 0x310CFF19, true, d).rng.state ==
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
		const BattleState opened = begin(Kind::Wild, mine, theirs, 1, false, d);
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
	// Static (battle.md, Abilities): a contact hit on its holder paralyses the toucher 3 times in 10 with one
	// draw; no draw for a toucher with a status; Limber takes the draw and stays free; no contact, no draw.
	{
		Data touch = d;
		touch.moves[33].flags = kContact;
		const auto touched = [&](std::uint32_t seed, Ability holder, Ability toucher, std::uint32_t status,
		                         const Data &with) {
			BattleState one = wild(seed);
			one.battlers[1].ability = raw(holder);
			one.battlers[0].ability = raw(toucher);
			one.battlers[0].status = status;
			one.battlers[0].moves = {33, 0, 0, 0};
			one.battlers[0].pp = {35, 0, 0, 0};
			one.battlers[1].moves = {45, 0, 0, 0};
			one.battlers[1].pp = {40, 0, 0, 0};
			one.battlers[1].hp = one.battlers[1].maxHp = 999;
			PT_CHECK(step(one, {}, with).has_value());
			return one;
		};
		int paralysed = 0, limberSame = 0, flamesBurned = 0, spored = 0;
		constexpr int kSeeds = 60;
		for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
			const BattleState hit = touched(seed, Ability::Static, Ability::Overgrow, 0, touch);
			paralysed += (hit.battlers[0].status & kParalysed) != 0 ? 1 : 0;
			const BattleState flamed = touched(seed, Ability::FlameBody, Ability::Overgrow, 0, touch);
			flamesBurned += (flamed.battlers[0].status & kBurned) != 0 ? 1 : 0;
			PT_CHECK(touched(seed, Ability::FlameBody, Ability::WaterVeil, 0, touch).battlers[0].status == 0);
			// Effect Spore: poison, paralysis or sleep; Limber keeps the paralysis
			const BattleState spore = touched(seed, Ability::EffectSpore, Ability::Overgrow, 0, touch);
			spored += spore.battlers[0].status != 0 ? 1 : 0;
			const BattleState limbered = touched(seed, Ability::EffectSpore, Ability::Limber, 0, touch);
			PT_CHECK((limbered.battlers[0].status & kParalysed) == 0);
			const BattleState limber = touched(seed, Ability::Static, Ability::Limber, 0, touch);
			PT_CHECK(limber.battlers[0].status == 0);
			limberSame += limber.rng.state == hit.rng.state ? 1 : 0;
			const BattleState burned = touched(seed, Ability::Static, Ability::Overgrow, kBurned, touch);
			const BattleState plain = touched(seed, Ability::Overgrow, Ability::Overgrow, kBurned, touch);
			PT_CHECK(burned.rng.state == plain.rng.state);
			const BattleState far = touched(seed, Ability::Static, Ability::Overgrow, 0, d);
			const BattleState none = touched(seed, Ability::Overgrow, Ability::Overgrow, 0, d);
			PT_CHECK(far.rng.state == none.rng.state && far.battlers[0].status == 0);
		}
		PT_CHECK(paralysed > kSeeds / 6 && paralysed < kSeeds / 2);
		// Flame Body: the same draw; Water Veil keeps it
		PT_CHECK(flamesBurned > kSeeds / 6 && flamesBurned < kSeeds / 2);
		PT_CHECK(spored > kSeeds / 6 && spored < kSeeds / 2);
		PT_CHECK(limberSame == kSeeds);  // the paralysis acts only from the next move
	}
	// False Swipe (battle-moves.md, False Swipe): a hit that would knock its target out leaves it 1 HP.
	// Pressure (battle.md, Abilities): a move at its holder costs 2 PP, Withdraw at the user 1; PP stops at
	// 0.
	{
		Data swipe = d;
		swipe.moves[33].effect = raw(Effect::FalseSwipe);
		BattleState one = wild(5);
		one.battlers[0].moves = {33, 0, 0, 0};
		one.battlers[0].pp = {35, 0, 0, 0};
		one.battlers[0].attack = 400;
		one.battlers[1].hp = 3;
		one.battlers[1].moves = {45, 0, 0, 0};
		one.battlers[1].pp = {40, 0, 0, 0};
		auto played = step(one, {}, swipe);
		PT_CHECK(played.has_value() && (one.battlers[1].hp == 1 || !played->actions.front().hit));
		const auto paid = [&](std::uint16_t move, std::uint8_t pp) {
			BattleState two = wild(6);
			two.battlers[1].ability = raw(Ability::Pressure);
			two.battlers[0].moves = {move, 0, 0, 0};
			two.battlers[0].pp = {pp, 0, 0, 0};
			two.battlers[1].hp = two.battlers[1].maxHp = 999;
			PT_CHECK(step(two, {}, d).has_value());
			return pp - two.battlers[0].pp[0];
		};
		PT_CHECK(paid(33, 35) == 2);
		PT_CHECK(paid(110, 40) == 1);
		PT_CHECK(paid(33, 1) == 1);
	}
	// Water Absorb (battle.md, Abilities): Water Gun at its holder heals a quarter of its HP, up to the most, and
	// deals nothing, with the draws of a hit; Mold Breaker in the user lets it hit.
	{
		Data water = d;
		water.moves[55] = d.moves[33];
		water.moves[55].type = raw(Type::Water);
		const auto gunned = [&](std::uint32_t seed, Ability user, std::uint16_t hp) {
			BattleState one = wild(seed);
			one.battlers[0].ability = raw(user);
			one.battlers[0].moves = {55, 0, 0, 0};
			one.battlers[0].pp = {25, 0, 0, 0};
			one.battlers[1].ability = raw(Ability::WaterAbsorb);
			one.battlers[1].maxHp = 200;
			one.battlers[1].hp = hp;
			one.battlers[1].moves = {45, 0, 0, 0};
			one.battlers[1].pp = {40, 0, 0, 0};
			auto played = step(one, {}, water);
			PT_CHECK(played.has_value());
			return std::pair{one, *played};
		};
		for (std::uint32_t seed = 0; seed < 20; ++seed) {
			const auto [healed, turn] = gunned(seed, Ability::Overgrow, 120);
			const Action &gun = turn.actions.front().battler == 0 ? turn.actions.front() : turn.actions.back();
			PT_CHECK(healed.battlers[1].hp == 120 || healed.battlers[1].hp == 170);
			PT_CHECK(gun.damage == 0 && (gun.absorbed == 0 || gun.absorbed == 50));
			PT_CHECK(gunned(seed, Ability::Overgrow, 190).first.battlers[1].hp <= 200);
			PT_CHECK(gunned(seed, Ability::MoldBreaker, 120).first.battlers[1].hp <= 120);
		}
	}
	// Soundproof (battle.md, Abilities): Growl at its holder misses after the accuracy draw, unless the user
	// has Mold Breaker.
	{
		const auto growled = [&](std::uint32_t seed, Ability user) {
			BattleState one = wild(seed);
			one.battlers[1].ability = raw(Ability::Soundproof);
			one.battlers[0].ability = raw(user);
			one.battlers[0].moves = {45, 0, 0, 0};
			one.battlers[0].pp = {40, 0, 0, 0};
			auto played = step(one, {}, d);
			PT_CHECK(played.has_value());
			return std::pair{one, played ? played->actions.front().hit : false};
		};
		int broke = 0;
		for (std::uint32_t seed = 0; seed < 20; ++seed) {
			const auto [blocked, hit] = growled(seed, Ability::Overgrow);
			PT_CHECK(!hit && blocked.battlers[1].stages[Attack] == kNeutralStage);
			const auto [broken, through] = growled(seed, Ability::MoldBreaker);
			PT_CHECK(through == (broken.battlers[1].stages[Attack] < kNeutralStage));
			broke += through ? 1 : 0;
		}
		PT_CHECK(broke > 10);
	}
	// Hustle and Pure Power (battle.md, Abilities): the Attack before its stage times 3/2 or 2; a special
	// move's damage is the same; Hustle's physical accuracy is 80/100 of the move's.
	{
		const Battler plain = measured();
		const auto with = [&](Ability a, std::uint16_t attack) {
			Battler b = plain;
			b.ability = raw(a);
			b.attack = attack;
			return b;
		};
		const auto hit = [&](const Battler &by, std::uint8_t kind) {
			Move m = mv(Effect::PlainDamage, 1, 40, raw(Type::Normal), 100);
			m.kind = kind;
			const auto dealt = damage(by, plain, m, d.types, false, kRandomTop);
			return dealt ? int{*dealt} : -1;
		};
		const auto physical = raw(MoveKind::Physical), special = raw(MoveKind::Special);
		const std::uint16_t attack = plain.attack;
		PT_CHECK(hit(with(Ability::Hustle, attack), physical) ==
		         hit(with(Ability::Overgrow, static_cast<std::uint16_t>(attack * 3 / 2)), physical));
		PT_CHECK(hit(with(Ability::PurePower, attack), physical) ==
		         hit(with(Ability::Overgrow, static_cast<std::uint16_t>(attack * 2)), physical));
		PT_CHECK(hit(with(Ability::Hustle, attack), special) == hit(plain, special));
		Move tackle = mv(Effect::PlainDamage, 1, 40, raw(Type::Normal), 100);
		tackle.kind = physical;
		int landed = 0;
		for (std::uint16_t draw = 0; draw < 100; ++draw) {
			const auto landing = hits(with(Ability::Hustle, attack), plain, tackle, draw, false, false);
			landed += landing.value_or(false) ? 1 : 0;
		}
		PT_CHECK(landed == 80);
	}
	// Rivalry (battle.md, Abilities): power 125/100 at the attacker's own gender, 75/100 at the other, after
	// Thick Fat; nothing with a genderless one; refused without the genders.
	{
		Battler rival = measured();
		rival.ability = raw(Ability::Rivalry);
		const Battler plain = measured();
		const auto hit = [&](const Battler &by, const Battler &at, std::uint8_t power, std::uint8_t type,
		                     std::optional<Genders> genders) {
			const Move m = mv(Effect::PlainDamage, 1, power, type, 100);
			const auto dealt = damage(by, at, m, d.types, false, kRandomTop, false, Screened::None,
			                          Weather::None, genders);
			return dealt ? int{*dealt} : -1;
		};
		const std::uint8_t normal = raw(Type::Normal), fire = raw(Type::Fire);
		const Genders same{formats::kMale, formats::kMale}, other{formats::kMale, formats::kFemale};
		const Genders none{formats::kMale, formats::kGenderless};
		PT_CHECK(hit(rival, plain, 40, normal, same) == hit(plain, plain, 50, normal, same));
		PT_CHECK(hit(rival, plain, 40, normal, other) == hit(plain, plain, 30, normal, other));
		PT_CHECK(hit(rival, plain, 40, normal, none) == hit(plain, plain, 40, normal, none));
		PT_CHECK(hit(rival, plain, 40, normal, std::nullopt) == -1);
		Battler fat = plain;
		fat.ability = raw(Ability::ThickFat);
		PT_CHECK(hit(rival, fat, 40, fire, same) == hit(plain, plain, 25, fire, same));  // 40, 20, 25
		// Heatproof halves a Fire move's power, not a Normal one's, and Mold Breaker passes it.
		Battler heat = plain, breaker = plain;
		heat.ability = raw(Ability::Heatproof);
		breaker.ability = raw(Ability::MoldBreaker);
		PT_CHECK(hit(plain, heat, 40, fire, none) == hit(plain, plain, 20, fire, none));
		PT_CHECK(hit(plain, heat, 40, normal, none) == hit(plain, plain, 40, normal, none));
		PT_CHECK(hit(breaker, heat, 40, fire, none) == hit(breaker, plain, 40, fire, none));
	}
	// Cute Charm and infatuation (battle.md, Abilities; Infatuation): a contact hit on its holder infatuates
	// a toucher of the other gender 3 times in 10; the same gender takes the draw and stays free. An
	// infatuated battler's move is stopped about half the time, with no PP spent; the holder leaving ends it.
	{
		Data touch = d;
		touch.moves[33].flags = kContact;
		constexpr std::uint8_t kEven = 127;  // a gender ratio: female below it in the personality's low byte
		for (formats::SpeciesRecord &r : touch.species) {
			r.genderRatio = kEven;
		}
		constexpr std::uint32_t kMaleLow = 0xFF, kFemaleLow = 0x00;
		const auto charmed = [&](std::uint32_t seed, std::uint32_t holderLow, std::uint32_t condition) {
			BattleState one = wild(seed);
			one.battlers[1].ability = raw(Ability::CuteCharm);
			one.battlers[1].personality = (one.battlers[1].personality & ~0xFFu) | holderLow;
			one.battlers[0].personality = (one.battlers[0].personality & ~0xFFu) | kMaleLow;
			one.battlers[0].condition = condition;
			one.battlers[0].moves = {33, 0, 0, 0};
			one.battlers[0].pp = {35, 0, 0, 0};
			one.battlers[1].moves = {45, 0, 0, 0};
			one.battlers[1].pp = {40, 0, 0, 0};
			one.battlers[1].hp = one.battlers[1].maxHp = 999;
			PT_CHECK(step(one, {}, touch).has_value());
			return one;
		};
		const std::uint32_t byFoe = kInfatuatedBy << 1;
		int infatuated = 0, stopped = 0;
		constexpr int kSeeds = 60;
		for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
			const BattleState other = charmed(seed, kFemaleLow, 0);
			infatuated += other.battlers[0].condition == byFoe ? 1 : 0;
			const BattleState same = charmed(seed, kMaleLow, 0);
			PT_CHECK(same.battlers[0].condition == 0 && same.rng.state == other.rng.state);
			const BattleState charmedBefore = charmed(seed, kFemaleLow, byFoe);
			const bool spent = charmedBefore.battlers[0].pp[0] == 34;
			stopped += spent ? 0 : 1;
			PT_CHECK(spent || charmedBefore.battlers[1].hp == 999);
		}
		PT_CHECK(infatuated > kSeeds / 6 && infatuated < kSeeds / 2);
		PT_CHECK(stopped > kSeeds / 4 && stopped < kSeeds * 3 / 4);
		BattleState gone = wild(0);
		gone.battlers[0].condition = byFoe | kConfusionTurns;
		let(gone, 1);
		PT_CHECK(gone.battlers[0].condition == kConfusionTurns);
	}
	// Thick Fat (battle.md, Abilities): a Fire or Ice move's power is halved at its holder, not past Mold
	// Breaker; with a pinch boost it is refused.
	{
		const Battler attacker = measured(), plain = measured();
		Battler fat = plain;
		fat.ability = raw(Ability::ThickFat);
		const Move fire = mv(Effect::PlainDamage, 1, 40, raw(Type::Fire), 100);
		const Move halved = mv(Effect::PlainDamage, 1, 20, raw(Type::Fire), 100);
		const Move normal = mv(Effect::PlainDamage, 1, 40, raw(Type::Normal), 100);
		const auto hit = [&](const Battler &by, const Battler &at, const Move &m) {
			const auto dealt = damage(by, at, m, d.types, false, kRandomTop);
			return dealt ? int{*dealt} : -1;
		};
		PT_CHECK(hit(attacker, fat, fire) == hit(attacker, plain, halved));
		PT_CHECK(hit(attacker, fat, normal) == hit(attacker, plain, normal));
		Battler breaker = attacker;
		breaker.ability = raw(Ability::MoldBreaker);
		PT_CHECK(hit(breaker, fat, fire) == hit(breaker, plain, fire));
		Battler pinched = attacker;
		pinched.ability = raw(Ability::Blaze);
		pinched.hp = 1;
		PT_CHECK(hit(pinched, fat, fire) == -1);
	}
	// Abilities (battle.md, Abilities): Color Change refuses the battle; Shed Skin only with a status.
	for (const auto &[ability, status, plays] : {std::tuple{Ability::ColorChange, std::uint32_t{0}, false},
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
	// The weather abilities (battle.md, Abilities): a lead's weather without end; with both leads holding
	// one, the slower one's stays.
	{
		Battler mine = wild(0).battlers[0], theirs = wild(0).battlers[1];
		theirs.ability = raw(Ability::SnowWarning);
		const BattleState hail = begin(Kind::Wild, mine, theirs, 1, false, d);
		PT_CHECK(hail.weather == Weather::Hail && hail.weatherLeft == kWeatherEndless);
		mine.ability = raw(Ability::Drought);
		mine.speed = static_cast<std::uint16_t>(theirs.speed + 1);
		PT_CHECK(begin(Kind::Wild, mine, theirs, 1, false, d).weather == Weather::Hail);
		mine.speed = static_cast<std::uint16_t>(theirs.speed - 1);
		PT_CHECK(begin(Kind::Wild, mine, theirs, 1, false, d).weather == Weather::Sun);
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

int main() {
	generator();
	turns();
	running();
	catching();
	healing();
	actionsBesideStatus();
	faintsAtTheEnd();
	reachAloft();
	gamesTurns();
	gamesMarsh();
	rankRefusedMoves();
	return test::finish("battle_turn_test");
}
