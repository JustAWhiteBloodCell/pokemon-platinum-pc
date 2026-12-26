// Move effects that end a battler's turn or its battle (docs/re/battle.md; battle-moves.md): recoil that knocks its
// user out, Future Sight's landing, U-turn's knock-out, the last move the switch-out test reads; and some abilities (No Guard, Thick Fat).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

constexpr std::uint16_t kGrowl = 45, kFutureSight = 125, kUTurn = 369;

// The player's move against a foe that only growls, the player first.
BattleState against(std::uint16_t move, std::uint16_t foeHp) {
	BattleState s = wild(9);
	s.battlers[0].moves = {move, 0, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = 200;
	s.battlers[0].speed = 999;
	s.battlers[1].moves = {kGrowl, 0, 0, 0};
	s.battlers[1].hp = foeHp;
	s.battlers[1].maxHp = 200;
	return s;
}

// The same with a member of the player's behind.
BattleState withBench(BattleState s) {
	s.playerBench[0] = s.battlers[0];
	s.playerBench[0].moves = {33, 0, 0, 0};
	s.playerBenchMember[0] = 1;
	s.playerReserves = 1;
	s.playerParty = 2;
	return s;
}

}  // namespace

// Recoil (battle-moves.md, Recoil): the user's faint ends a wild battle with nobody behind it.
void recoilFaint() {
	Data d = data();
	constexpr std::uint16_t kTakeDown = 118;  // Close Combat's place in the fixture
	d.moves[kTakeDown] = mv(Effect::Recoil, 0, 90, 0, 100);
	BattleState s = against(kTakeDown, 200);
	s.battlers[0].hp = 1;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.over && s.battlers[0].hp == 0 && s.battlers[1].hp > 0 && s.battlers[1].hp < 200);
}

// Speed Boost (battle.md, Rough Skin and Speed Boost): not at the end of the turn its holder switches in, then at each.
void speedBoostIn() {
	const Data d = data();
	BattleState s = against(kGrowl, 200);
	Battler holder = s.battlers[0];
	holder.ability = raw(Ability::SpeedBoost);
	PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
	PT_CHECK(step(s, {.enemySlot = 0, .switchTo = holder}, d).has_value());
	PT_CHECK(s.battlers[0].ability == raw(Ability::SpeedBoost) && s.battlers[0].stages[Speed] == kNeutralStage);
	for (int risen = 1; risen <= 2; ++risen) {
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
		PT_CHECK(s.battlers[0].stages[Speed] == kNeutralStage + risen);
	}
}

// Future Sight (battle-moves.md, Future Sight): its landing reads no type and may knock the target out.
void futureSightEnds() {
	Data d = data();
	const auto due = [&](std::uint16_t foeHp, std::uint8_t type) {
		BattleState s = against(kFutureSight, foeHp);
		s.battlers[1].types = {type, type};
		for (int turn = 0; turn < 3 && !s.over; ++turn) {
			PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
		}
		return s;
	};
	constexpr std::uint8_t kGhost = 7;  // the fixture's Normal move does nothing to it
	const BattleState hit = due(200, kGhost), felled = due(1, 1);
	PT_CHECK(hit.battlers[1].hp < 200 && !hit.over && hit.foreseen[1] == 0);
	PT_CHECK(felled.over && felled.battlers[1].hp == 0 && felled.battlers[0].hp == 200);
}

// U-turn (battle-moves.md, U-turn) that knocks its target out: at a wild foe nobody goes back; at a trainer's with one
// more the switch still comes.
void uTurnFaint() {
	const Data d = data();
	BattleState alone = withBench(against(kUTurn, 1));
	auto won = step(alone, {.player = {Choice{.slot = 0, .passTo = 1}}, .enemySlot = 0}, d);
	PT_CHECK(won && alone.over && !won->playerForcedIn && alone.battlers[0].moves[0] == kUTurn);

	BattleState more = withBench(against(kUTurn, 1));
	more.kind = Kind::Trainer;
	more.reserves = 1;
	more.enemyParty = 2;
	more.reserve[0] = more.battlers[1];
	more.reserve[0].hp = 200;
	more.reserveMember[0] = 1;
	auto next = step(more, {.player = {Choice{.slot = 0, .passTo = 1}}, .enemySlot = 0}, d);
	PT_CHECK(next && next->playerForcedIn == 1 && more.battlers[0].moves[0] == 33 && more.battlers[1].hp == 0);
}

