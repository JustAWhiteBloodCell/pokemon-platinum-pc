// Move effects that end a battler's turn or its battle (docs/re/battle.md; battle-moves.md): recoil that knocks its
// user out, Future Sight's landing, U-turn's knock-out, the last move the switch-out test reads; and some abilities (No Guard, Thick Fat).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/play_on.h"
#include "sim/battle/turn.h"

#include <functional>

using namespace pt;
using namespace pt::test::battle;

namespace {

constexpr std::uint16_t kGrowl = 45, kFutureSight = 125, kUTurn = 369;
constexpr std::uint16_t kWall = 60;  // a substitute's HP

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
	// Both down by one hit.
	s = against(kTakeDown, 1);
	s.battlers[0].hp = 1;
	t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.over && s.battlers[0].hp == 0 && s.battlers[1].hp == 0 && t->actions.size() == 1 && t->actions.front().recoiled == 1);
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
	BattleState s = against(kFutureSight, 200);
	(void)step(s, {.enemySlot = 0}, d);
	(void)step(s, {.enemySlot = 0}, d);
	const auto lands = step(s, {.enemySlot = 0}, d);
	const auto told = lands ? std::ranges::find(lands->ends, Turn::EndStep::Kind::Foreseen, &Turn::EndStep::kind) : decltype(lands->ends.begin()){};
	PT_CHECK(lands && told != lands->ends.end() && told->battler == 1 && lands->actions.at(told->count).foreseen &&
	         lands->actions.at(told->count).hit);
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

// What the screen is told of a touch and of a substitute (battle-view.md, The lines of a battle).
void toldToScreen() {
	Data d = data();
	d.moves[33].flags |= kContact;
	const auto played = [&](Ability ability, std::uint16_t foeHp, std::uint16_t decoy) {
		BattleState s = against(33, foeHp);
		s.battlers[1].ability = raw(ability);
		if (decoy != 0) {
			s.battlers[1].condition |= kSubstitute;
			s.substitute[1] = decoy;
		}
		const auto turn = step(s, {.enemySlot = 0}, d);
		PT_CHECK(turn && !turn->actions.empty());
		return turn ? *turn : Turn{};
	};
	const auto lost = [&](Ability ability, std::uint16_t foeHp, int share) {
		const Turn turn = played(ability, foeHp, 0);
		PT_CHECK(turn.touchLosses.size() == 1);
		if (turn.touchLosses.empty()) {
			return false;
		}
		const TouchLoss &loss = turn.touchLosses.front();
		const Action &touch = turn.actions[loss.action];
		const int most = against(33, foeHp).battlers[0].maxHp;
		return loss.battler == 0 && loss.by == 1 && loss.ability == raw(ability) && touch.battler == 0 && touch.damage > 0 &&
		       loss.hp <= most - most / share;
	};
	PT_CHECK(lost(Ability::RoughSkin, 200, 8) && lost(Ability::Aftermath, 1, 4));
	PT_CHECK(played(Ability::Aftermath, 200, 0).touchLosses.empty() && played(Ability::KeenEye, 200, 0).touchLosses.empty());
	const auto decoyed = [&](std::uint16_t left) {
		const Turn turn = played(Ability::RoughSkin, 200, left);
		const auto at = std::ranges::find(turn.actions, std::uint8_t{0}, &Action::battler);
		return at != turn.actions.end() && at->damage == 0 && turn.touchLosses.empty() ? at->decoy : Action::Decoy::None;
	};
	PT_CHECK(decoyed(1) == Action::Decoy::Gone && decoyed(150) == Action::Decoy::Hit);
}

