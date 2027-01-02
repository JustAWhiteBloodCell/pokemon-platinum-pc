// Move effects: status and chance helpers: paralysis, freeze, sleep, confusion, flinch, stat chances, burn
// and poison, Synchronize, a status move landing (battle.md).

#include "sim/battle/effects_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

constexpr std::uint32_t kSereneGraceTimes = 2;  // an added chance under Serene Grace

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

bool keptByAbility(const Battler &target, Stage stage) {
	struct Keeper {
		Ability ability;
		std::optional<Stage> stage;  // none: each of them
	};
	constexpr std::array<Keeper, 4> keepers{{{Ability::ClearBody, std::nullopt}, {Ability::WhiteSmoke, std::nullopt},
	                                         {Ability::HyperCutter, Attack}, {Ability::KeenEye, Accuracy}}};
	return std::ranges::any_of(keepers, [&](const Keeper &k) {
		return target.ability == k.ability && (!k.stage || *k.stage == stage);
	});
}

bool cannotMove(Lcg &rng, const Battler &b) {
	// Magic Guard: no draw, and it always moves (battle.md, Abilities).
	return (b.status & kParalysed) != 0 && b.ability != Ability::MagicGuard && rng.next() % kFullParalysisOdds == 0;
}

bool chancePasses(Lcg &rng, const Battler &user, const Move &move) {
	return rng.next() % kPercent < move.effectChance * (user.ability == Ability::SereneGrace ? kSereneGraceTimes : 1u);
}

// The types and the abilities that keep a status off a battler, its chance's and Synchronize's (battle.md, What keeps a
// status off). Leaf Guard keeps each off in sun.
struct StatusKeeper {
	std::uint32_t status;
	std::array<Type, 2> types;  // Typeless for none
	Ability ability;
};
constexpr std::array kStatusKeepers{
	StatusKeeper{kParalysed, {Type::Typeless, Type::Typeless}, Ability::Limber},
	StatusKeeper{kPoisoned | kBadlyPoisoned, {Type::Poison, Type::Steel}, Ability::Immunity},
	StatusKeeper{kBurned, {Type::Fire, Type::Fire}, Ability::WaterVeil},
};

bool reaches(std::uint32_t status, const Battler &b, Weather weather, bool pastAbility) {
	const auto *row = std::ranges::find_if(kStatusKeepers, [&](const StatusKeeper &k) { return (k.status & status) != 0; });
	if (row == kStatusKeepers.end()) {
		return true;
	}
	if (!pastAbility && (b.ability == row->ability || (b.ability == Ability::LeafGuard && weather == Weather::Sun))) {
		return false;
	}
	return std::ranges::none_of(b.types, [&](std::uint8_t t) {
		return t != raw(Type::Typeless) && std::ranges::contains(row->types, static_cast<Type>(t));
	});
}

// Synchronize on `target` gives `user` the status it was given, where that can reach it (battle.md, What keeps a status off).
void passBack(std::uint32_t status, Battler &user, const Battler &target, Weather weather) {
	if (target.ability == Ability::Synchronize && user.status == 0 && reaches(status, user, weather, false)) {
		user.status |= status;
	}
}

bool chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const Move &move, Weather weather) {
	// Drawn before the target's HP and status are checked (battle.md, Paralysis).
	if (!chancePasses(rng, user, move) || target.status != 0 || target.hp == 0 || target.ability == Ability::ShieldDust ||
	    !reaches(kParalysed, target, weather, user.ability == Ability::MoldBreaker)) {
		return false;
	}
	target.status |= kParalysed;
	passBack(kParalysed, user, target, weather);
	return true;
}

Frost frostOf(Lcg &rng, Battler &b, const Move &m) {
	if ((b.status & kFreezeBit) == 0) {
		return Frost::None;
	}
	const bool drawn = rng.next() % kThawOdds == 0;
	if (!drawn && m.effect != Effect::BurnAndThaw && m.effect != Effect::FlareBlitz) {
		return Frost::Stays;
	}
	b.status &= ~kFreezeBit;
	return drawn ? Frost::Thaws : Frost::Melts;
}

Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	// Drawn before the target's HP is checked (battle.md, Freeze).
	if (!chancePasses(rng, user, move) || target.hp == 0) {
		return false;
	}
	if (target.ability == Ability::MagmaArmor || target.ability == Ability::ShieldDust || target.types[0] == Type::Ice ||
	    target.types[1] == Type::Ice || target.status != 0) {
		return false;
	}
	target.status |= kFreezeBit;
	return true;
}

