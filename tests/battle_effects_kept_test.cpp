// What a type or an ability keeps off (docs/re/battle.md, What keeps a status off; Flash Fire; Guts), and the moves that
// fail by it.

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

using namespace pt;
using namespace pt::test::battle;

namespace {

constexpr std::uint16_t kTried = 130;  // the move under test, not the ROM's number

struct Tried {
	BattleState state;
	Turn turn;
	const Action &action() const { return turn.actions.front(); }
};

// The player's `move` at a wild one of `type` and `ability`, which answers with Growl.
std::optional<Tried> tried(Move move, std::uint8_t type, Ability theirs, Ability mine = {}) {
	Data d = data();
	d.moves[kTried] = move;
	BattleState s = wild(3);
	s.battlers[0].moves = {kTried, 0, 0, 0};
	s.battlers[0].ability = raw(mine);
	for (Battler &b : s.battlers) {
		b.hp = b.maxHp = 200;
	}
	s.battlers[1].types = {type, type};
	s.battlers[1].ability = raw(theirs);
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t.has_value() && !t->actions.empty());
	if (!t || t->actions.empty()) {
		return std::nullopt;
	}
	return Tried{s, *t};
}

void statusesKeptOff() {
	constexpr Ability kNone{};
	struct Row {
		Effect effect;
		std::uint8_t type;
		Ability ability;
		Outcome outcome;
	};
	const std::uint8_t normal = raw(Type::Normal);
	const std::array rows{
		Row{Effect::Poison, raw(Type::Poison), kNone, Outcome::Unaffected},
		Row{Effect::Toxic, raw(Type::Steel), kNone, Outcome::Unaffected},
		Row{Effect::WillOWisp, raw(Type::Fire), kNone, Outcome::Unaffected},
		Row{Effect::Poison, normal, Ability::Immunity, Outcome::Kept},
		Row{Effect::WillOWisp, normal, Ability::WaterVeil, Outcome::Kept},
		Row{Effect::Paralyse, normal, Ability::Limber, Outcome::Kept},
		Row{Effect::PutToSleep, normal, Ability::VitalSpirit, Outcome::Kept},
		Row{Effect::Yawn, normal, Ability::Insomnia, Outcome::Ineffective},
		Row{Effect::Confuse, normal, Ability::OwnTempo, Outcome::Kept},
	};
	for (const Row &row : rows) {
		const Move move = mv(row.effect, 2, 0, normal, 100);
		const auto kept = tried(move, row.type, row.ability);
		PT_CHECK(kept && kept->action().outcome == row.outcome && !kept->action().inflicted);
		const auto isFree = [](const Battler &b) { return b.status == 0 && b.condition == 0 && b.moveEffects == 0; };
		PT_CHECK(kept && isFree(kept->state.battlers[1]));
		// The same move lands where nothing keeps it off, and through an ability with Mold Breaker; there the ability ends
		// the status as the move is over.
		const auto lands = tried(move, normal, kNone);
		PT_CHECK(lands && lands->action().outcome == Outcome::Lands && !isFree(lands->state.battlers[1]));
		if (row.ability != kNone && row.effect != Effect::Yawn) {
			const auto broken = tried(move, normal, row.ability, Ability::MoldBreaker);
			PT_CHECK(broken && broken->action().inflicted && isFree(broken->state.battlers[1]));
			PT_CHECK(broken && std::ranges::contains(broken->turn.halts, Halt::Kind::Soothed, &Halt::kind));
		}
	}
	// Swagger at Own Tempo still raises its Attack, and confuses nobody.
	const auto proud = tried(mv(Effect::Swagger, 2, 0, normal, 100), normal, Ability::OwnTempo);
	PT_CHECK(proud && proud->state.battlers[1].stages[Attack] == 8 && proud->state.battlers[1].condition == 0 && proud->action().calm);
}

// A one-hit knock-out does nothing at Sturdy and is sure with No Guard, neither with a draw: the state of the generator is
// the same whatever its accuracy.
void knockOuts() {
	const Move drill = mv(Effect::OneHitKnockOut, 0, 1, raw(Type::Normal), 1);
	const auto held = tried(drill, raw(Type::Normal), Ability::Sturdy);
	PT_CHECK(held && held->action().outcome == Outcome::Kept && held->state.battlers[1].hp == 200);
	const auto sure = tried(drill, raw(Type::Normal), Ability::NoGuard);
	PT_CHECK(sure && sure->state.battlers[1].hp == 0);
	const auto mine = tried(drill, raw(Type::Normal), {}, Ability::NoGuard);
	PT_CHECK(mine && mine->state.battlers[1].hp == 0);
}