// The touch at moves with their own damage (battle.md): Rough Skin's eighth and Aftermath's quarter from Counter, Bide,
// Seismic Toss and U-turn, and the toucher that falls to them, after an ordinary hit too.
void ownDamageTouches() {
	constexpr std::uint16_t kCounter = 68, kToss = 69, kBide = 117, kTackle = 33;
	Data d = data();
	d.moves[kCounter] = mv(Effect::Counter, raw(MoveKind::Physical), 1, 0, 100, -5);
	d.moves[kCounter].target = raw(Target::Varies);
	d.moves[kToss] = mv(Effect::LevelDamage, raw(MoveKind::Physical), 1, 0, 100);
	d.moves[kUTurn] = mv(Effect::UTurn, raw(MoveKind::Physical), 70, 0, 100);
	for (const std::uint16_t m : {kCounter, kToss, kBide, kUTurn, kTackle}) {
		d.moves[m].flags |= kContact;
	}
	struct End {
		std::vector<TouchLoss> losses;
		std::uint16_t hp = 0, foeHp = 0;
		bool over = false;
	};
	const auto played = [&](std::uint16_t move, Ability ability, std::uint16_t hp, std::uint16_t foeHp) {
		BattleState s = against(move, foeHp);
		s.battlers[0].hp = hp;
		s.battlers[1].ability = raw(ability);
		s.battlers[1].moves = {move == kCounter ? kTackle : kGrowl, 0, 0, 0};
		if (move == kBide) {  // about to be let go
			s.battlers[0].condition = kBideLock | kBideTurn;
			s.stored[0] = 10;
			s.struckBy[0] = 1;
		}
		const auto turn = step(s, {.enemySlot = 0}, d);
		PT_CHECK(turn.has_value());
		return End{turn ? turn->touchLosses : std::vector<TouchLoss>{}, s.battlers[0].hp, s.battlers[1].hp, s.over};
	};
	const auto lost = [](const End &e, Ability by, int share) {
		return !e.losses.empty() && e.losses.back().by == 1 && e.losses.back().ability == raw(by) && e.losses.back().hp == e.hp && e.hp <= 200 - 200 / share;
	};
	for (const std::uint16_t move : {kCounter, kToss, kBide, kUTurn}) {
		const End rough = played(move, Ability::RoughSkin, 200, 200);
		PT_CHECK(rough.foeHp < 200 && !rough.over && lost(rough, Ability::RoughSkin, 8));
		const End last = played(move, Ability::Aftermath, 200, 1);
		PT_CHECK(last.foeHp == 0 && last.over && lost(last, Ability::Aftermath, 4));
	}
	for (const std::uint16_t move : {kToss, kBide, kUTurn, kTackle}) {
		const End fell = played(move, Ability::RoughSkin, 25, 200);  // an eighth of its 200
		PT_CHECK(fell.hp == 0 && fell.foeHp > 0 && fell.over);
		const End both = played(move, Ability::Aftermath, 50, 1);
		PT_CHECK(both.hp == 0 && both.foeHp == 0 && both.over);
	}
}

namespace {

// A Ghost's Curse fails at a substitute and costs nothing; Bide and Spit Up go to it as any hit, and Bide
// strikes a Ghost (battle-moves-3.md, What a substitute keeps off; Bide).
void lastAtASubstitute() {
	Data d = data();
	constexpr std::uint16_t kMove = 90;
	constexpr std::uint16_t kHp = 200, kStored = 10;
	struct Told {
		BattleState after;
		Action action;
	};
	const auto played = [&](Effect effect, std::uint8_t power, std::uint16_t wall, const auto &edit) {
		d.moves[kMove] = mv(effect, raw(power == 0 ? MoveKind::Status : MoveKind::Physical), power, 0, effect == Effect::SpitUp ? 100 : 0);
		d.moves[kMove].target = raw(effect == Effect::Bide ? Target::User : Target::Chosen);
		BattleState s = against(kMove, kHp);
		if (wall != 0) {
			s.battlers[1].condition |= kSubstitute;
			s.substitute[1] = wall;
		}
		edit(s);
		const auto turn = step(s, {.enemySlot = 0}, d);
		PT_CHECK(turn && !turn->actions.empty());
		return Told{s, turn && !turn->actions.empty() ? turn->actions[0] : Action{}};
	};
	const auto ghost = [](std::uint8_t who) {
		return [who](BattleState &s) { s.battlers[who].types = {raw(Type::Ghost), raw(Type::Ghost)}; };
	};
	const Told kept = played(Effect::Curse, 0, kWall, ghost(0)), cursed = played(Effect::Curse, 0, 0, ghost(0));
	PT_CHECK(kept.action.outcome == Outcome::Fails && kept.after.battlers[0].hp == kHp && (kept.after.battlers[1].condition & kCursed) == 0);
	PT_CHECK(cursed.after.battlers[0].hp == kHp / 2 && (cursed.after.battlers[1].condition & kCursed) != 0);

	const auto release = [&](BattleState &s) {
		s.battlers[0].condition |= kBideLock | kBideTurn;
		s.stored[0] = kStored;
		s.struckBy[0] = 1;
	};
	const Told freed = played(Effect::Bide, 1, kWall, release), broke = played(Effect::Bide, 1, 1, release);
	PT_CHECK(freed.after.substitute[1] == kWall - 2 * kStored && freed.after.battlers[1].hp == kHp && freed.action.decoy == Decoy::Hit);
	PT_CHECK(broke.action.decoy == Decoy::Gone && broke.after.battlers[1].hp == kHp && (broke.after.battlers[1].condition & kSubstitute) == 0);
	const Told haunted = played(Effect::Bide, 1, 0, [&](BattleState &s) {
		release(s);
		ghost(1)(s);
	});
	PT_CHECK(haunted.after.battlers[1].hp == kHp - 2 * kStored);

	const Told spat = played(Effect::SpitUp, 1, kWall, [](BattleState &s) { s.stockpile[0] = 1; });
	PT_CHECK(spat.after.substitute[1] < kWall && spat.after.battlers[1].hp == kHp && spat.after.stockpile[0] == 0);
}

}  // namespace