bool sleeps(Battler &b) {
	if ((b.status & kSleepTurns) == 0) {
		return false;
	}
	const std::uint32_t step = b.ability == raw(Ability::EarlyBird) ? 2 : 1;
	b.status -= std::min(step, b.status & kSleepTurns);
	return (b.status & kSleepTurns) != 0;
}

bool keptAwake(const BattleState &state, const Battler &b) {
	return b.ability != Ability::Soundproof &&
	       std::ranges::any_of(std::span(state.battlers).first(state.count), [](const Battler &x) { return (x.condition & kUproarTurns) != 0; });
}

// Heal Block (battle-moves-2.md, Heal Block): at each foe the accuracy draw; it fails behind a substitute or at one under
// it already, else five turns with no draw of its own.
Result<void> playHealBlock(Context &c) {
	BattleState &s = c.state;
	for (const std::uint8_t target : c.speedOrder) {
		if (!reaches(s, c.who, target, c.move)) {
			continue;
		}
		Battler &foe = s.battlers[target];
		Action a = actionOf(c, target);
		auto hit = aimHits(c, target, c.move);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit && (foe.moveEffects & kHealBlocked) == 0 && !behindSubstitute(s, c.who, target);
		if (a.hit) {
			foe.moveEffects |= kHealBlocked;
			foe.counters |= kHealBlockStart;
			a.inflicted = true;
			pass(s);
		}
		c.turn.actions.push_back(a);
	}
	pass(s);
	return {};
}

std::uint16_t drained(const Battler &user, Hold hold, std::uint16_t dealt) {
	if ((user.moveEffects & kHealBlocked) != 0) {
		return 0;  // battle-moves-2.md, Heal Block
	}
	const std::uint32_t half = rootedHeal(hold, std::max<std::uint32_t>(1, dealt / kDrainShare));
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(half, user.maxHp - user.hp));
}

Result<bool> hurtsItself(Lcg &rng, Battler &b, const formats::move::TypeTable &types) {
	if ((b.condition & kConfusionTurns) == 0) {
		return false;
	}
	b.condition -= 1;
	if ((b.condition & kConfusionTurns) == 0) {
		return false;  // snapped out, without a draw
	}
	if (rng.next() % kConfusionCoin != 0) {
		return false;
	}
	// A typeless physical hit of power 40 on itself, with a random factor and no critical draw (battle.md, Confusion).
	const Move self{.kind = raw(MoveKind::Physical), .power = kConfusionPower, .type = raw(Type::Typeless)};
	const auto random = static_cast<std::uint8_t>(kRandomTop - rng.next() % kRandomSpan);
	auto d = damage(b, b, self, types, false, random);
	if (!d) {
		return std::unexpected(d.error());
	}
	b.hp = static_cast<std::uint16_t>(b.hp - std::min<std::uint32_t>(*d, b.hp));  // it may knock itself out
	return true;
}

// Own Tempo keeps it off, with no draw, unless the user has Mold Breaker (battle.md, What keeps a status off).
bool confuseTarget(Lcg &rng, const Battler &user, Battler &target) {
	if (target.ability == Ability::OwnTempo && user.ability != Ability::MoldBreaker) {
		return false;
	}
	target.condition |= rng.next() % kLengthSpan + kConfusionShortest;
	return true;
}

bool chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target, const Move &move) {
	// The draw of a paralysis chance (battle.md, Flinching).
	return chancePasses(rng, user, move) && target.hp > 0 && target.ability != Ability::ShieldDust &&
	       target.ability != Ability::InnerFocus;
}

Stage loweredBy(const Move &move) {
	constexpr std::array<Stage, 6> stages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy};
	return stages[static_cast<std::size_t>(move.effect - raw(Effect::LowerAttackChance))];
}

Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target, const Move &move, bool misted) {
	const Stage stage = loweredBy(move);
	// The draw of a paralysis chance, before the target's HP is checked (battle-moves-2.md, Stat drops by
	// chance).
	if (!chancePasses(rng, user, move) || target.hp == 0 || misted || target.ability == Ability::ShieldDust) {
		return false;  // Mist refuses it silently, after the draw (battle-moves.md, Mist)
	}
	if (keptByAbility(target, stage) || target.stages[stage] == kMinStage) {
		return false;
	}
	--target.stages[stage];
	return true;
}