// Flash Fire takes a Fire move, Will-O-Wisp too, and its holder's own Fire moves are half again as strong from then on;
// Motor Drive turns an Electric move into a stage of Speed.
void kindled() {
	const Move ember = mv(Effect::PlainDamage, 1, 40, raw(Type::Fire), 100);
	for (const Move &move : {ember, mv(Effect::WillOWisp, 2, 0, raw(Type::Fire), 100)}) {
		const auto lit = tried(move, raw(Type::Normal), Ability::FlashFire);
		PT_CHECK(lit && lit->action().outcome == Outcome::Kindles && lit->state.battlers[1].kindled);
		PT_CHECK(lit && lit->state.battlers[1].hp == 200 && lit->state.battlers[1].status == 0);
		const auto saved = lit ? load(save(lit->state)) : load({});
		PT_CHECK(saved && saved->battlers[1].kindled && !saved->battlers[0].kindled);
	}
	const Data d = data();
	Battler holder = measured();
	const auto cold = damage(holder, measured(), ember, d.types, false, 100);
	holder.kindled = true;
	const auto hot = damage(holder, measured(), ember, d.types, false, 100);
	PT_CHECK(cold && hot && *hot - 2 == (*cold - 2) * 3 / 2);
	const Move tackle = mv(Effect::PlainDamage, 0, 40, raw(Type::Normal), 100);
	const auto other = damage(holder, measured(), tackle, d.types, false, 100);
	PT_CHECK(other && *other == damage(measured(), measured(), tackle, d.types, false, 100));
	forgetEffects(holder);
	PT_CHECK(!holder.kindled);
	const auto driven = tried(mv(Effect::PlainDamage, 1, 40, raw(Type::Electric), 100), raw(Type::Normal), Ability::MotorDrive);
	PT_CHECK(driven && driven->state.battlers[1].hp == 200 && driven->state.battlers[1].stages[Speed] == 7);
}

// SolarBeam's damage before the 2 is halved in rain, sand and hail, and not in sun.
void weakBeam() {
	const Data d = data();
	const Move &beam = d.moves[76];
	const auto in = [&](Weather w) {
		return damage(measured(), measured(), beam, d.types, false, 100, false, Screened::None, w).value_or(0);
	};
	const int clear = in(Weather::None);
	PT_CHECK(clear > 2 && in(Weather::Sun) == clear);
	for (const Weather w : {Weather::Rain, Weather::Sand, Weather::Hail}) {
		PT_CHECK(in(w) == (clear - 2) / 2 + 2);
	}
}

// A critical hit at Battle Armor is none, its draw made; Mold Breaker reads past it; Sniper's is three times the damage.
void criticals() {
	const Data d = data();
	const Move slash = mv(Effect::HighCritical, 0, 40, raw(Type::Normal), 100);
	const Battler plain = measured();
	Battler sniper = plain;
	sniper.ability = raw(Ability::Sniper);
	const auto once = damage(plain, plain, slash, d.types, false, 100), twice = damage(plain, plain, slash, d.types, true, 100);
	PT_CHECK(once && twice && *twice == *once * 2);
	PT_CHECK(damage(sniper, plain, slash, d.types, true, 100).value_or(0) == *once * 3);
	PT_CHECK(damage(sniper, plain, slash, d.types, false, 100).value_or(0) == *once);
	const auto struck = [&](Ability theirs, Ability mine, std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[0].condition = kFocused;
		s.battlers[0].moves = {kTried, 0, 0, 0};
		s.battlers[0].ability = raw(mine);
		s.battlers[1].ability = raw(theirs);
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = 900;
		Data with = d;
		with.moves[kTried] = slash;
		auto t = step(s, {.enemySlot = 0}, with);
		PT_CHECK(t.has_value() && !t->actions.empty());
		return std::pair{t && !t->actions.empty() && t->actions.front().critical, s.rng.state};
	};
	int seen = 0, lucky = 0;
	for (std::uint32_t seed = 0; seed < 60; ++seed) {
		const auto bare = struck({}, {}, seed), held = struck(Ability::ShellArmor, {}, seed);
		PT_CHECK(!held.first && held.second == bare.second);
		PT_CHECK(struck(Ability::BattleArmor, Ability::MoldBreaker, seed) == bare);
		seen += bare.first;
		lucky += struck({}, Ability::SuperLuck, seed).first;
	}
	PT_CHECK(seen > 10 && lucky > seen);  // 1 in 3, and 1 in 2
}