// Moves at a battler behind a substitute (battle-moves-3.md, What a substitute keeps off): it takes the damage, keeps off
// what the hit would give and most status moves, and lets some through; what the hit costs or gives its user stays.
void behindASubstitute() {
	Data d = data();
	constexpr std::uint16_t kMove = 90;
	struct End {
		Battler self, foe;
		std::uint16_t left = 0;
		Outcome outcome = Outcome::Lands;
		std::vector<Blow> blows;
	};
	const auto played = [&](Effect effect, std::uint8_t power, std::uint16_t wall = kWall) {
		const MoveKind kind = power == 0 ? MoveKind::Status : MoveKind::Physical;
		d.moves[kMove] = mv(effect, raw(kind), power, 0, 100);
		d.moves[kMove].effectChance = 100;
		BattleState s = against(kMove, 200);
		s.battlers[0].hp = 100;
		s.battlers[1].condition |= kSubstitute;
		s.substitute[1] = wall;
		const auto turn = step(s, {.enemySlot = 0}, d);
		PT_CHECK(turn && !turn->actions.empty());
		return turn && !turn->actions.empty()
		           ? End{s.battlers[0], s.battlers[1], s.substitute[1], turn->actions[0].outcome, turn->actions[0].blows}
		           : End{};
	};
	for (const Effect e : {Effect::ParalysisChance, Effect::PoisonChance, Effect::ConfusionChance, Effect::LowerDefenceChance, Effect::Trap}) {
		const End end = played(e, 20);
		PT_CHECK(end.left < kWall && end.foe.hp == 200 && end.foe.status == 0 && end.foe.condition == kSubstitute);
		PT_CHECK(end.foe.stages[Defence] == kNeutralStage);
	}
	PT_CHECK(played(Effect::Recoil, 40).self.hp < 100 && played(Effect::Drain, 40).self.hp > 100);
	PT_CHECK(played(Effect::HammerArm, 40).self.stages[Speed] == kNeutralStage - 1);
	const End broken = played(Effect::DoubleHit, 40, 1);  // the second blow is at the battler behind it
	PT_CHECK(broken.blows.size() == 2 && broken.blows[0].decoy == Decoy::Gone && broken.blows[1].decoy == Decoy::None);
	PT_CHECK(broken.foe.hp < 200 && broken.foe.hp == 200 - broken.blows[1].damage && (broken.foe.condition & kSubstitute) == 0);
	for (const Effect e : {Effect::Poison, Effect::Confuse, Effect::LowerAttack, Effect::LeechSeed, Effect::Yawn, Effect::Swagger}) {
		const End end = played(e, 0);
		PT_CHECK(end.outcome == Outcome::Fails && end.left == kWall && end.foe.status == 0 && end.foe.condition == kSubstitute);
		PT_CHECK(end.foe.stages[Attack] == kNeutralStage && (end.foe.moveEffects & kSeeded) == 0);
	}
	PT_CHECK((played(Effect::Torment, 0).foe.condition & kTormented) != 0);
	lastAtASubstitute();
}