// The last move used on the trainer's Pokémon (battle.md, The trainer's switch-out test) holds until it has acted.
void lastMoveEnds() {
	const Data d = data();
	for (const bool playerFirst : {true, false}) {
		BattleState s = against(33, 200);
		s.kind = Kind::Trainer;
		s.battlers[0].speed = playerFirst ? 999 : 1;
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
		PT_CHECK(s.lastMove == (playerFirst ? 0 : 33) && !s.lastMoveUnknown);
	}
}

// Thick Fat (battle.md, Abilities): a Fire or Ice move's power is halved at its holder, not past Mold Breaker.
void thickFat() {
	const Data d = data();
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
	// Thick Fat halves before the pinch boost, Heatproof after it: 95 / 2 x 3 / 2 is 70, 95 x 3 / 2 / 2 is 71.
	Battler proof = plain;
	proof.ability = raw(Ability::Heatproof);
	const auto of = [&](std::uint8_t power) { return mv(Effect::PlainDamage, 1, power, raw(Type::Fire), 100); };
	PT_CHECK(hit(pinched, fat, of(95)) == hit(attacker, plain, of(70)));
	PT_CHECK(hit(pinched, proof, of(95)) == hit(attacker, plain, of(71)));
}

// The AI's memory of an ability (battle.md, The AI's memory of an ability): a message that names it is remembered until
// its holder goes, saved with the battle, and ends the guesses.
void shownAbility() {
	Data d = data();
	d.moves[33].flags |= kContact;
	constexpr std::uint16_t kMudSlap = 189;
	d.moves[kMudSlap] = mv(Effect::PlainDamage, 1, 20, raw(Type::Ground), 100);
	const auto shownBy = [&](Ability ability, std::uint16_t move, std::uint16_t foeHp) {
		BattleState s = against(move, foeHp);
		s.battlers[1].ability = raw(ability);
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
		const auto loaded = load(save(s));
		PT_CHECK(loaded && *loaded == s && s.shownAbility[0] == 0);
		return s.shownAbility[1];
	};
	PT_CHECK(shownBy(Ability::RoughSkin, 33, 200) == raw(Ability::RoughSkin));
	PT_CHECK(shownBy(Ability::RoughSkin, 33, 1) == 0);  // its holder fell
	PT_CHECK(shownBy(Ability::Levitate, kMudSlap, 200) == raw(Ability::Levitate));
	PT_CHECK(shownBy(Ability::Levitate, 33, 200) == 0);
	PT_CHECK(shownBy(Ability::KeenEye, 33, 200) == 0);
	// As its holder comes in, and the draws of the next choice at a species of two abilities.
	const auto draws = [&](Ability ability) {
		const BattleState at = against(33, 200);
		Battler two = at.battlers[0];
		two.species = 3;
		two.ability = raw(ability);
		BattleState s = begin(Kind::Trainer, two, at.battlers[1], 7, false, d);
		s.aiFlags = 1;
		s.battlers[1].moves = {33, 0, 0, 0};
		PT_CHECK(s.shownAbility[0] == (ability == Ability::KeenEye ? 0 : raw(ability)));
		const std::uint32_t opened = s.rng.state;
		PT_CHECK(chooseEnemy(s, d).has_value());
		int n = 0;
		while (n < 32 && after(opened, n) != s.rng.state) {
			++n;
		}
		return n;
	};
	PT_CHECK(draws(Ability::Pressure) + 2 == draws(Ability::KeenEye));
}

// No Guard on either battler (battle.md, Abilities): every move hits, its accuracy draw still made: a wild
// turn of two damaging moves draws 21 times, as when both hit.
void noGuard() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState g = wild(seed);
		g.battlers[1].moves = {33, 0, 0, 0};
		g.battlers[1].pp = {35, 0, 0, 0};
		g.battlers[seed % 2].ability = raw(Ability::NoGuard);
		auto gt = step(g, {}, d);
		PT_CHECK(gt && gt->actions[0].hit && (g.over || (gt->actions[1].hit && g.rng.state == after(seed, 21))));
	}
}