// Liquid Ooze hurts who drains it by what it would have fed them, Leech Seed's too, and not one with Magic Guard.
void oozes() {
	const Move absorb = mv(Effect::Drain, 1, 60, raw(Type::Normal), 100);
	const auto hurt = tried(absorb, raw(Type::Normal), Ability::LiquidOoze);
	PT_CHECK(hurt && hurt->action().oozed && hurt->action().damage > 1 && hurt->action().drained == 0);
	PT_CHECK(hurt && hurt->action().recoiled == hurt->action().damage / 2 && hurt->state.battlers[0].hp == 200 - hurt->action().recoiled);
	const auto guarded = tried(absorb, raw(Type::Normal), Ability::LiquidOoze, Ability::MagicGuard);
	PT_CHECK(guarded && !guarded->action().oozed && guarded->state.battlers[0].hp == 200);
	const Move seed = mv(Effect::LeechSeed, 2, 0, raw(Type::Grass), 100);
	const auto fed = tried(seed, raw(Type::Normal), Ability::LiquidOoze);
	PT_CHECK(fed && fed->state.battlers[1].hp == 175 && fed->state.battlers[0].hp == 175 && fed->turn.ends.back().oozed);
	const auto spared = tried(seed, raw(Type::Normal), Ability::LiquidOoze, Ability::MagicGuard);
	PT_CHECK(spared && spared->state.battlers[1].hp == 175 && spared->state.battlers[0].hp == 200);
}