// Flag 2's paralysing move (battle.md, Sleep and Thunder Wave) beside Tackle: nearly always the choice at a faster target,
// and as often as a tie gives at a slower one.
void paralysisExpert() {
	Data d = data();
	constexpr std::uint16_t kWave = 90;
	constexpr int kSeeds = 128;
	d.moves[kWave] = mv(Effect::Paralyse, raw(MoveKind::Status), 0, 0, 100);
	const auto chosen = [&](std::uint16_t speed) {
		int n = 0;
		for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
			BattleState s = wild(seed * 0x10001);
			s.kind = Kind::Trainer;
			s.aiFlags = aiFlag::mask(aiFlag::Bit::Expert);
			s.battlers[0].speed = speed;
			s.battlers[1].speed = 80;
			s.battlers[1].moves = {kWave, 33, 0, 0};
			s.battlers[1].pp = {20, 35, 0, 0};
			const auto slot = chooseEnemy(s, d);
			PT_CHECK(slot.has_value());
			n += slot && *slot == 0;
		}
		return n;
	};
	PT_CHECK(chosen(200) > kSeeds * 4 / 5);
	const int even = chosen(20);
	PT_CHECK(even > kSeeds / 4 && even < kSeeds * 3 / 4);
}

// The trainer's Substitute (battle-moves-3.md, Substitute) beside Tackle: never with one up or too little HP, and less often
// as its HP falls.
void substituteChoice() {
	Data d = data();
	constexpr std::uint16_t kDoll = 90;
	d.moves[kDoll] = mv(Effect::Substitute, raw(MoveKind::Status), 0, 0, 0);
	const auto chosen = [&](aiFlag::Bit flag, std::uint16_t hp, std::uint32_t condition) {
		int n = 0;
		for (std::uint32_t seed = 0; seed < 64; ++seed) {
			BattleState s = wild(seed * 0x10001);
			s.kind = Kind::Trainer;
			s.aiFlags = aiFlag::mask(flag);
			s.battlers[1].moves = {kDoll, 33, 0, 0};
			s.battlers[1].pp = {10, 35, 0, 0};
			s.battlers[1].hp = hp;
			s.battlers[1].maxHp = 200;
			s.battlers[1].condition = condition;
			const auto slot = chooseEnemy(s, d);
			PT_CHECK(slot.has_value());
			n += slot && *slot == 0;
		}
		return n;
	};
	using aiFlag::Bit;
	PT_CHECK(chosen(Bit::Basic, 200, 0) > 0 && chosen(Bit::Basic, 200, kSubstitute) == 0);
	PT_CHECK(chosen(Bit::Basic, 50, 0) == 0 && chosen(Bit::Basic, 52, 0) > 0);
	PT_CHECK(chosen(Bit::Expert, 200, 0) > chosen(Bit::Expert, 90, 0));
}

namespace {

// Pursuit at a switch in a single battle (battle-moves.md, Pursuit), `start`'s trainer switching out on most seeds: asleep it
// does not chase; one it fells gives its experience before the next is in, and waits no more.
void chasesOut(const Data &plain, const std::function<BattleState(std::uint32_t)> &start) {
	constexpr std::uint16_t kChase = 90;
	constexpr std::uint32_t kSeeds = 32;
	Data d = plain;
	d.moves[kChase] = mv(Effect::Pursuit, 0, 40, raw(Type::Dark), 100);
	for (const bool asleep : {false, true}) {
		int chased = 0, kept = 0;
		for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
			BattleState s = start(seed);
			s.reserves = 1;
			s.battlers[0].moves = {kChase, 0, 0, 0};
			s.battlers[0].pp = {20, 0, 0, 0};
			s.battlers[0].status = asleep ? 3 : 0;
			s.battlers[1].hp = 1;
			int shared = 0;
			const auto turn = step(s, {.foeFell = [&](BattleState &now, Turn &) -> Result<void> {
				shared += now.battlers[1].hp == 0 && now.battlers[1].moves[0] == 10 ? 1 : 0;
				return {};
			}}, d);
			PT_CHECK(turn.has_value());
			if (!turn || !turn->enemySwitched) {
				continue;
			}
			PT_CHECK(s.battlers[1].hp == 50 && !s.over && s.battlers[0].pp[0] == (asleep ? 20 : 19));
			if (asleep) {
				++kept;
				PT_CHECK(s.reserves == 1 && s.reserve[0].hp == 1 && shared == 0);
			} else {
				++chased;
				PT_CHECK(s.reserves == 0 && shared == 1 && turn->actions.size() == 1 && turn->actions[0].damage == 1);
			}
		}
		PT_CHECK(asleep ? kept > 0 : chased > 0);
	}
}

}  // namespace