std::uint16_t healed(Battler &b, std::uint32_t amount) {
	const auto gain = static_cast<std::uint16_t>(std::min<std::uint32_t>(amount, b.maxHp - b.hp));
	b.hp = static_cast<std::uint16_t>(b.hp + gain);
	return gain;
}

bool moveStage(BattleState &s, Action &a, std::uint8_t b, Stage stage, int amount) {
	std::uint8_t &now = s.battlers[b].stages[stage];
	const auto moved = static_cast<std::uint8_t>(std::clamp<int>(now + amount, kMinStage, kMaxStage));
	if (moved == now) {
		return false;
	}
	now = moved;
	a.stages.push_back({.battler = b, .stage = stage, .amount = static_cast<std::int8_t>(amount)});
	return true;
}

constexpr std::array<RaiseChance, 5> kRaiseChances{{
	{Effect::RaiseAllChance, {Attack, Defence, Speed, SpAttack, SpDefence}, 5},
	{Effect::RaiseAttackChance, {Attack}, 1},
	{Effect::RaiseSpAttackChance, {SpAttack}, 1},
	{Effect::RaiseDefenceChance, {Defence}, 1},
	{Effect::SpAttackFall, {SpAttack}, 1, kLeafStormFall},
}};

const RaiseChance *raiseChanceOf(const Move &move) {
	const auto *row = std::ranges::find(kRaiseChances, static_cast<Effect>(move.effect), &RaiseChance::effect);
	return row != kRaiseChances.end() ? row : nullptr;
}

// A raise chance: the paralysis chance's draw, then each of its stages one up, one at the top left as it is.
Result<bool> chanceToRaise(Lcg &rng, Battler &user, const Battler &target, const Move &move, const RaiseChance &raise) {
	if (!chancePasses(rng, user, move) || target.hp == 0) {
		return false;
	}
	for (Stage stage : std::span(raise.stages).first(raise.count)) {
		const int moved = std::clamp<int>(user.stages[stage] + raise.amount, kMinStage, kMaxStage);
		user.stages[stage] = static_cast<std::uint8_t>(moved);
	}
	return true;
}

bool chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target, const Move &move, Weather weather) {
	const bool badly = move.effect == Effect::PoisonFang;
	const bool burn = move.effect != Effect::PoisonChance && move.effect != Effect::CrossPoison && !badly;
	// Poison Fang's is a bad poison (battle-moves.md, Poison Fang).
	const std::uint32_t status = burn ? kBurned : badly ? kBadlyPoisoned : kPoisoned;
	// The draw of a paralysis chance, before the target's HP is checked (battle.md, Burn and poison).
	if (!chancePasses(rng, user, move) || target.hp == 0 || target.ability == Ability::ShieldDust || target.status != 0 ||
	    !reaches(status, target, weather, user.ability == Ability::MoldBreaker)) {
		return false;
	}
	target.status |= status;
	passBack(badly ? kPoisoned : status, user, target, weather);  // a bad poison comes back plain
	return true;
}

Result<std::uint16_t> squeeze(Battler &b) {
	if ((b.condition & kTrapTurns) == 0 || b.hp == 0) {
		return std::uint16_t{0};
	}
	if (b.ability == Ability::MagicGuard) {
		return fail("battle: a hold on a battler with Magic Guard is not measured");
	}
	b.condition -= kTrapTurn;
	if ((b.condition & kTrapTurns) == 0) {
		return std::uint16_t{0};  // let go, with no loss
	}
	return static_cast<std::uint16_t>(std::max(1, b.maxHp / kTrapShare));
}

void hold(Lcg &rng, Battler &target, bool longest) {
	if (target.hp == 0 || (target.condition & kTrapTurns) != 0) {
		return;
	}
	const std::uint32_t drawn = rng.next() % kLengthSpan;  // the confusion and sleep length's draw
	const std::uint32_t turns = (longest ? kLengthSpan - 1 : drawn) + kHoldShortest;
	target.condition |= turns << kTrapShift;
}