// Yawn puts its target to sleep at the end of the next turn, but not one with Leaf Guard if sun is up then.
void drowsyInSun() {
	Data d = data();
	d.moves[kTried] = mv(Effect::Yawn, 2, 0, raw(Type::Normal), 100);
	for (const bool sunny : {false, true}) {
		BattleState s = wild(3);
		s.battlers[0].moves = {kTried, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[1].ability = raw(Ability::LeafGuard);
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
		s.weather = sunny ? Weather::Sun : Weather::None;
		s.weatherLeft = sunny ? 5 : 0;
		const auto t = step(s, {.enemySlot = 0}, d);
		const auto kind = sunny ? Turn::EndStep::Kind::StaysAwake : Turn::EndStep::Kind::Dozes;
		PT_CHECK(t && std::ranges::contains(t->ends, kind, &Turn::EndStep::kind) && (s.battlers[1].status != 0) == !sunny);
	}
}

// What keeps off a status given by a chance, and Synchronize's: an ability, a type, and Leaf Guard in sun, after the draw.
void chancesKeptOff() {
	Move slam = mv(Effect::ParalysisChance, 0, 40, raw(Type::Normal), 100), fang = mv(Effect::PoisonFang, 0, 40, raw(Type::Normal), 100);
	slam.effectChance = fang.effectChance = 100;
	const auto given = [](const Move &move, Ability theirs, Ability mine, Weather weather = Weather::None, std::uint8_t type = 0) {
		Battler user = measured(), target = measured();
		user.ability = raw(mine);
		user.types = {type, type};
		target.ability = raw(theirs);
		Lcg r{5};
		const bool got = move.effect == Effect::ParalysisChance ? chanceToParalyse(r, user, target, move, weather)
		                                                       : chanceToBurnOrPoison(r, user, target, move, weather);
		PT_CHECK(got == (target.status != 0) && r.state == after(5, 1));
		return std::pair{target.status, user.status};
	};
	constexpr Ability kNone{};
	PT_CHECK((given(slam, Ability::Limber, kNone) == std::pair{0u, 0u}));
	PT_CHECK((given(slam, Ability::Limber, Ability::MoldBreaker) == std::pair{kParalysed, 0u}));
	PT_CHECK((given(slam, Ability::LeafGuard, kNone, Weather::Sun) == std::pair{0u, 0u}));
	PT_CHECK((given(slam, Ability::LeafGuard, kNone) == std::pair{kParalysed, 0u}));
	PT_CHECK((given(slam, Ability::Synchronize, kNone) == std::pair{kParalysed, kParalysed}));
	PT_CHECK((given(slam, Ability::Synchronize, Ability::Limber) == std::pair{kParalysed, 0u}));
	PT_CHECK((given(fang, Ability::Synchronize, kNone) == std::pair{kBadlyPoisoned, kPoisoned}));
	PT_CHECK((given(fang, Ability::Synchronize, kNone, Weather::None, raw(Type::Poison)) == std::pair{kBadlyPoisoned, 0u}));
}

// Rapid Spin ends what holds its user and clears its own side, in one order; not the other side.
void spins() {
	Data d = data();
	d.moves[kTried] = mv(Effect::RapidSpin, 0, 20, raw(Type::Normal), 100);
	BattleState s = wild(3);
	s.battlers[0].moves = {kTried, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	s.battlers[1].hp = s.battlers[1].maxHp = 200;
	s.rocks = {true, true};
	s.toxicSpikes = {2, 1};
	s.battlers[0].moveEffects = kSeeded | 1u;
	const auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && !s.rocks[0] && s.rocks[1] && s.toxicSpikes[0] == 0 && s.toxicSpikes[1] == 1);
	const std::vector<Action::Blown> all{{raw(MoveId::LeechSeed)}, {raw(MoveId::ToxicSpikes)}, {raw(MoveId::StealthRock)}};
	PT_CHECK(t && t->actions.front().blown == all && (s.battlers[0].moveEffects & kSeeded) == 0);
}

// An uproar (battle-moves-3.md, Uproar) wakes a sleeper at the turn's end, or before its move, but not one with Soundproof; keeps off sleep moves,
// Yawn, Yawn's sleep and Rest; and ends with its user kept from moving, but not by sleep.
void uproars() {
	using End = Turn::EndStep::Kind;
	Data d = data();
	d.moves[kTried] = mv(Effect::Uproar, 0, 50, raw(Type::Normal), 100);
	d.moves[kTried].target = raw(Target::RandomFoe);
	constexpr std::uint16_t kSleeps = kTried + 1;
	d.moves.resize(std::max<std::size_t>(d.moves.size(), kSleeps + 1u));
	const auto played = [&](Effect theirs, auto change) {
		d.moves[kSleeps] = mv(theirs, 2, 0, raw(Type::Normal), 100);
		if (theirs == Effect::Rest) {
			d.moves[kSleeps].target = raw(Target::User);
		}
		BattleState s = wild(3);
		s.battlers[0].moves = {kTried, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		for (Battler &b : s.battlers) {
			b.hp = b.maxHp = 200;
			b.pp = {20, 0, 0, 0};
		}
		s.battlers[0].speed = 200;
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value() && (s.battlers[0].condition & kUproarTurns) >= 2 * kUproarTurn);
		s.battlers[0].condition = 2 * kUproarTurn;
		s.battlers[1].moves = {kSleeps, 0, 0, 0};
		change(s);
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		return Tried{s, t.value_or(Turn{})};
	};
	const auto sleeper = [](Ability ability, std::uint16_t speed) {
		return [=](BattleState &s) {
			s.battlers[1].status = 4;
			s.battlers[1].ability = raw(ability);
			s.battlers[0].speed = speed;
		};
	};
	const auto ended = [](const Tried &t, End kind) { return std::ranges::contains(t.turn.ends, kind, &Turn::EndStep::kind); };
	const auto outcome = [](const Tried &t) { return t.turn.actions.back().outcome; };
	const Tried before = played(Effect::LowerAttack, sleeper({}, 200)), proof = played(Effect::LowerAttack, sleeper(Ability::Soundproof, 200));
	PT_CHECK(before.state.battlers[1].status == 0 && before.turn.actions.size() == 2 && !ended(before, End::Roused));
	PT_CHECK(proof.state.battlers[1].status == 3);
	const Tried after = played(Effect::LowerAttack, [&](BattleState &s) {
		sleeper({}, 1)(s);
		s.battlers[0].condition = 0;
	});
	PT_CHECK(after.state.battlers[1].status == 0 && ended(after, End::Roused));

	const auto plain = [](BattleState &) {};
	const Tried spore = played(Effect::PutToSleep, plain), yawn = played(Effect::Yawn, plain);
	PT_CHECK(spore.state.battlers[0].status == 0 && outcome(spore) == Outcome::Sleepless);
	PT_CHECK((yawn.state.battlers[0].moveEffects & kDrowsy) == 0 && !yawn.turn.actions.back().hit);
	const Tried rest = played(Effect::Rest, [](BattleState &s) { s.battlers[1].hp = 150; });
	PT_CHECK(rest.state.battlers[1].status == 0 && rest.state.battlers[1].hp < 150 && outcome(rest) == Outcome::KeptUp);
	const Tried drowsy = played(Effect::LowerAttack, [](BattleState &s) { s.battlers[0].moveEffects |= kDrowsyTurn; });
	PT_CHECK(drowsy.state.battlers[0].status == 0 && ended(drowsy, End::Sleepless));

	const Tried asleep = played(Effect::LowerAttack, [](BattleState &s) {
		s.battlers[0].status = 4;
		s.battlers[0].ability = raw(Ability::Soundproof);
	});
	PT_CHECK((asleep.state.battlers[0].condition & kUproarTurns) == kUproarTurn);
	const Tried frozen = played(Effect::LowerAttack, [](BattleState &s) { s.battlers[0].condition |= kRecharging; });
	PT_CHECK((frozen.state.battlers[0].condition & kUproarTurns) == 0);
}

// The trainer AI's guess of an ability it has not seen (battle.md, The AI's ability guess): Captivate at a target of two abilities draws
// one more than Growl's sound test, and its score is down by as much as the guess's share of Oblivious.
void captivateGuessed() {
	Data d = data();
	d.moves[kTried] = mv(Effect::Captivate, 2, 0, raw(Type::Normal), 100);
	BattleState s = wild(3);
	s.battlers[1].moves = {kTried, 0, 0, 0};
	d.species[s.battlers[0].species].abilities = {raw(Ability::Oblivious), raw(Ability::SnowCloak)};
	s.battlers[0].ability = raw(Ability::SnowCloak);
	const auto draws = [&](Ability mine) {
		s.battlers[1].ability = raw(mine);
		sim::Lcg rng{7};
		const std::uint32_t from = rng.state;
		PT_CHECK(scoreMoves(rng, s.battlers[1], s.battlers[0], aiFlag::mask(aiFlag::Bit::Basic), 1, d, nullptr, nullptr, {}).has_value());
		sim::Lcg counted{from};
		int n = 0;
		for (; counted.state != rng.state && n < 20; ++n) {
			(void)counted.next();
		}
		return n;
	};
	PT_CHECK(draws({}) == draws(Ability::MoldBreaker) + 1);
}

// Facade (battle-moves-2.md, Facade): about twice the damage with its user poisoned, badly or not;
// under flag 2 the AI adds 1 at a target with such a status, not for its own.
void facades() {
	Data d = data();
	d.moves[kTried] = mv(Effect::Facade, 0, 70, raw(Type::Normal), 100);
	const auto lost = [&](std::uint32_t status) {
		BattleState s = wild(3);
		s.battlers[0].moves = {kTried, 0, 0, 0};
		s.battlers[0].status = status;
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = 900;
		Turn turn;
		PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn).has_value());
		return 900 - s.battlers[1].hp;
	};
	const int plain = lost(0);
	PT_CHECK(plain > 0 && lost(kPoisoned) > plain + plain / 2 && lost(kBadlyPoisoned) > plain + plain / 2);
	const auto score = [&](std::uint32_t own, std::uint32_t theirs) {
		BattleState s = wild(3);
		s.battlers[1].moves = {kTried, 0, 0, 0};
		s.battlers[1].status = own;
		s.battlers[0].status = theirs;
		sim::Lcg rng{7};
		const auto r = scoreMoves(rng, s.battlers[1], s.battlers[0], aiFlag::mask(aiFlag::Bit::Expert), 1, d, nullptr, nullptr, {});
		PT_CHECK(r.has_value());
		return r ? (*r)[0] : 0;
	};
	PT_CHECK(score(0, kBurned) == score(0, 0) + 1 && score(kPoisoned, 0) == score(0, 0));
}