// A turn in which neither side uses a move (battle.md, Both sides' actions), and test c, which brings the trainer's second in:
// two Normal moves that do nothing to a Ghost, and a Fire move behind them.
void bothSidesAct() {
	Data d = data();
	constexpr std::uint16_t kXAttack = 57;
	d.partyUse.resize(468);
	d.partyUse[kXAttack][1] = 0x10;
	d.partyUse[kXAttack][15] = d.partyUse[kXAttack][16] = 1;
	const auto start = [](std::uint32_t seed) {
		BattleState s = wild(seed * 0x10001);
		s.kind = Kind::Trainer;
		s.battlers[0].types = {raw(Type::Ghost), raw(Type::Ghost)};
		s.battlers[1].moves = {10, 33, 0, 0};
		s.battlers[1].pp = {30, 30, 0, 0};
		s.reserve[0] = s.battlers[1];
		s.reserve[0].moves = {84, 0, 0, 0};
		s.reserve[0].hp = 50;
		s.reserveMember[0] = 1;
		s.enemyParty = 2;
		return s;
	};
	int out = 0;
	constexpr int kSeeds = 64;
	for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
		BattleState s = start(seed);
		s.reserves = 1;
		Battler in = s.battlers[0];
		in.hp = 60;
		const auto turn = step(s, {.switchTo = in}, d);
		PT_CHECK(turn && s.battlers[0].hp <= 60 && (!turn->enemySwitched || turn->actions.empty()));
		out += turn && turn->enemySwitched && s.battlers[1].hp == 50;
	}
	PT_CHECK(out > kSeeds / 2 && out < kSeeds);  // two draws of 1 in 2
	chasesOut(d, start);
	BattleState s = start(0);
	s.trainerItems = {kXAttack, 0, 0, 0};
	s.battlers[0].hp = 10;
	s.battlers[0].maxHp = 50;
	const auto turn = step(s, {.heal = std::uint16_t{20}}, d);
	PT_CHECK(turn && turn->healed == 20 && turn->trainerItem[1] == kXAttack && turn->actions.empty());
	PT_CHECK(s.battlers[0].hp == 30 && s.battlers[1].stages[Attack] == kNeutralStage + 1);
}

// What runs out at a turn's end goes first, before the weather, a kind for both sides at a time, and Gravity last
// (battle-moves.md, Reflect and Light Screen); each is told once, as its count gets to 0.
void runsOut() {
	using Step = Turn::EndStep;
	const Data d = data();
	BattleState s = against(45, 200);
	s.battlers[1].moves = {45, 0, 0, 0};
	s.screens = {{{2, 1}, {1, 0}}};
	s.mist = {0, 1};
	s.safeguard = {1, 0};
	s.tailwind = {0, 1};
	s.chant = {1, 0};
	s.gravity = 1;
	s.weather = Weather::Rain;
	s.weatherLeft = 1;
	const auto over = [](MoveId move, std::uint8_t side) { return Step{.kind = Step::Kind::Over, .battler = side, .move = raw(move)}; };
	const auto first = step(s, {.enemySlot = 0}, d);
	PT_CHECK(first && first->ends == (std::vector<Step>{over(MoveId::Reflect, 1), over(MoveId::LightScreen, 0), over(MoveId::Mist, 1),
	                                                   over(MoveId::Safeguard, 0), over(MoveId::Tailwind, 1), over(MoveId::LuckyChant, 0),
	                                                   {.kind = Step::Kind::WeatherOff, .weather = std::to_underlying(Weather::Rain)},
	                                                   over(MoveId::Gravity, 0)}));
	const auto second = step(s, {.enemySlot = 0}, d);
	PT_CHECK(second && second->ends == std::vector<Step>{over(MoveId::Reflect, 0)});
	const auto third = step(s, {.enemySlot = 0}, d);
	PT_CHECK(third && third->ends.empty());
}