std::uint16_t residual(Battler &b) {
	if (b.hp == 0 || (b.status & (kPoisoned | kBurned | kBadlyPoisoned)) == 0) {
		return 0;
	}
	const bool kept = b.ability == Ability::MagicGuard;  // no loss (battle.md, Abilities)
	if (kept && (b.status & kBadlyPoisoned) == 0) {
		return 0;
	}
	if ((b.status & kBadlyPoisoned) == 0) {
		// battle.md, Burn and poison; Heatproof halves a burn's loss again, at least 1 (Abilities).
		const int loss = std::max(1, b.maxHp / kResidualShare);
		const bool heatproof = (b.status & kBurned) != 0 && b.ability == raw(Ability::Heatproof);
		return static_cast<std::uint16_t>(heatproof ? std::max(1, loss / kHeatproofBurnShare) : loss);
	}
	const int share = std::max(1, b.maxHp / kToxicShare);
	// The counter rises before the loss (battle-moves.md, Toxic), and at Magic Guard too.
	const std::uint32_t counter = std::min((b.status & kToxicCounter) >> kToxicShift, kToxicMost - 1) + 1;
	b.status = (b.status & ~kToxicCounter) | counter << kToxicShift;
	return kept ? std::uint16_t{0} : static_cast<std::uint16_t>(share * static_cast<int>(counter));
}

Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	// The draw of a paralysis chance (battle.md, Confusion).
	if (!chancePasses(rng, user, move) || (target.condition & kConfusionTurns) != 0 || target.hp == 0 ||
	    target.ability == Ability::ShieldDust) {
		return false;
	}
	return confuseTarget(rng, user, target);
}

// What Synchronize passes back for a status move (battle.md, Sleep and Thunder Wave, Burn and poison; battle-moves.md,
// Toxic, whose user gets plain poison; Will-O-Wisp).
constexpr std::array<std::pair<Effect, std::uint32_t>, 4> kPassedBack{{
	{Effect::Paralyse, kParalysed}, {Effect::Poison, kPoisoned}, {Effect::Toxic, kPoisoned}, {Effect::WillOWisp, kBurned}}};

void synchronized(Battler &user, const Battler &target, const Move &move, Weather weather) {
	const auto *p = std::ranges::find(kPassedBack, static_cast<Effect>(move.effect), &std::pair<Effect, std::uint32_t>::first);
	if (p != kPassedBack.end()) {
		passBack(p->second, user, target, weather);
	}
}

// The status each status move but sleep gives (battle.md, Paralysis; Burn and poison; battle-moves.md, Toxic;
// Will-O-Wisp).
constexpr std::array<std::pair<Effect, std::uint32_t>, 4> kInflicted{{{Effect::Paralyse, kParalysed},
                                                                     {Effect::Poison, kPoisoned},
                                                                     {Effect::Toxic, kBadlyPoisoned},
                                                                     {Effect::WillOWisp, kBurned}}};


// The types and the abilities that keep a status move's status off (battle.md, What keeps a status off).
struct Keeper {
	Effect effect;
	std::array<Type, 2> types;  // Typeless for none
	std::array<Ability, 2> abilities;
	Outcome told = Outcome::Kept;  // by the ability
	bool status = true;            // of the status word, or the drowsiness before one: Leaf Guard keeps it off in sun
};
constexpr std::array kKeepers{
	Keeper{Effect::PutToSleep, {Type::Typeless, Type::Typeless}, {Ability::Insomnia, Ability::VitalSpirit}},
	Keeper{Effect::Yawn, {Type::Typeless, Type::Typeless}, {Ability::Insomnia, Ability::VitalSpirit}, Outcome::Ineffective},
	Keeper{Effect::Paralyse, {Type::Typeless, Type::Typeless}, {Ability::Limber, Ability::Limber}},
	Keeper{Effect::Poison, {Type::Poison, Type::Steel}, {Ability::Immunity, Ability::Immunity}},
	Keeper{Effect::Toxic, {Type::Poison, Type::Steel}, {Ability::Immunity, Ability::Immunity}},
	Keeper{Effect::WillOWisp, {Type::Fire, Type::Fire}, {Ability::WaterVeil, Ability::WaterVeil}},
	Keeper{Effect::Confuse, {Type::Typeless, Type::Typeless}, {Ability::OwnTempo, Ability::OwnTempo}, Outcome::Kept, false},
	Keeper{Effect::Attract, {Type::Typeless, Type::Typeless}, {Ability::Oblivious, Ability::Oblivious}, Outcome::Kept, false},
	Keeper{Effect::Captivate, {Type::Typeless, Type::Typeless}, {Ability::Oblivious, Ability::Oblivious}, Outcome::MoveIneffective, false},
};