// Superpower (battle-moves-2.md, Superpower): the user's attack and defence one stage down after the hit.
void superpower() {
	Data d = data();
	d.moves[kTried] = mv(Effect::Superpower, 0, 120, raw(Type::Normal), 100);
	BattleState s = wild(3);
	s.battlers[0].moves = {kTried, 0, 0, 0};
	s.battlers[0].stages[Defence] = 0;
	Turn turn;
	PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn).has_value());
	PT_CHECK(!turn.actions.empty() && turn.actions.back().hit);
	PT_CHECK(s.battlers[0].stages[Attack] == kNeutralStage - 1 && s.battlers[0].stages[Defence] == 0 &&
	         s.battlers[0].stages[SpDefence] == kNeutralStage);
}

// Heal Block (battle-moves-2.md, Heal Block): it marks its target for five turns, which then may not use a healing move and
// gains nothing by a drain; a second one fails.
void healBlock() {
	Data d = data();
	d.moves[kTried] = mv(Effect::HealBlock, 2, 0, raw(Type::Normal), 100);
	d.moves[kTried].target = raw(Target::BothFoes);
	BattleState s = wild(3);
	s.battlers[0].moves = {kTried, 0, 0, 0};
	constexpr std::uint16_t kRecover = 105;
	PT_CHECK(!healBarred(s.battlers[1], kRecover));
	Turn turn;
	PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn).has_value());
	PT_CHECK(!turn.actions.empty() && turn.actions.back().hit);
	PT_CHECK((s.battlers[1].moveEffects & kHealBlocked) != 0 && (s.battlers[1].counters & kHealBlockTurns) == kHealBlockStart);
	PT_CHECK(healBarred(s.battlers[1], kRecover) && !healBarred(s.battlers[1], 45));
	s.battlers[1].moves = {kRecover, 0, 0, 0};
	s.battlers[1].pp = {5, 0, 0, 0};
	PT_CHECK(struggles(s.battlers[1]));  // nothing left but what it bars
	s.battlers[1].hp = 1;
	PT_CHECK(drained(s.battlers[1], {}, 40) == 0);
	Turn again;
	PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, again).has_value());
	PT_CHECK(!again.actions.empty() && !again.actions.back().hit);
}