// What the screen is told of one that comes in (battle-view.md, What is said as one comes in), kept with the battle until the
// next turn begins.
void toldOfArrivals() {
	Data d = data();
	const BattleState at = against(33, 200);
	const auto lead = [&](Ability ability) {
		Battler in = at.battlers[0];
		in.ability = raw(ability);
		Battler foe = at.battlers[1];
		foe.moves = {33, 0, 0, 0};
		foe.ability = raw(Ability::Pressure);
		foe.item = 17;
		return begin(Kind::Trainer, in, foe, 7, false, d);
	};
	const auto by = [&](Ability ability) { return lead(ability).arrivals[0]; };
	PT_CHECK(by(Ability::Pressure).ability == raw(Ability::Pressure) && by(Ability::KeenEye).ability == 0);
	PT_CHECK(by(Ability::Forewarn).ability == raw(Ability::Forewarn) && by(Ability::Forewarn).told == 33);
	PT_CHECK(by(Ability::Frisk).told == 17 && by(Ability::Drizzle).ability == raw(Ability::Drizzle));
	const Arrival copied = by(Ability::Trace);
	PT_CHECK(copied.traced == raw(Ability::Pressure) && copied.tracedFrom == 1 && copied.ability == raw(Ability::Pressure));
	BattleState s = lead(Ability::Pressure);
	const auto loaded = load(save(s));
	PT_CHECK(loaded && *loaded == s && s.arrivals[1].ability == raw(Ability::Pressure));
	s.battlers[1].item = 0;  // Frisk's; a turn is not played beside it
	s.rocks[0] = true;
	s.toxicSpikes[0] = 2;
	Battler member = at.battlers[0];
	member.ability = 0;
	member.status = 0;
	member.types = {raw(Type::Normal), raw(Type::Normal)};
	const auto turn = step(s, {.enemySlot = 0, .switchTo = member}, d);
	PT_CHECK(turn && s.arrivals[0].species == member.species && s.arrivals[0].rocks == member.maxHp / 8 && s.arrivals[0].spikes == SpikesMet::BadlyPoisoned);
	PT_CHECK(s.arrivals[1] == Arrival{});
	PT_CHECK(step(s, {.enemySlot = 0}, d) && s.arrivals[0] == Arrival{});
}

// Toxic Spikes at one that comes in (battle-moves-3.md, Toxic Spikes): a Poison type on the ground takes the layers up, and
// Magic Guard, Immunity and Leaf Guard in sun keep it free; the layers then stay.
void spikesAtNewcomers() {
	const Data d = data();
	const auto after = [&](Type type, Ability ability, Weather weather = Weather::None) {
		BattleState s = against(33, 200);
		s.toxicSpikes[0] = 1;
		s.weather = weather;
		s.weatherLeft = 5;
		Battler in = s.battlers[0];
		in.types = {raw(type), raw(type)};
		in.ability = raw(ability);
		const auto turn = step(s, {.enemySlot = 0, .switchTo = in}, d);
		PT_CHECK(turn || weather == Weather::Sun);  // the rest of a turn beside Leaf Guard in sun is refused
		return std::pair{s.battlers[0].status, s.toxicSpikes[0]};
	};
	using After = std::pair<std::uint32_t, std::uint8_t>;
	PT_CHECK((after(Type::Normal, Ability{}) == After{kPoisoned, 1}));
	PT_CHECK((after(Type::Poison, Ability{}) == After{0, 0}));
	PT_CHECK((after(Type::Poison, Ability::Levitate) == After{0, 1}) && (after(Type::Poison, Ability::MagicGuard) == After{0, 1}));
	PT_CHECK((after(Type::Normal, Ability::Immunity) == After{0, 1}) && (after(Type::Normal, Ability::MagicGuard) == After{0, 1}));
	PT_CHECK((after(Type::Normal, Ability::LeafGuard) == After{kPoisoned, 1}));
	PT_CHECK((after(Type::Normal, Ability::LeafGuard, Weather::Sun) == After{0, 1}));
	// Used at a side whose battler knocked itself out: a layer, with a draw more than the use that fails at two.
	constexpr std::uint32_t kSeeds = 40;
	int down = 0;
	for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
		const auto used = [&](std::uint8_t layers) {
			BattleState s = against(390, 1);
			s.kind = Kind::Trainer;
			s.rng = Lcg{seed * 0x3D4C5B7u};
			s.battlers[0].speed = 1;
			s.battlers[1].speed = 999;
			s.battlers[1].condition = 4;  // confused for some turns more
			s.reserves = 1;
			s.reserve[0] = s.battlers[1];
			s.toxicSpikes[1] = layers;
			PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
			return s;
		};
		const BattleState taken = used(1), failed = used(kToxicSpikesMost);
		PT_CHECK(taken.toxicSpikes[1] == kToxicSpikesMost && failed.toxicSpikes[1] == kToxicSpikesMost);
		if (taken.battlers[1].hp == 0) {
			Lcg more = failed.rng;
			more.next();
			PT_CHECK(taken.rng == more);
			++down;
		}
	}
	PT_CHECK(down > 0);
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