Outcome keptOff(const Battler &user, const Battler &target, const Move &move, const formats::move::TypeTable &types, Weather weather) {
	const auto *row = std::ranges::find(kKeepers, static_cast<Effect>(move.effect), &Keeper::effect);
	if (row == kKeepers.end()) {
		return Outcome::Lands;
	}
	const bool sunny = target.ability == Ability::LeafGuard && weather == Weather::Sun && row->status;
	if (user.ability != Ability::MoldBreaker && (sunny || std::ranges::contains(row->abilities, static_cast<Ability>(target.ability)))) {
		return row->told;
	}
	const bool typed = std::ranges::any_of(target.types, [&](std::uint8_t t) {
		return t != raw(Type::Typeless) && std::ranges::contains(row->types, static_cast<Type>(t));
	});
	// Of the moves that paralyse the chart is asked: Thunder Wave at a Ground type.
	const bool charted = move.effect == Effect::Paralyse && untouched(move, target, types);
	return typed || charted ? Outcome::Unaffected : Outcome::Lands;
}

Result<bool> inflict(Lcg &rng, const Battler &user, Battler &target, const Move &move, const formats::move::TypeTable &types, Weather weather) {
	if (keptOff(user, target, move, types, weather) != Outcome::Lands) {
		return false;
	}
	if (target.status != 0) {
		return false;
	}
	if (move.effect == Effect::PutToSleep) {
		target.status = rng.next() % kLengthSpan + kSleepShortest;  // as confusion's length
	} else {
		const auto *row =
			std::ranges::find(kInflicted, static_cast<Effect>(move.effect), &std::pair<Effect, std::uint32_t>::first);
		if (row == kInflicted.end()) {
			return fail(std::format("battle: status move of effect {} has no status", move.effect));
		}
		target.status = row->second;
	}
	return true;
}

// Heal Bell (battle-moves.md, Heal Bell): no test that it fails; the user's status word is cleared, in a double
// battle the partner's too (battle-doubles.md, Heal Bell), then each member of its party off the field; two passes,
// as Refresh when it cures. Not the player's side, whose bench the battle does not hold, nor a multi battle's
// but its partner's with nobody to cure.
Result<void> playHealBell(Context &c) {
	BattleState &s = c.state;
	const auto partner = static_cast<std::uint8_t>(c.who ^ kSides);
	const bool beside = s.count == kDoubleCount && s.battlers[partner].hp != 0;
	if (c.who % kSides == 0 || twoFoes(s)) {
		// Of these only the player's partner is measured, with nobody to cure (battle-doubles.md, Heal Bell).
		const auto sick = [](const Battler &b) { return b.status != 0; };
		const auto bench = std::span(s.partnerReserve).first(std::min<std::size_t>(s.partnerReserves, s.partnerReserve.size()));
		if (!s.multi || c.who != kSides || sick(s.battlers[c.who]) || sick(s.battlers[partner]) || std::ranges::any_of(bench, sick)) {
			return fail("battle: Heal Bell by the player's side or against two trainers is not measured");
		}
	}
	if (s.battlers[c.who].ability == Ability::Soundproof ||
	    (beside && s.battlers[partner].ability == Ability::Soundproof)) {
		return fail("battle: Heal Bell with Soundproof is not measured");
	}
	s.battlers[c.who].status = 0;
	if (beside) {
		s.battlers[partner].status = 0;
	}
	for (std::uint8_t i = 0; i < s.reserves && c.who % kSides != 0; ++i) {
		s.reserve[i].status = 0;
	}
	pass(s);  // its message, with a status to cure or none
	Action a = actionOf(c, c.who);
	a.hit = true;
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

}  // namespace pt::sim::battle