// Trick (battle-moves-2.md, Trick and Switcheroo): the held items change places; what keeps them where they are; the foes' side's fails.
void tricks() {
	Data d = data();
	d.moves[kTried] = mv(Effect::Trick, 2, 0, raw(Type::Psychic), 100);
	constexpr std::uint16_t kBell = 218, kBerry = 158, kMail = 140;
	struct Row {
		std::uint16_t mine, theirs;
		Ability ability;
		std::uint32_t condition;
		bool swaps;
		std::uint8_t who = 0;
	};
	constexpr Ability kNone{};
	const std::array rows{Row{kBell, kBerry, kNone, 0, true}, Row{0, kBerry, kNone, 0, true}, Row{kBell, 0, kNone, 0, true}, Row{0, 0, kNone, 0, false},
	                      Row{kMail, kBerry, kNone, 0, false}, Row{kBell, kMail, kNone, 0, false}, Row{kBell, kGriseousOrb, kNone, 0, false},
	                      Row{kBell, kBerry, Ability::StickyHold, 0, false}, Row{kBell, kBerry, Ability::Multitype, 0, false},
	                      Row{kBell, kBerry, kNone, kSubstitute, false}, Row{kBell, kBerry, kNone, 0, false, 1}};
	for (const Row &row : rows) {
		BattleState s = wild(3);
		Battler &self = s.battlers[row.who], &foe = s.battlers[row.who ^ 1];
		self.moves = {kTried, 0, 0, 0};
		self.item = row.mine;
		foe.item = row.theirs;
		foe.ability = raw(row.ability);
		foe.condition = row.condition;
		s.substitute[1] = row.condition != 0 ? 20 : 0;
		Turn turn;
		PT_CHECK(act(s, row.who, Choice{0, static_cast<std::uint8_t>(row.who ^ 1)}, d, {0, 1, 2, 3}, turn).has_value());
		PT_CHECK(!turn.actions.empty() && turn.actions.back().hit == row.swaps && turn.actions.back().swapped.has_value() == row.swaps);
		PT_CHECK(self.item == (row.swaps ? row.theirs : row.mine) && foe.item == (row.swaps ? row.mine : row.theirs));
		PT_CHECK((turn.actions.back().outcome == Outcome::MoveIneffective) == (row.ability == Ability::StickyHold));
	}
}

}  // namespace

void keptOffAndKindled() {
	tricks();
	healBlock();
	facades();
	superpower();
	captivateGuessed();
	uproars();
	criticals();
	oozes();
	drowsyInSun();
	chancesKeptOff();
	spins();
	statusesKeptOff();
	knockOuts();
	kindled();
	weakBeam();
}