// Who can't be switched out (battle.md, Kept in).
void keptInBattle() {
	const auto stays = [](Ability foe, auto change) {
		BattleState s = against(33, 200);
		s.battlers[0].types = {raw(Type::Normal), raw(Type::Normal)};
		s.battlers[0].ability = 0;
		s.battlers[1].ability = raw(foe);
		change(s);
		return mustStay(s, 0);
	};
	const auto typed = [](Type t) { return [t](BattleState &s) { s.battlers[0].types = {raw(Type::Normal), raw(t)}; }; };
	const auto able = [](Ability a) { return [a](BattleState &s) { s.battlers[0].ability = raw(a); }; };
	const auto plain = [](BattleState &) {};
	PT_CHECK(!stays(Ability{}, plain) && stays(Ability::ShadowTag, plain) && stays(Ability::ArenaTrap, plain));
	PT_CHECK(!stays(Ability::ShadowTag, able(Ability::ShadowTag)) && !stays(Ability::ArenaTrap, able(Ability::Levitate)));
	PT_CHECK(!stays(Ability::ArenaTrap, typed(Type::Flying)) && stays(Ability::ShadowTag, typed(Type::Flying)));
	PT_CHECK(stays(Ability::ArenaTrap, [&](BattleState &s) { typed(Type::Flying)(s), s.gravity = 1; }));
	PT_CHECK(!stays(Ability::ArenaTrap, [](BattleState &s) { s.battlers[0].moveEffects |= kMagnetRisen; }));
	PT_CHECK(!stays(Ability::MagnetPull, plain) && stays(Ability::MagnetPull, typed(Type::Steel)));
	PT_CHECK(!stays(Ability::ShadowTag, [](BattleState &s) { s.battlers[1].hp = 0; }));
	for (const std::uint32_t condition : {kHeld, kTrapTurn * 3}) {
		PT_CHECK(stays(Ability{}, [&](BattleState &s) { s.battlers[0].condition = condition; }));
	}
	PT_CHECK(stays(Ability{}, [](BattleState &s) { s.battlers[0].moveEffects = kRooted; }));

	// A run is stopped by the same, but not with Run Away; no turn is played, and only the foe's choice is drawn.
	BattleState s = against(33, 200);
	PT_CHECK(!runBarred(s));
	s.battlers[1].ability = raw(Ability::ShadowTag);
	PT_CHECK(runBarred(s) && runBarred(s)->by == 1);
	const std::uint32_t turns = s.turns;
	const auto run = step(s, {.run = true}, data());
	PT_CHECK(run && run->actions.empty() && !s.ran && s.turns == turns);
	s.battlers[0].ability = raw(Ability::RunAway);
	PT_CHECK(!runBarred(s));
	s.battlers[0].ability = 0;
	s.battlers[1].ability = 0;
	s.battlers[0].condition = kTrapTurn * 3;
	PT_CHECK(runBarred(s) && !runBarred(s)->by);
}
