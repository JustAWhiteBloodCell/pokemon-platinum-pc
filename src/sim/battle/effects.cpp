#include "sim/battle/effects.h"

#include "sim/battle/ai.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

}  // namespace

Result<bool> keptByAbility(const Battler &target, Stage stage) {
	if (target.ability == Ability::ClearBody || target.ability == Ability::WhiteSmoke || (target.ability == Ability::HyperCutter && stage == Attack)) {
		return fail(std::format("battle: lowering a stage of a battler with ability {} is not measured", target.ability));
	}
	return target.ability == Ability::KeenEye && stage == Accuracy;
}

bool cannotMove(Lcg &rng, const Battler &b) {
	return (b.status & kParalysed) != 0 && rng.next() % kFullParalysisOdds == 0;
}

Result<bool> chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	if (user.ability == Ability::SereneGrace) {
		return fail("battle: a paralysis chance with Serene Grace is not measured");
	}
	// Drawn before the target's HP and status are checked (battle.md, Paralysis).
	if (rng.next() % kPercent >= move.effectChance || target.status != 0 || target.hp == 0) {
		return false;
	}
	if (target.ability == Ability::Limber || target.ability == Ability::ShieldDust) {
		return fail(std::format("battle: paralysis of a battler with ability {} is not measured", target.ability));
	}
	target.status |= kParalysed;
	if (target.ability == Ability::Synchronize && user.status == 0) {  // passed back to the user (battle.md, Paralysis)
		if (user.ability == Ability::Limber) {
			return fail("battle: Synchronize's paralysis on a battler with Limber is not measured");
		}
		user.status |= kParalysed;
	}
	return true;
}

bool staysFrozen(Lcg &rng, Battler &b, const Move &m) {
	if ((b.status & kFreezeBit) == 0) {
		return false;
	}
	if (rng.next() % kThawOdds != 0 && m.effect != Effect::BurnAndThaw && m.effect != Effect::FlareBlitz) {
		return true;
	}
	b.status &= ~kFreezeBit;
	return false;
}

Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == Ability::SereneGrace) {
		return fail("battle: a freeze chance with Serene Grace is not measured");
	}
	// Drawn before the target's HP is checked (battle.md, Freeze).
	if (rng.next() % kPercent >= move.effectChance || target.hp == 0) {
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
	b.status -= 1;
	return (b.status & kSleepTurns) != 0;
}

std::uint16_t drained(const Battler &user, std::uint16_t dealt) {
	const std::uint16_t half = std::max<std::uint16_t>(1, dealt / kDrainShare);
	return std::min<std::uint16_t>(half, user.maxHp - user.hp);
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

Result<void> confuseTarget(Lcg &rng, Battler &target) {
	if (target.ability == Ability::OwnTempo) {
		return fail("battle: confusing a battler with Own Tempo is not measured");
	}
	target.condition |= rng.next() % kLengthSpan + kConfusionShortest;
	return {};
}

Result<bool> chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target, const Move &move) {
	if (user.ability == Ability::SereneGrace || target.ability == Ability::ShieldDust || target.ability == Ability::InnerFocus) {
		return fail(std::format("battle: a flinch chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance (battle.md, Flinching).
	return rng.next() % kPercent < move.effectChance && target.hp > 0;
}

Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == Ability::SereneGrace || target.ability == Ability::ShieldDust) {
		return fail(std::format("battle: a stat-drop chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	constexpr std::array<Stage, 6> stages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy};
	const Stage stage = stages[static_cast<std::size_t>(move.effect - raw(Effect::LowerAttackChance))];
	// The draw of a paralysis chance, before the target's HP is checked (battle-moves.md, Stat drops by
	// chance).
	if (rng.next() % kPercent >= move.effectChance || target.hp == 0) {
		return false;
	}
	auto kept = keptByAbility(target, stage);
	if (!kept) {
		return std::unexpected(kept.error());
	}
	if (*kept || target.stages[stage] == kMinStage) {
		return false;
	}
	--target.stages[stage];
	return true;
}

// The user's stages a damaging move's chance changes, each by `amount` (battle.md: AncientPower; Metal Claw;
// battle-moves.md, Steel Wing; Leaf Storm).
struct RaiseChance {
	Effect effect;
	std::array<Stage, 5> stages;
	std::size_t count;
	int amount = 1;
};
constexpr std::array<RaiseChance, 4> kRaiseChances{{
	{Effect::RaiseAllChance, {Attack, Defence, Speed, SpAttack, SpDefence}, 5},
	{Effect::RaiseAttackChance, {Attack}, 1},
	{Effect::RaiseDefenceChance, {Defence}, 1},
	{Effect::SpAttackFall, {SpAttack}, 1, kLeafStormFall},
}};

const RaiseChance *raiseChanceOf(const Move &move) {
	const auto *row = std::ranges::find(kRaiseChances, static_cast<Effect>(move.effect), &RaiseChance::effect);
	return row != kRaiseChances.end() ? row : nullptr;
}

// A raise chance: the paralysis chance's draw, then each of its stages one up, one at the top left as it is.
Result<bool> chanceToRaise(Lcg &rng, Battler &user, const Battler &target, const Move &move, const RaiseChance &raise) {
	if (user.ability == Ability::SereneGrace) {
		return fail("battle: a chance to raise the user's stages with Serene Grace is not measured");
	}
	if (rng.next() % kPercent >= move.effectChance || target.hp == 0) {
		return false;
	}
	for (Stage stage : std::span(raise.stages).first(raise.count)) {
		const int moved = std::clamp<int>(user.stages[stage] + raise.amount, kMinStage, kMaxStage);
		user.stages[stage] = static_cast<std::uint8_t>(moved);
	}
	return true;
}

Result<bool> chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	if (user.ability == Ability::SereneGrace) {
		return fail("battle: a burn or poison chance with Serene Grace is not measured");
	}
	const bool badly = move.effect == Effect::PoisonFang;
	const bool burn = move.effect != Effect::PoisonChance && !badly;
	if (badly && target.ability == Ability::Synchronize) {
		return fail("battle: Synchronize on a target of Poison Fang is not measured");
	}
	// The draw of a paralysis chance, before the target's HP is checked (battle.md, Burn and poison).
	if (rng.next() % kPercent >= move.effectChance || target.hp == 0) {
		return false;
	}
	const Ability keeps = burn ? Ability::WaterVeil : Ability::Immunity;
	if (target.ability == keeps || target.ability == Ability::LeafGuard || target.ability == Ability::ShieldDust) {
		return fail(std::format("battle: a burn or poison chance on a battler with ability {} is not measured",
		                        target.ability));
	}
	const auto kept = [&](const Battler &b) {
		const auto is = [&](Type type) { return b.types[0] == type || b.types[1] == type; };
		return burn ? is(Type::Fire) : is(Type::Poison) || is(Type::Steel);
	};
	if (target.status != 0 || kept(target)) {
		return false;
	}
	// Poison Fang's is a bad poison (battle-moves.md, Poison Fang).
	const std::uint32_t bit = burn ? kBurned : badly ? kBadlyPoisoned : kPoisoned;
	target.status |= bit;
	if (target.ability == Ability::Synchronize && user.status == 0) {  // passed back to the user, as paralysis (battle.md)
		if (kept(user) || user.ability == keeps || user.ability == Ability::LeafGuard) {
			return fail("battle: Synchronize's burn or poison on a battler it cannot reach is not measured");
		}
		user.status |= bit;
	}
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

void hold(Lcg &rng, Battler &target) {
	if (target.hp == 0 || (target.condition & kTrapTurns) != 0) {
		return;
	}
	const std::uint32_t turns = rng.next() % kLengthSpan + kHoldShortest;  // the confusion and sleep length's draw
	target.condition |= turns << kTrapShift;
}

std::uint16_t residual(Battler &b) {
	if (b.hp == 0 || (b.status & (kPoisoned | kBurned | kBadlyPoisoned)) == 0) {
		return 0;
	}
	if ((b.status & kBadlyPoisoned) == 0) {
		return static_cast<std::uint16_t>(std::max(1, b.maxHp / kResidualShare));  // battle.md, Burn and poison
	}
	const int share = std::max(1, b.maxHp / kToxicShare);
	// The counter rises before the loss (battle-moves.md, Toxic).
	const std::uint32_t counter = std::min((b.status & kToxicCounter) >> kToxicShift, kToxicMost - 1) + 1;
	b.status = (b.status & ~kToxicCounter) | counter << kToxicShift;
	return static_cast<std::uint16_t>(share * static_cast<int>(counter));
}

Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == Ability::SereneGrace || target.ability == Ability::ShieldDust) {
		return fail(std::format("battle: a confusion chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance (battle.md, Confusion).
	if (rng.next() % kPercent >= move.effectChance || (target.condition & kConfusionTurns) != 0 || target.hp == 0) {
		return false;
	}
	auto r = confuseTarget(rng, target);
	if (!r) {
		return std::unexpected(r.error());
	}
	return true;
}

// Synchronize passes a poison move's status back to its user as plain poison, Toxic's too (battle-moves.md,
// Toxic).
namespace {

// What Synchronize passes back for a status move, and the types and abilities that keep it off (battle.md, Burn and
// poison; Toxic; Will-O-Wisp).
struct Passed {
	Effect effect;
	std::uint32_t status;
	std::array<Type, 2> types;
	std::array<Ability, 2> abilities;
};
constexpr std::array<Passed, 3> kPassedBack{{
	{Effect::Poison, kPoisoned, {Type::Poison, Type::Steel}, {Ability::Immunity, Ability::LeafGuard}},
	{Effect::Toxic, kPoisoned, {Type::Poison, Type::Steel}, {Ability::Immunity, Ability::LeafGuard}},
	{Effect::WillOWisp, kBurned, {Type::Fire, Type::Fire}, {Ability::WaterVeil, Ability::LeafGuard}},
}};

}  // namespace

Result<void> synchronized(Battler &user, const Battler &target, const Move &move) {
	const auto *p = std::ranges::find_if(kPassedBack, [&](const Passed &x) { return move.effect == x.effect; });
	if (p == kPassedBack.end() || target.ability != Ability::Synchronize || user.status != 0) {
		return {};
	}
	const bool kept = std::ranges::any_of(user.types, [&](std::uint8_t t) {
		return std::ranges::find(p->types, static_cast<Type>(t)) != p->types.end();
	});
	if (kept || std::ranges::find(p->abilities, static_cast<Ability>(user.ability)) != p->abilities.end()) {
		return fail("battle: Synchronize's status on a battler it cannot reach is not measured");
	}
	user.status |= p->status;
	return {};
}

namespace {

// The status each status move but sleep gives (battle.md, Paralysis; Burn and poison; battle-moves.md, Toxic;
// Will-O-Wisp).
constexpr std::array<std::pair<Effect, std::uint32_t>, 4> kInflicted{{{Effect::Paralyse, kParalysed},
                                                                     {Effect::Poison, kPoisoned},
                                                                     {Effect::Toxic, kBadlyPoisoned},
                                                                     {Effect::WillOWisp, kBurned}}};

}  // namespace

Result<bool> inflict(Lcg &rng, Battler &target, const Move &move, const formats::move::TypeTable &types) {
	if (move.effect == Effect::PutToSleep && (target.ability == Ability::Insomnia || target.ability == Ability::VitalSpirit)) {
		return fail(std::format("battle: sleep on a battler with ability {} is not measured", target.ability));
	}
	if (move.effect == Effect::Paralyse) {
		if (target.ability == Ability::Limber || target.ability == Ability::Synchronize || target.ability == Ability::VoltAbsorb ||
		    target.ability == Ability::MotorDrive) {
			return fail(std::format("battle: Thunder Wave on a battler with ability {} is not measured", target.ability));
		}
		if (untouched(move, target, types)) {
			return fail("battle: Thunder Wave on a battler its type cannot touch is not measured");
		}
	}
	const bool poison = move.effect == Effect::Poison || move.effect == Effect::Toxic;
	if (poison &&
	    (target.ability == Ability::Immunity || std::ranges::any_of(target.types, [](std::uint8_t t) {
		     return t == raw(Type::Poison) || t == raw(Type::Steel);
	     }))) {
		return fail("battle: a poison move at a Poison or Steel type or at Immunity is not measured");
	}
	if (move.effect == Effect::WillOWisp &&
	    (target.ability == Ability::WaterVeil || target.ability == Ability::FlashFire ||
	     std::ranges::any_of(target.types, [](std::uint8_t t) { return t == raw(Type::Fire); }))) {
		return fail("battle: Will-O-Wisp at a Fire type, Water Veil or Flash Fire is not measured");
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


bool standing(const BattleState &state, std::uint8_t battler) {
	return battler < state.count && state.battlers[battler].hp > 0;
}

Weather weatherAt(const BattleState &state) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		const Battler &x = state.battlers[b];
		if (standing(state, b) && (x.ability == Ability::CloudNine || x.ability == Ability::AirLock)) {
			return Weather::None;
		}
	}
	return state.weather;
}

bool weatherAbility(Weather weather, std::uint8_t ability) {
	constexpr std::array<std::pair<Weather, Ability>, 11> kWeatherAbilities{{
		{Weather::Sun, Ability::LeafGuard},
		{Weather::Sun, Ability::DrySkin},
		{Weather::Sun, Ability::SolarPower},
		{Weather::Sun, Ability::FlowerGift},
		{Weather::Sun, Ability::Chlorophyll},
		{Weather::Rain, Ability::SwiftSwim},
		{Weather::Rain, Ability::RainDish},
		{Weather::Rain, Ability::DrySkin},
		{Weather::Rain, Ability::Hydration},
		{Weather::Hail, Ability::IceBody},
		{Weather::Hail, Ability::SnowCloak},
	}};
	return std::ranges::any_of(kWeatherAbilities,
	                           [&](const auto &p) { return p.first == weather && ability == p.second; });
}

Weather weatherSetBy(std::uint16_t effect) {
	constexpr std::array<std::pair<Effect, Weather>, 4> kWeatherMoves{{{Effect::Sandstorm, Weather::Sand},
	                                                                   {Effect::SunnyDay, Weather::Sun},
	                                                                   {Effect::RainDance, Weather::Rain},
	                                                                   {Effect::Hail, Weather::Hail}}};
	const auto *found = std::ranges::find(kWeatherMoves, static_cast<Effect>(effect),
	                                      &std::pair<Effect, Weather>::first);
	return found == kWeatherMoves.end() ? Weather::None : found->second;
}

Battler braced(const BattleState &state, std::uint8_t target) {
	Battler b = state.battlers[target];
	const bool rock = b.types[0] == raw(Type::Rock) || b.types[1] == raw(Type::Rock);
	if (weatherAt(state) == Weather::Sand && rock) {
		b.spDefence = static_cast<std::uint16_t>(b.spDefence * kSandDefenceTenths / kTenths);
	}
	return b;
}

bool veiled(const BattleState &state, std::uint8_t user, std::uint8_t target) {
	return weatherAt(state) == Weather::Sand && state.battlers[target].ability == Ability::SandVeil &&
	       state.battlers[user].ability != Ability::MoldBreaker;
}

Result<std::uint16_t> rocksIn(const BattleState &state, std::uint8_t battler, const Data &data) {
	const Battler &x = state.battlers[battler];
	if (!state.rocks[battler % kSides] || x.hp == 0 || x.ability == Ability::MagicGuard) {
		return 0;
	}
	const std::uint32_t factor = typeScore(raw(Type::Rock), x.types, data.types, kNeutralScore);
	if (factor == 0) {
		return 0;
	}
	const auto *share =
		std::ranges::find_if(kRockShares, [&](const auto &row) { return row.first == factor; });
	if (share == kRockShares.end()) {
		return fail(std::format("battle: Stealth Rock at a chart score of {}", factor));
	}
	const auto loss = static_cast<std::uint16_t>(std::max(x.maxHp / share->second, 1));
	if (loss >= x.hp) {
		return fail(std::format("battle: battler {} fainting to Stealth Rock is not measured", battler));
	}
	return loss;
}

bool hazardous(const BattleState &state, std::uint8_t battler) {
	return state.rocks[battler % kSides] || state.toxicSpikes[battler % kSides] != 0;
}

Result<void> spikesIn(BattleState &state, std::uint8_t battler) {
	Battler &x = state.battlers[battler];
	std::uint8_t &layers = state.toxicSpikes[battler % kSides];
	if (layers == 0 || x.hp == 0) {
		return {};
	}
	if (x.ability == Ability::MagicGuard) {
		return fail("battle: Toxic Spikes at Magic Guard is not measured");
	}
	state.rng.next();  // one draw as a battler comes in onto the layers, poisoned or not, measured; its use is not known
	if (state.gravity != 0) {
		return fail("battle: Toxic Spikes under Gravity is not measured");
	}
	const auto typed = [&](Type t) { return std::ranges::contains(x.types, raw(t)); };
	if (typed(Type::Flying) || x.ability == Ability::Levitate) {
		return {};  // off the ground
	}
	if (typed(Type::Poison)) {
		return fail("battle: a Poison type taking up Toxic Spikes is not measured");
	}
	if (x.status != 0 || typed(Type::Steel) || state.safeguard[battler % kSides] != 0) {
		return {};
	}
	const bool sunGuard = x.ability == Ability::LeafGuard && weatherAt(state) == Weather::Sun;
	if (x.ability == Ability::Immunity || sunGuard) {
		return fail(std::format("battle: Toxic Spikes at ability {} is not measured", x.ability));
	}
	x.status = layers == kToxicSpikesMost ? kBadlyPoisoned : kPoisoned;
	return {};
}

std::uint32_t turnSpeed(const BattleState &state, std::uint8_t battler) {
	const std::uint32_t speed = orderSpeed(state.battlers[battler]);
	return state.tailwind[battler % kSides] != 0 ? speed * kTailwindFactor : speed;
}

void noteSpeeds(BattleState &state) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (standing(state, b)) {
			state.compared[b] = turnSpeed(state, b);
		}
	}
}

bool imprisoned(const BattleState &state, std::uint8_t battler, std::uint16_t move) {
	for (std::size_t b = (battler + 1u) % 2; b < state.count; b += 2) {
		const Battler &foe = state.battlers[b];
		if ((foe.moveEffects & kImprisoning) != 0 && std::ranges::find(foe.moves, move) != foe.moves.end()) {
			return true;
		}
	}
	return false;
}

namespace {

// Abilities Trace never copies: a foe with one is no pick, so it takes no draw.
constexpr std::array kUntraceable{Ability::Trace, Ability::Forecast, Ability::Multitype};
// Abilities Role Play fails at, and those whose taking is not measured (battle-moves.md, Role Play).
constexpr std::array kUncopied{Ability::WonderGuard, Ability::Multitype};
constexpr std::array kCopyUnmeasured{Ability::Truant, Ability::SlowStart, Ability::Trace, Ability::Forecast};

bool traceable(const BattleState &state, std::uint8_t battler) {
	return standing(state, battler) &&
		std::ranges::find(kUntraceable, static_cast<Ability>(state.battlers[battler].ability)) == kUntraceable.end();
}

}  // namespace

Screens screensAt(const BattleState &state, std::uint8_t target) {
	const bool pair = state.count == kDoubleCount && standing(state, target) &&
	                  standing(state, static_cast<std::uint8_t>(target ^ 2u));
	const Screened cut = pair ? Screened::TwoThirds : Screened::Half;
	const auto &side = state.screens[target % kSides];
	return {side[kReflect] != 0 ? cut : Screened::None, side[kLightScreen] != 0 ? cut : Screened::None};
}

std::uint8_t passDraws(const BattleState &state) {
	if (state.count < kDoubleCount && !(standing(state, 0) && standing(state, 1))) {
		return 0;  // the single battle records draw nothing once a battler is down
	}
	std::uint8_t n = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		const auto left = static_cast<std::uint8_t>(b ^ 1u);
		const auto right = static_cast<std::uint8_t>(state.count == kDoubleCount ? b ^ 3u : left);
		if (traceable(state, left) && traceable(state, right)) {
			++n;
		}
	}
	return n;
}

void pass(BattleState &state) {
	for (std::uint8_t i = passDraws(state); i > 0; --i) {
		state.rng.next();
	}
}

void let(BattleState &state, std::uint8_t battler) {
	state.arrived[battler] = state.turns;
	// `guess`: the slot's last move is cleared as a battler comes in (battle-moves.md, Mimic)
	state.used[battler] = 0;
	state.mirrored[battler] = 0;  // and the move Mirror Move would play (battle-moves.md, Mirror Move)
	state.protects[battler] = 0;  // `guess`: so is Protect's counter (battle-moves.md, Protect and Detect)
	state.taunted[battler] = 0;   // `guess`: and Taunt's turns (battle-moves.md, Taunt)
	state.charged[battler] = 0;   // and Charge's, as its mark goes on a switch (battle-moves.md, Charge)
	state.encored[battler] = 0;   // and Encore's (battle-moves.md, Encore)
	state.encoreLeft[battler] = 0;
	state.rolls[battler] = 0;     // and Rollout's chain, as its lock goes (battle-moves.md, Rollout)
	state.stockpile[battler] = state.piledDefence[battler] = state.piledSpDefence[battler] = 0;  // and Stockpile's
	// `guess`: and Disable's (battle-moves.md, Disable)
	state.disabled[battler] = state.disableLeft[battler] = 0;
	state.furyCuts[battler] = 0;  // `guess`: and Fury Cutter's count (battle-moves.md, Fury Cutter)
	state.usedMoves[battler] = {};  // and the moves it has used (battle-moves.md, Last Resort)
	for (std::size_t held = 0; held < state.trapper.size(); ++held) {
		if (state.trapper[held] == battler) {
			state.battlers[held].condition &= ~kTrapTurns;
			state.trapper[held] = kNoBattler;
		}
	}
}

void unlock(BattleState &state, std::uint8_t battler) {
	for (std::size_t b = 0; b < state.locked.size(); ++b) {
		if (b == battler || state.lockedBy[b] == battler) {
			state.locked[b] = 0;
			state.lockedBy[b] = kNoBattler;
		}
	}
}

namespace {

// A battler's reserves: the trainer's, or the player's bench, and the place of the one out.
struct Bench {
	std::uint8_t &count;
	std::array<Battler, 5> &member;
	std::array<std::uint8_t, 5> &place;
	std::uint8_t &out;
	std::uint8_t &party;
};

Bench benchOf(BattleState &s, std::uint8_t battler) {
	if (battler % kSides == 1) {
		return Bench{s.reserves, s.reserve, s.reserveMember, s.enemyMember, s.enemyParty};
	}
	std::uint8_t &out = battler == 0 ? s.playerMember : s.partnerMember;
	return Bench{s.playerReserves, s.playerBench, s.playerBenchMember, out, s.playerParty};
}

}  // namespace

void intimidate(BattleState &state, std::uint8_t battler) {
	if (state.battlers[battler].ability != raw(Ability::Intimidate) || !standing(state, battler)) {
		return;
	}
	constexpr std::array kAttackKept{Ability::ClearBody, Ability::WhiteSmoke, Ability::HyperCutter};
	for (std::uint8_t foe = battler % kSides ^ 1u; foe < state.count; foe += kSides) {
		Battler &f = state.battlers[foe];
		if (standing(state, foe) && !std::ranges::contains(kAttackKept, static_cast<Ability>(f.ability)) &&
		    f.stages[Attack] != kMinStage) {
			--f.stages[Attack];
		}
	}
}

void swapIn(BattleState &state, std::uint8_t battler, std::size_t index) {
	Bench b = benchOf(state, battler);
	const Battler newcomer = b.member[index];
	const std::uint8_t place = b.place[index];
	Battler &going = b.member[index];
	going = state.battlers[battler];
	if (const auto kept = std::exchange(state.roosted[battler], std::nullopt)) {
		going.types = *kept;  // its Flying type back as it leaves (battle-moves.md, Roost)
	}
	going.stages.fill(kNeutralStage);
	going.condition = 0;
	going.status = statusKept(going);  // battle-moves.md, Toxic; battle.md, Abilities
	going.moveEffects = 0;
	going.counters = 0;
	b.place[index] = b.out;
	for (std::size_t i = index; i + 1 < b.count && b.place[i] > b.place[i + 1]; ++i) {
		std::swap(b.member[i], b.member[i + 1]);
		std::swap(b.place[i], b.place[i + 1]);
	}
	for (std::size_t i = index; i > 0 && b.place[i - 1] > b.place[i]; --i) {
		std::swap(b.member[i], b.member[i - 1]);
		std::swap(b.place[i], b.place[i - 1]);
	}
	Battler &in = state.battlers[battler];
	in = newcomer;
	in.stages.fill(kNeutralStage);
	unlock(state, battler);
	in.condition = 0;
	in.moveEffects = 0;
	in.counters = 0;
	let(state, battler);
	intimidate(state, battler);
	// It came in during the turn: it counts from the next, as one sent in after a faint (battle-moves.md,
	// Roar and Whirlwind).
	state.arrived[battler] = state.turns + 1;
	state.trapper[battler] = kNoBattler;
	b.out = place;
	// The player's last move at the foe: 0 after a new foe, and not known after the player's own switch.
	state.lastMove = 0;
	state.lastMoveUnknown = battler % kSides == 0;
}

namespace {

// What a handler reads and writes: one battler's move, after the before-move hooks and its PP.
struct Context {
	BattleState &state;
	std::uint8_t who;
	Choice choice;
	const Move &move;
	const Data &data;
	const std::array<std::uint8_t, 4> &speedOrder;
	Turn &turn;
	bool biding;       // a later turn of Bide
	std::uint16_t id;  // the move's number: the chosen one's, or the move Metronome called
	std::uint8_t reached = 0;  // the targets the move has struck before this one (battle-moves.md, Slash)
	// the move the user last used before this one (battle-moves.md, Protect and Detect)
	std::uint16_t previous = 0;
};

using Handler = Result<void> (*)(Context &);

// The HP a hit of `amount` takes from `target`: at most what it has, and one short of that after Endure took this turn
// (battle-moves.md, Endure).
std::uint16_t taken(const Context &c, std::uint8_t target, std::uint32_t amount) {
	const std::uint16_t hp = c.state.battlers[target].hp;
	if (amount < hp) {
		return static_cast<std::uint16_t>(amount);
	}
	return c.turn.endured[target] && hp > 0 ? static_cast<std::uint16_t>(hp - 1) : hp;
}

// The foes of `b` in battler order.
std::array<std::uint8_t, 2> foesOf(std::uint8_t b) {
	return b % 2 == 0 ? std::array<std::uint8_t, 2>{1, 3} : std::array<std::uint8_t, 2>{0, 2};
}

// The chosen foe, or when it is down a retarget: the draw's low bit picks a foe, the other when that one is down
// (battle-doubles.md, Double battles).
std::uint8_t aimAt(BattleState &s, std::uint8_t who, std::uint8_t chosen) {
	// Follow Me on the other side draws the move to its user while it stands (battle-moves.md, Follow Me).
	const std::uint8_t follow = s.followed[(who + 1u) % kSides];
	if (follow != kNoBattler && standing(s, follow)) {
		return follow;
	}
	if (standing(s, chosen)) {
		return chosen;
	}
	const auto foes = foesOf(who);
	const std::uint8_t target = foes[s.rng.next() & 1];
	return standing(s, target) ? target : (foes[0] == target ? foes[1] : foes[0]);
}

// The accuracy hook: the draw at `target`; under `who`'s Lock-On a miss still hits (battle-moves.md,
// Lock-On).
// Whether the target's protection stops the move: it protected itself this turn and the move respects it (battle.md,
// Protect and Detect).
bool shielded(const Context &c, std::uint8_t target, const Move &m) {
	return target != c.who && c.turn.shielded[target] && (m.flags & kProtectable) != 0;
}

// The accuracy draw; a protection makes the move miss after it.
Result<bool> aimHits(Context &c, std::uint8_t target, const Move &m) {
	BattleState &s = c.state;
	const std::uint8_t who = c.who;
	auto hit = hits(s.battlers[who], s.battlers[target], m, static_cast<std::uint16_t>(s.rng.next()),
	                s.gravity != 0, veiled(s, who, target));
	if (hit && s.locked[target] != 0 && s.lockedBy[target] == who) {
		hit = true;
	}
	if (hit && shielded(c, target, m)) {
		return false;
	}
	return hit;
}

// The damage hook's critical hit: the draw at the stage of Focus Energy and the move, which Lucky Chant on
// the target's side ignores (battle.md, Critical hits; battle-moves.md, Focus Energy; Slash; Lucky Chant). A
// move of effect 43 adds its stage again at each target after the first (`reached`). Super Luck, Sniper,
// Battle Armor and Shell Armor are refused.
Result<bool> criticalHit(BattleState &s, std::uint8_t who, std::uint8_t target, const Move &move,
                         std::uint8_t reached = 0) {
	const auto by = static_cast<Ability>(s.battlers[who].ability), at = static_cast<Ability>(s.battlers[target].ability);
	if (by == Ability::SuperLuck || by == Ability::Sniper || at == Ability::BattleArmor || at == Ability::ShellArmor) {
		return fail("battle: a critical hit with Super Luck or Sniper, or at Battle Armor or Shell Armor, is not measured");
	}
	const bool focused = (s.battlers[who].condition & kFocused) != 0;
	const std::size_t stage = (focused ? kFocusedCriticalStages : 0u) +
	                          (move.effect == Effect::HighCritical ? kHighCriticalStages * (reached + 1u) : 0u);
	const std::uint32_t odds = kCriticalOdds[std::min(stage, kCriticalOdds.size() - 1)];
	return s.rng.next() % odds == 0 && s.chant[target % 2] == 0;
}

std::uint8_t randomFactor(BattleState &s) {
	return static_cast<std::uint8_t>(kRandomTop - s.rng.next() % kRandomSpan);
}

// A foe's experience, shared between the player's standing battlers (battle-doubles.md, Double battles:
// experience).
Result<void> giveExperience(BattleState &s, const Battler &foe, const Data &data, Turn &turn);

}  // namespace

Result<void> knockedOut(BattleState &s, std::uint8_t target, const Data &data, Turn &turn) {
	Battler &foe = s.battlers[target];
	if (foe.hp != 0) {
		return {};
	}
	if (foe.ability == raw(Ability::Aftermath)) {
		return fail("battle: a faint with Aftermath is not played");  // battle.md, Abilities
	}
	foe.stages.fill(kNeutralStage);
	foe.condition = 0;
	foe.moveEffects = 0;
	foe.counters = 0;
	let(s, target);
	s.trapper[target] = kNoBattler;
	// A single battle's experience is given as the battle ends.
	return target % 2 == 1 && s.count == 4 ? giveExperience(s, foe, data, turn) : Result<void>{};
}

namespace {

Result<void> giveExperience(BattleState &s, const Battler &foe, const Data &data, Turn &turn) {
	// In a multi battle battler 2 is the partner's, which gains nothing (battle-doubles.md, Multi battles).
	const bool partnerGains = !s.multi && standing(s, 2);
	const auto share = static_cast<std::uint8_t>(standing(s, 0) + (partnerGains ? 1 : 0));
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		Battler &winner = s.battlers[b];
		if (!standing(s, b) || (b == 2 && !partnerGains)) {
			continue;
		}
		auto gained = gain(winner, foe, Kind::Trainer, data, winner.trainerId != s.playerId, share);
		if (!gained) {
			return std::unexpected(gained.error());
		}
		turn.gains.push_back({.battler = b, .gain = std::move(*gained)});
	}
	return {};
}

// Damage dealt to `target`, with the hooks after it: Bide's store (battle-moves.md, Bide).
void strike(Context &c, std::uint8_t target, std::uint16_t dealt) {
	BattleState &s = c.state;
	Battler &foe = s.battlers[target];
	foe.hp = static_cast<std::uint16_t>(foe.hp - dealt);
	if ((foe.condition & kBideTurns) != 0) {
		s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + dealt);
		s.struckBy[target] = c.who;
	}
	// A raging battler still standing gains an attack stage, with no draw (battle-moves.md, Rage).
	if ((foe.condition & kRaging) != 0 && foe.hp > 0 && foe.stages[Attack] != kMaxStage) {
		++foe.stages[Attack];
	}
}

Result<void> fainted(Context &c, std::uint8_t target) {
	return knockedOut(c.state, target, c.data, c.turn);
}

Action actionOf(const Context &c, std::uint8_t target) {
	return Action{.battler = c.who, .slot = c.choice.slot, .target = target, .move = c.id};
}

std::unexpected<Error> untouchable(const Context &c, std::uint8_t target) {
	return fail(std::format("battle: move {} on battler {}, which its type cannot touch, is not measured", c.id,
	                        target));
}

using AfterHit = Result<void> (*)(Context &, std::uint8_t target, Action &);

// Drain: the user gains half the HP the target lost (battle.md, Drain).
// Whether Safeguard covers `target`'s side (battle-moves.md, Safeguard).
bool guarded(const BattleState &s, std::uint8_t target) {
	return s.safeguard[target % kSides] != 0;
}

// The secondary chances Safeguard stops after their draw (battle-moves.md, Safeguard).
constexpr std::array kStatusChances{Effect::ParalysisChance, Effect::ConfusionChance, Effect::PoisonChance,
                                    Effect::BurnChance,      Effect::BurnAndThaw,     Effect::FreezeChance,
                                    Effect::IceFang,         Effect::FireFang,        Effect::ThunderFang,
                                    Effect::PoisonFang};

Result<void> drainAfter(Context &c, std::uint8_t target, Action &a) {
	Battler &self = c.state.battlers[c.who];
	if (a.damage == 0) {
		return {};
	}
	if (c.state.battlers[target].ability == Ability::LiquidOoze) {
		return fail("battle: a drain move on a battler with Liquid Ooze is not measured");
	}
	a.drained = drained(self, a.damage);
	self.hp = static_cast<std::uint16_t>(self.hp + a.drained);
	return {};
}

// Recoil: the user loses a share of the HP the target lost, at least 1, also when the target faints (battle.md,
// Recoil).
Result<void> recoil(Context &c, Action &a, std::uint16_t share) {
	Battler &self = c.state.battlers[c.who];
	if (a.damage == 0) {
		return {};
	}
	a.recoiled = std::max<std::uint16_t>(1, a.damage / share);
	if (self.ability == Ability::RockHead || self.ability == Ability::MagicGuard || self.ability == Ability::Reckless ||
	    a.recoiled >= self.hp) {
		return fail("battle: recoil with Rock Head, Magic Guard or Reckless, or that knocks the user out, is not "
		            "measured");
	}
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	return {};
}

Result<void> quarterRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilShare);
}

Result<void> thirdRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilThirdShare);
}

// Close Combat: the user's defence, then its special defence, one stage down with no draw, also when the target
// faints; a stage at its floor stays (battle-moves.md, Close Combat).
Result<void> lowerOwnDefences(Context &c, std::uint8_t, Action &) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Simple) {
		return fail("battle: Close Combat with Simple is not measured");
	}
	for (const Stage stage : {Defence, SpDefence}) {
		if (self.stages[stage] > kMinStage) {
			self.stages[stage] -= 1;
		}
	}
	return {};
}

// What a damaging hit does to its user, by the move's effect.
// Wake-Up Slap wakes a target it leaves standing (battle-moves.md, Wake-Up Slap).
Result<void> wakeAfter(Context &c, std::uint8_t target, Action &) {
	Battler &foe = c.state.battlers[target];
	if (foe.hp > 0) {
		foe.status &= ~kSleepTurns;
	}
	return {};
}

const std::array<std::pair<Effect, AfterHit>, 5> kAfterHits{{
	{Effect::WakeUpSlap, wakeAfter},
	{Effect::Drain, drainAfter},
	{Effect::Recoil, quarterRecoil},
	{Effect::RecoilThird, thirdRecoil},
	{Effect::LowerOwnDefences, lowerOwnDefences},
}};

Result<void> afterHit(Context &c, std::uint8_t target, Action &a) {
	for (const auto &[e, after] : kAfterHits) {
		if (e == c.move.effect) {
			return after(c, target, a);
		}
	}
	return {};
}

// The chance after a damaging hit, by the move's effect (battle.md: Paralysis, Confusion, Burn and poison, Stat drops
// by chance, Wrap and Bind, Freeze, Flinching), then the after-hit hook of a Fire hit on a frozen target.
Result<void> secondary(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	const auto e = static_cast<Effect>(m.effect);
	const auto take = [](Result<bool> r, bool &into) -> Result<void> {
		if (!r) {
			return std::unexpected(r.error());
		}
		into = *r;
		return {};
	};
	Result<void> r{};
	if (guarded(s, target) && std::ranges::find(kStatusChances, e) != kStatusChances.end()) {
		// the chance's draw is made; Safeguard stops what it would give (battle-moves.md, Safeguard)
		s.rng.next();
	} else if (e == Effect::ParalysisChance || e == Effect::ThunderFang) {
		r = take(chanceToParalyse(s.rng, self, foe, m), a.paralysedTarget);
	} else if (e == Effect::ConfusionChance) {
		r = take(chanceToConfuse(s.rng, self, foe, m), a.confusedTarget);
	} else if (e == Effect::PoisonChance || e == Effect::BurnChance || e == Effect::BurnAndThaw ||
	           e == Effect::FireFang || e == Effect::PoisonFang) {
		Lcg peek = s.rng;
		if ((foe.status & kFreezeBit) != 0 && peek.next() % kPercent < m.effectChance) {
			return fail("battle: a burn chance passed on a frozen target is not measured: which comes first, the burn "
			            "or the thaw");
		}
		r = take(chanceToBurnOrPoison(s.rng, self, foe, m), a.statusTarget);
	} else if (lowersByChance(m)) {
		r = take(chanceToLower(s.rng, self, foe, m), a.lowered);
	} else if (e == Effect::Trap || e == Effect::Whirlpool) {
		if ((foe.condition & kTrapTurns) == 0) {
			hold(s.rng, foe);
			if ((foe.condition & kTrapTurns) != 0) {
				s.trapper[target] = c.who;
			}
		}
	} else if ((e == Effect::IceFang || e == Effect::FreezeChance) && s.weather == Weather::Sun) {
		return fail("battle: a freeze chance in sun is not measured");  // battle-moves.md, Sunny Day
	} else if (e == Effect::IceFang || e == Effect::FreezeChance) {
		r = take(chanceToFreeze(s.rng, self, foe, m), a.statusTarget);
	} else if (e == Effect::Chatter && self.species == kChatot && foe.hp > 0) {
		// A foe Chatot's confusion chance, a draw % 100 at most the chance (battle-moves.md, Chatter).
		Move chattered = m;
		chattered.effectChance = kFoeChatterChance + 1;
		r = take(chanceToConfuse(s.rng, self, foe, chattered), a.confusedTarget);
	} else if (e == Effect::Rampage && (self.condition & kRampageTurns) == 0) {
		// Petal Dance's turns, a draw % 2 + 2, set by its first hit (battle-moves.md, Petal Dance).
		self.condition |= (s.rng.next() % kRampageSpread + kRampageLeast) << kRampageShift;
	} else if (e == Effect::Uproar && (self.condition & kUproarTurns) == 0) {
		// The uproar's turns, a draw % 4 + 3, set by its first hit (battle-moves.md, Uproar).
		self.condition |= (s.rng.next() % kUproarSpread + kUproarLeast) << kUproarShift;
	} else if (const RaiseChance *raise = raiseChanceOf(m)) {
		r = take(chanceToRaise(s.rng, self, foe, m, *raise), a.raisedSelf);
	}
	if (!r) {
		return r;
	}
	if (e == Effect::FlinchChance || e == Effect::Stomp || e == Effect::Twister || e == Effect::IceFang ||
	    e == Effect::FireFang || e == Effect::ThunderFang || e == Effect::FakeOut) {
		bool flinched = false;
		if (auto f = take(chanceToFlinch(s.rng, self, foe, m), flinched); !f) {
			return f;
		}
		c.turn.flinched[target] = c.turn.flinched[target] || flinched;
	}
	if (m.type == Type::Fire && a.damage > 0 && foe.hp > 0 && (foe.status & kFreezeBit) != 0) {
		if (self.ability == Ability::Normalize) {
			return fail("battle: a Fire move with Normalize on a frozen target is not measured");
		}
		foe.status &= ~kFreezeBit;  // battle.md, Freeze
	}
	return {};
}

// A move its target takes nothing from: of a type it cannot touch, or a Ground move at a battler with Levitate
// (battle.md, A type it cannot touch).
bool unhurt(const Move &m, const Battler &target, const formats::move::TypeTable &types) {
	return untouched(m, target, types) || (m.type == Type::Ground && target.ability == Ability::Levitate);
}

// The moves that reach a battler in the air, and underground (battle-moves.md, Bounce; Dig).
constexpr std::array kReachAloft{Effect::Gust, Effect::Twister};
constexpr std::array kReachUnderground{Effect::Earthquake, Effect::Magnitude};

// Whether `target` is in the air from Bounce or underground from Dig, out of the move's reach.
bool aloft(const Context &c, std::uint8_t target, const Move &m) {
	const Battler &b = c.state.battlers[target];
	const auto e = static_cast<Effect>(m.effect);
	return (airborne(b, c.data) && !std::ranges::contains(kReachAloft, e)) ||
	       (underground(b, c.data) && !std::ranges::contains(kReachUnderground, e));
}

// The screen a move meets at `target`: its side's Reflect for a physical move, Light Screen for a special one.
Screened screenedAt(const BattleState &s, std::uint8_t target, const Move &m) {
	if (m.kind == MoveKind::Status) {
		return Screened::None;
	}
	return screensAt(s, target)[m.kind == MoveKind::Physical ? kReflect : kLightScreen];
}

// Jump Kick's crash on a miss: the user loses half the damage the hit would have dealt, at most half the
// target's maximum HP; at a target its type cannot touch, half the target's maximum HP. No pass
// (battle-moves.md, Jump Kick).
Result<void> crashed(Context &c, std::uint8_t target, Action &a, std::uint8_t random) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	if (self.ability == Ability::MagicGuard || self.ability == Ability::Reckless) {
		return fail("battle: Jump Kick's crash with Magic Guard or Reckless is not measured");
	}
	if (screenedAt(s, target, c.move) != Screened::None) {
		return fail("battle: Jump Kick's crash at a side with a screen is not measured");
	}
	const std::uint16_t most = foe.maxHp / kCrashShare;
	if (unhurt(c.move, foe, c.data.types)) {
		a.recoiled = most;
	} else {
		auto d = damage(self, foe, c.move, c.data.types, a.critical, random);
		if (!d) {
			return std::unexpected(d.error());
		}
		a.recoiled = std::min<std::uint16_t>(*d / kCrashShare, most);
	}
	// A crash may knock its user out (battle-moves.md, Jump Kick).
	a.recoiled = std::min(a.recoiled, self.hp);
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	c.turn.actions.push_back(a);
	return knockedOut(s, c.who, c.data, c.turn);
}

// Whether a move that reaches more than one battler hits `target`: a standing foe, or for Discharge's field any
// standing battler but the user (battle-doubles.md, Double battles: spread moves; Discharge).
bool reaches(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	const bool foe = target % 2 != who % 2;
	return standing(s, target) && target != who && (foe || m.target == Target::AllOthers);
}

// The double battle's 3/4, counted at each hit: for both foes while the target's partner stands; for every
// battler but the user while at least 2 battlers other than the target stand, the user counted
// (battle-doubles.md, Discharge).
bool spreadHit(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	constexpr int kOthersForSpread = 2;
	if (m.target == Target::BothFoes) {
		return standing(s, static_cast<std::uint8_t>(target ^ 2));
	}
	if (m.target != Target::AllOthers) {
		return false;
	}
	int others = 0;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		others += b != target && (b == who || standing(s, b)) ? 1 : 0;
	}
	return others >= kOthersForSpread;
}

// Gyro Ball's power at `target` (battle-moves.md, Gyro Ball), from the speeds the last compare stored. A
// speed changed since that compare is refused: whether the game compares again first is not measured.
Result<std::uint16_t> gyroBallPower(const Context &c, const Move &, std::uint8_t target) {
	const BattleState &s = c.state;
	const std::uint8_t who = c.who;
	for (std::uint8_t b : {who, target}) {
		if (s.compared[b] != turnSpeed(s, b)) {
			return fail(std::format("battle: Gyro Ball with battler {}'s speed changed since the last compare is not "
			                        "measured", b));
		}
	}
	return gyroPower(s.compared[who], s.compared[target]);
}

// Wake-Up Slap's power: doubled at a sleeping target (battle-moves.md, Wake-Up Slap).
Result<std::uint16_t> slapPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool asleep = (c.state.battlers[target].status & kSleepTurns) != 0;
	return static_cast<std::uint16_t>(asleep ? m.power * kSlapTenths / kTenths : m.power);
}

// Low Kick and Grass Knot's power: by the target's weight (battle-moves.md, Low Kick and Grass Knot).
Result<std::uint16_t> weightPower(const Context &c, const Move &, std::uint8_t target) {
	const std::uint16_t species = c.state.battlers[target].species;
	if (species >= c.data.weights.size()) {
		return fail(std::format("battle: no weight for species {}", species));
	}
	return powerByWeight(c.data.weights[species]);
}

// Revenge and Avalanche's power: doubled when the target dealt the user damage earlier this turn; a status move, a
// miss and a partner aimed at elsewhere do not count (battle-moves.md, Revenge and Avalanche).
Result<std::uint16_t> revengePower(const Context &c, const Move &m, std::uint8_t target) {
	const bool struck = std::ranges::any_of(c.turn.actions, [&](const Action &a) {
		return a.battler == target && a.target == c.who && a.damage > 0;
	});
	return static_cast<std::uint16_t>(struck ? m.power * kRevengeTenths / kTenths : m.power);
}

// Payback's power: doubled at a target that has had its turn's action already (battle-moves.md, Payback).
Result<std::uint16_t> paybackPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool acted = c.turn.pending[target] == 0;
	return static_cast<std::uint16_t>(acted ? m.power * kPaybackTenths / kTenths : m.power);
}

// Wring Out's power: 1 + 120 x HP / maximum HP of the target, before the accuracy draw (battle-moves.md,
// Wring Out).
Result<std::uint16_t> wringPower(const Context &c, const Move &, std::uint8_t target) {
	const Battler &b = c.state.battlers[target];
	if (b.maxHp == 0) {
		return fail("battle: Wring Out at a target with no maximum HP");
	}
	return static_cast<std::uint16_t>(1 + kWringSpan * b.hp / b.maxHp);
}

// Brine's power: doubled at a target at half its maximum HP or less (battle-moves.md, Brine).
Result<std::uint16_t> brinePower(const Context &c, const Move &m, std::uint8_t target) {
	const Battler &b = c.state.battlers[target];
	const bool low = b.hp <= b.maxHp / 2;
	return static_cast<std::uint16_t>(low ? m.power * kBrineTenths / kTenths : m.power);
}

// Assurance's power: doubled at a target that has lost HP this turn. In a single battle the target's HP can
// only fall before it, by its own action, so HP below the turn's opening is that loss (battle-moves.md,
// Assurance).
Result<std::uint16_t> assurancePower(const Context &c, const Move &m, std::uint8_t target) {
	if (c.state.count == kDoubleCount) {
		return fail("battle: Assurance in a double battle is not measured");
	}
	const bool hurt = c.state.battlers[target].hp < c.turn.opened[target];
	return static_cast<std::uint16_t>(hurt ? m.power * kAssuranceTenths / kTenths : m.power);
}

// Gust's and Twister's power: doubled at a battler in the air (battle-moves.md, Bounce).
Result<std::uint16_t> aloftPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool up = airborne(c.state.battlers[target], c.data);
	return static_cast<std::uint16_t>(up ? m.power * kAloftTenths / kTenths : m.power);
}

// Earthquake's power: doubled at a battler underground (battle-moves.md, Dig).
Result<std::uint16_t> undergroundPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool down = underground(c.state.battlers[target], c.data);
	return static_cast<std::uint16_t>(down ? m.power * kAloftTenths / kTenths : m.power);
}

// Fury Cutter's power: doubled for each hit in a row before it (battle-moves.md, Fury Cutter).
Result<std::uint16_t> furyPower(const Context &c, const Move &m, std::uint8_t) {
	return static_cast<std::uint16_t>(m.power << c.state.furyCuts[c.who]);
}

// Flail and Reversal's power from the user's HP at its use (battle-moves.md, Flail and Reversal).
Result<std::uint16_t> flailPower(const Context &c, const Move &, std::uint8_t) {
	const Battler &self = c.state.battlers[c.who];
	if (self.maxHp == 0) {
		return fail("battle: Flail by a battler with no maximum HP");
	}
	const std::uint32_t share = std::max<std::uint32_t>(self.hp * kFlailScale / self.maxHp, self.hp > 0 ? 1 : 0);
	const auto *band = std::ranges::find_if(kFlailBands, [&](const auto &b) { return share <= b.first; });
	return band == kFlailBands.end() ? kFlailBands.back().second : band->second;
}

// Return's and Frustration's power (battle-moves.md, Frustration and Return).
Result<std::uint16_t> friendshipPower(const Context &c, const Move &m, std::uint8_t) {
	return friendPower(c.state.battlers[c.who], m);
}

// The moves whose power is worked out at their use.
using PowerHook = Result<std::uint16_t> (*)(const Context &, const Move &, std::uint8_t target);
constexpr std::array<std::pair<Effect, PowerHook>, 15> kPowerHooks{{
	{Effect::Gust, aloftPower},
	{Effect::Twister, aloftPower},
	{Effect::Earthquake, undergroundPower},
	{Effect::FuryCutter, furyPower},
	{Effect::Payback, paybackPower},
	{Effect::Assurance, assurancePower},
	{Effect::Brine, brinePower},
	{Effect::WringOut, wringPower},
	{Effect::Return, friendshipPower},
	{Effect::Frustration, friendshipPower},
	{Effect::Flail, flailPower},
	{Effect::GyroBall, gyroBallPower},
	{Effect::Revenge, revengePower},
	{Effect::WakeUpSlap, slapPower},
	{Effect::WeightPower, weightPower},
}};

// The move as it strikes `target`: its record, with the power a hook works out.
Result<Move> poweredAt(const Context &c, std::uint8_t target) {
	Move m = c.move;
	if (m.effect == Effect::Stomp && (c.state.battlers[target].moveEffects & kMinimized) != 0) {
		return fail("battle: Stomp at a battler that used Minimize is not measured");
	}
	for (const auto &[effect, hook] : kPowerHooks) {
		if (m.effect == effect) {
			auto power = hook(c, m, target);
			if (!power) {
				return std::unexpected(power.error());
			}
			m.power = *power;
		}
	}
	// After the power is chosen (battle-moves.md, Helping Hand).
	if (c.turn.helped[c.who]) {
		m.power = static_cast<std::uint16_t>(m.power * kHelpedTenths / kTenths);
	}
	return m;
}

// One target of a damaging move: the critical, random factor and accuracy draws, the damage, drain or recoil,
// the chance, and a pass after a hit (battle.md, A move's draws; battle-doubles.md, Double battles: passes).
// A single battle plays a hit on a target its type cannot touch, with no pass after.
// Brick Break's break (battle-moves.md, Brick Break): after its accuracy test passes at a standing target, even
// one of a type it cannot touch, and before the damage, the target side's Reflect and Light Screen both end, with
// no draw. A miss leaves them.
void breakScreens(Context &c, std::uint8_t target, const Action &a) {
	BattleState &s = c.state;
	if (!a.hit || s.battlers[target].hp == 0) {
		return;
	}
	s.screens[target % kSides] = {};
}

Result<void> hitOne(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	if (m.type == Type::Electric && (foe.ability == Ability::VoltAbsorb || foe.ability == Ability::MotorDrive)) {
		return fail(std::format("battle: an Electric move at ability {} is not measured", foe.ability));
	}
	Action a = actionOf(c, target);
	if (s.criticals) {
		auto critical = criticalHit(s, c.who, target, m, c.reached++);
		if (!critical) {
			return std::unexpected(critical.error());
		}
		a.critical = *critical;
	}
	// Spit Up has no random factor and so no draw for it (battle-moves.md, Stockpile, Spit Up and Swallow).
	const std::uint8_t random = m.effect == Effect::SpitUp ? kRandomTop : randomFactor(s);
	if (aloft(c, target, m)) {
		s.rng.next();  // in the air: the accuracy draw is made, and the move misses (battle-moves.md, Bounce)
		a.hit = false;
	} else if (m.effect == Effect::NeverMiss || m.effect == Effect::VitalThrow) {
		a.hit = !shielded(c, target, m);  // no accuracy draw (battle-moves.md, Swift; Vital Throw)
	} else {
		auto hit = aimHits(c, target, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
	}
	if (!a.hit && m.effect == Effect::CrashOnMiss) {
		return crashed(c, target, a, random);
	}
	if (m.effect == Effect::BrickBreak) {
		if (s.count == kDoubleCount) {
			return fail("battle: Brick Break in a double battle is not measured");
		}
		breakScreens(c, target, a);
	}
	if (a.hit && unhurt(m, foe, c.data.types) && m.effect == Effect::CrashOnMiss) {
		return crashed(c, target, a, random);
	}
	if (a.hit && unhurt(m, foe, c.data.types)) {
		// Magnet Rise's immunity is measured with a chance and in a double battle (battle-moves.md, Magnet
		// Rise).
		if (!lifted(m, foe) && s.count == 4) {
			return untouchable(c, target);
		}
		c.turn.actions.push_back(a);
		return {};
	}
	if (a.hit) {
		const bool spread = spreadHit(s, c.who, target, m);
		auto struck = poweredAt(c, target);
		if (!struck) {
			return std::unexpected(struck.error());
		}
		auto d = damage(self, braced(s, target), *struck, c.data.types, a.critical, random, spread,
		                screenedAt(s, target, *struck), weatherAt(s));
		if (!d) {
			return std::unexpected(d.error());
		}
		a.damage = taken(c, target, *d);
		strike(c, target, a.damage);
		if (auto r = afterHit(c, target, a); !r) {
			return r;
		}
		if (auto r = secondary(c, target, a); !r) {
			return r;
		}
		if (auto r = fainted(c, target); !r) {
			return r;
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	return {};
}

// A damaging move at its chosen foe, or at each standing battler it reaches in speed order, a battler down by then
// skipped (battle-doubles.md, Double battles: spread moves; Discharge), then the pass at the move's end.
Result<void> playDamage(Context &c) {
	// Fake Out works only on the turn its user came in (battle-moves.md, Fake Out); a failure's draws are not
	// measured.
	if (c.move.effect == Effect::FakeOut && c.state.arrived[c.who] != c.state.turns) {
		return fail("battle: Fake Out after its user's first turn is not measured");
	}
	if (c.move.target == Target::Chosen) {
		if (auto r = hitOne(c, aimAt(c.state, c.who, c.choice.target)); !r) {
			return r;
		}
	} else {
		const auto e = c.move.effect;
		const bool chance = e == Effect::ParalysisChance || e == Effect::PoisonChance || e == Effect::BurnChance ||
		                    e == Effect::BurnAndThaw;
		for (std::uint8_t target : c.speedOrder) {
			if (chance && reaches(c.state, c.who, target, c.move) &&
			    c.state.battlers[target].ability == Ability::Synchronize) {
				return fail("battle: Synchronize on a target of a move that reaches more than one is not measured");
			}
		}
		for (std::uint8_t target : c.speedOrder) {
			if (reaches(c.state, c.who, target, c.move)) {
				if (auto r = hitOne(c, target); !r) {
					return r;
				}
			}
		}
	}
	pass(c.state);
	return {};
}

// Magnitude (battle-moves.md, Magnitude): one draw picks the power for every target, then the move plays as
// Earthquake.
Result<void> playMagnitude(Context &c) {
	const std::uint32_t roll = c.state.rng.next() % kMagnitudeSpan;
	const auto *band = std::ranges::find_if(kMagnitudeBands, [&](const auto &b) { return roll < b.first; });
	Move rolled = c.move;
	rolled.power = band->second;
	Context rolledContext{.state = c.state, .who = c.who, .choice = c.choice, .move = rolled, .data = c.data,
	                      .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                      .previous = c.previous};
	return playDamage(rolledContext);
}

// Rage (battle-moves.md, Rage): plain damage; a hit leaves the mark on the user, a miss clears it.
Result<void> playRage(Context &c) {
	if (auto r = playDamage(c); !r) {
		return r;
	}
	std::uint32_t &condition = c.state.battlers[c.who].condition;
	condition = c.turn.actions.back().hit ? condition | kRaging : condition & ~kRaging;
	return {};
}

// Rollout and Ice Ball (battle-moves.md, Rollout): the first use locks the user for five; each doubles the
// base power once for every use before it, and once more after Defense Curl. A miss ends the chain, and so
// does the fifth use.
Result<void> playRollout(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if ((self.condition & kRollLock) == 0) {
		self.condition |= kRollLock;
		s.rolls[c.who] = kRolloutUses;
	}
	const std::uint8_t left = --s.rolls[c.who];
	Move rolled = c.move;
	rolled.power = static_cast<std::uint16_t>(rolled.power << (kRolloutUses - 1 - left));
	if ((self.condition & kCurled) != 0) {
		rolled.power = static_cast<std::uint16_t>(rolled.power * kCurlFactor);
	}
	Context rolledContext{.state = s, .who = c.who, .choice = c.choice, .move = rolled, .data = c.data,
	                      .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                      .previous = c.previous};
	if (auto done = playDamage(rolledContext); !done) {
		return done;
	}
	if (left == 0 || !c.turn.actions.back().hit) {
		self.condition &= ~kRollLock;
		s.rolls[c.who] = 0;
	}
	return {};
}

// Self-Destruct and Explosion (battle-moves.md, Self-Destruct): the user's HP goes to 0 before the first
// target, every other battler is struck as by Earthquake at half defence, and the user faints after.
Result<void> playSelfdestruct(Context &c) {
	BattleState &s = c.state;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if (standing(s, b) && s.battlers[b].ability == Ability::Damp) {
			return fail("battle: Self-Destruct beside Damp is not measured");
		}
	}
	s.battlers[c.who].hp = 0;
	if (auto r = playDamage(c); !r) {
		return r;
	}
	return knockedOut(s, c.who, c.data, c.turn);
}

// The strikes of a multi-hit move: Double Hit's two with no draw, else 2-5 from one or two draws (battle.md,
// Multi-hit moves; Double Hit).
std::uint32_t strikes(Context &c) {
	if (c.move.effect == Effect::DoubleHit) {
		return kDoubleHitStrikes;
	}
	const std::uint32_t first = c.state.rng.next() % kMultiHitSpan;
	return first < kMultiHitFewest ? first + kMultiHitFewest : c.state.rng.next() % kMultiHitSpan + kMultiHitFewest;
}

// A multi-hit move (battle.md, Multi-hit moves): the count from one or two draws, then for each strike a critical
// and random factor, the accuracy draw at the first, and a pass after each strike while the target stands.
Result<void> playMultiHit(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	const bool untouchedFoe = unhurt(c.move, foe, c.data.types);
	if (untouchedFoe && s.count == kDoubleCount) {
		return untouchable(c, target);
	}
	const std::uint32_t count = strikes(c);
	for (std::uint32_t i = 0; i < count && foe.hp > 0; ++i) {
		auto drawn = s.criticals ? criticalHit(s, c.who, target, c.move) : Result<bool>(false);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		const bool critical = *drawn;
		const std::uint8_t random = randomFactor(s);
		if (i == 0) {
			auto hit = aimHits(c, target, c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			// At a type it cannot touch the first strike's draws are made, and nothing more (battle.md, A type
			// it cannot touch).
			if (!a.hit || untouchedFoe) {
				break;
			}
		}
		auto d = damage(self, braced(c.state, target), c.move, c.data.types, critical, random, false,
		                screenedAt(c.state, target, c.move), weatherAt(c.state));
		if (!d) {
			return std::unexpected(d.error());
		}
		const std::uint16_t dealt = taken(c, target, *d);
		strike(c, target, dealt);
		a.damage = static_cast<std::uint16_t>(a.damage + dealt);
		a.critical = a.critical || critical;
		a.strikes += 1;
		if (foe.hp > 0) {
			pass(s);
		} else if (auto r = fainted(c, target); !r) {
			return r;
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// A party member that strikes with Beat Up: its place in the party, species and level.
struct Striker {
	std::uint8_t place = 0;
	std::uint16_t species = 0;
	std::uint8_t level = 0;
};

// Beat Up's strikers in party order (battle-moves.md, Beat Up): the user at its own place, status or not, and
// each other member standing with no status.
std::vector<Striker> beatUpStrikers(const BattleState &s, std::uint8_t who) {
	const Battler &self = s.battlers[who];
	const bool mine = who % kSides == 0;
	std::vector<Striker> out{{.place = mine ? s.playerMember : s.enemyMember, .species = self.species,
	                          .level = self.level}};
	const std::size_t count = mine ? s.playerReserves : s.kind == Kind::Trainer ? s.reserves : 0;
	for (std::size_t i = 0; i < count; ++i) {
		const Battler &b = mine ? s.playerBench[i] : s.reserve[i];
		if (b.hp > 0 && b.status == 0) {
			out.push_back({.place = mine ? s.playerBenchMember[i] : s.reserveMember[i], .species = b.species,
			               .level = b.level});
		}
	}
	std::ranges::sort(out, {}, &Striker::place);
	return out;
}

// Beat Up (battle-moves.md, Beat Up): a strike for each striker, each with a critical and a random factor's
// draw, the accuracy draw at the first. A strike's damage is the striker's base Attack and level against the
// target's base Defence, doubled on a critical hit, then times the random factor, at least 1: no stages, type
// chart, STAB, items or abilities. A pass after each strike while the target stands, and one at the end.
Result<void> playBeatUp(Context &c) {
	BattleState &s = c.state;
	if (s.count == kDoubleCount) {
		return fail("battle: Beat Up in a double battle is not measured");
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	if (foe.species >= c.data.species.size() || c.data.species[foe.species].baseStats[kBaseDefence] == 0) {
		return fail("battle: Beat Up at a species with no base Defence");
	}
	const std::uint32_t defence = c.data.species[foe.species].baseStats[kBaseDefence];
	Action a = actionOf(c, target);
	const auto strikers = beatUpStrikers(s, c.who);
	for (std::size_t i = 0; i < strikers.size() && foe.hp > 0; ++i) {
		const Striker &by = strikers[i];
		if (by.species >= c.data.species.size()) {
			return fail("battle: a Beat Up striker of an unknown species");
		}
		auto drawn = s.criticals ? criticalHit(s, c.who, target, c.move) : Result<bool>(false);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		const std::uint8_t random = randomFactor(s);
		if (i == 0) {
			auto hit = aimHits(c, target, c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			if (!a.hit) {
				break;
			}
		}
		const std::uint32_t attack = c.data.species[by.species].baseStats[kBaseAttack];
		const std::uint32_t levelTerm = kLevelScale * by.level / kLevelShare + kLevelBase;
		std::uint32_t amount = attack * kBeatUpPower * levelTerm / defence / kBeatUpShare + kBeatUpLeast;
		amount *= *drawn ? static_cast<std::uint32_t>(kCriticalFactor) : 1u;
		amount = std::max<std::uint32_t>(amount * random / kRandomTop, 1);
		const std::uint16_t dealt = taken(c, target, amount);
		strike(c, target, dealt);
		a.damage = static_cast<std::uint16_t>(a.damage + dealt);
		a.critical = a.critical || *drawn;
		a.strikes += 1;
		if (foe.hp > 0) {
			pass(s);
		} else if (auto r = fainted(c, target); !r) {
			return r;
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Each fixed-damage effect's amount at `target` (battle.md, Fixed damage; battle-moves.md, Endeavor); 0: the
// move fails.
using FixedAmount = std::uint16_t (*)(const Context &, std::uint8_t target);
constexpr std::array<std::pair<Effect, FixedAmount>, 4> kFixedAmounts{{
	{Effect::SonicBoom, [](const Context &, std::uint8_t) { return kSonicBoomDamage; }},
	{Effect::DragonRage, [](const Context &, std::uint8_t) { return kDragonRageDamage; }},
	{Effect::LevelDamage, [](const Context &c, std::uint8_t) { return std::uint16_t{c.state.battlers[c.who].level}; }},
	{Effect::Endeavor,
	 [](const Context &c, std::uint8_t target) {
		 const std::uint16_t own = c.state.battlers[c.who].hp, theirs = c.state.battlers[target].hp;
		 return static_cast<std::uint16_t>(theirs > own ? theirs - own : 0);
	 }},
}};

// A fixed amount as damage: the user's level, or Sonic Boom's or Dragon Rage's (battle.md, Fixed damage): one
// accuracy draw, a pass after a hit.
Result<void> playFixed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (unhurt(c.move, foe, c.data.types)) {
		if (s.count == 4) {
			return untouchable(c, target);
		}
		c.turn.actions.push_back(a);  // no effect, and no pass after it, as a damaging move's (battle.md, Fixed damage)
		pass(s);
		return {};
	}
	const auto *amount = std::ranges::find_if(kFixedAmounts, [&](const auto &row) { return c.move.effect == row.first; });
	const std::uint16_t fixed = amount->second(c, target);
	a.hit = a.hit && fixed != 0;  // Endeavor fails at a target with no more HP than its user
	if (a.hit) {
		a.damage = taken(c, target, fixed);
		if (a.damage == foe.hp && s.count == 4) {
			return fail(std::format("battle: a faint from fixed damage in a double battle is not measured (battler {})",
			                        target));
		}
		strike(c, target, a.damage);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Sleep, Thunder Wave and confusion (battle.md, Sleep; Paralysis; Confusion): one accuracy draw, the status if it
// takes, a pass when it took.
Result<void> playStatus(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (a.hit && guarded(s, target)) {
		// Safeguard stops it after the accuracy draw, with no other draw (battle-moves.md, Safeguard).
	} else if (a.hit) {
		if (c.move.effect == Effect::Confuse) {
			if ((foe.condition & kConfusionTurns) == 0) {
				if (auto r = confuseTarget(s.rng, foe); !r) {
					return std::unexpected(r.error());
				}
				a.inflicted = a.confusedTarget = true;
			}
		} else {
			auto landed = inflict(s.rng, foe, c.move, c.data.types);
			if (!landed) {
				return std::unexpected(landed.error());
			}
			a.inflicted = a.statusTarget = *landed;
			if (*landed) {
				if (auto r = synchronized(s.battlers[c.who], foe, c.move); !r) {
					return std::unexpected(r.error());
				}
			}
		}
		if (a.inflicted) {
			pass(s);
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Captivate's test at a foe it hit, before the stage changes (battle-moves.md, Captivate): the foe must be of
// the user's other gender.
Result<bool> captivates(const Context &c, const Battler &foe) {
	if (foe.ability == Ability::Oblivious) {
		return fail("battle: Captivate at Oblivious is not measured");
	}
	return attracted(c.state.battlers[c.who], foe, c.data);
}

// The stat moves with a test at each foe they hit; false: the move fails there.
using StatGate = Result<bool> (*)(const Context &, const Battler &foe);
constexpr std::array<std::pair<Effect, StatGate>, 1> kStatGates{{{Effect::Captivate, captivates}}};

Result<bool> passesGate(const Context &c, const Battler &foe) {
	for (const auto &[effect, gate] : kStatGates) {
		if (c.move.effect == effect) {
			return gate(c, foe);
		}
	}
	return true;
}

// A stat-stage move on the user, the chosen foe, or each standing foe in speed order (battle.md, Stat-stage moves;
// Double battles: stat-stage moves): an accuracy draw for each foe, a pass after each that lands, a pass after the
// move.
// The marks a stat-stage move leaves on its user, whether or not the stage moves (battle.md: Battlers; Minimize).
struct StatMark {
	Effect effect;
	std::uint32_t Battler::*word;
	std::uint32_t bit;
};
constexpr std::array<StatMark, 2> kStatMarks{{
	{Effect::DefenseCurl, &Battler::condition, kCurled},
	{Effect::Minimize, &Battler::moveEffects, kMinimized},
}};

Result<void> changeStats(Context &c, const StatChange change) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	for (const StatMark &mark : kStatMarks) {
		if (c.move.effect == mark.effect) {
			self.*mark.word |= mark.bit;
		}
	}
	std::array<std::uint8_t, 4> targets{};
	std::size_t count = 0;
	if (change.self) {
		targets[count++] = c.who;
	} else if (c.move.target == Target::Chosen) {
		targets[count++] = aimAt(s, c.who, c.choice.target);
	} else {
		for (std::uint8_t target : c.speedOrder) {
			if (target % 2 != c.who % 2 && standing(s, target)) {
				targets[count++] = target;
			}
		}
	}
	for (std::size_t i = 0; i < count; ++i) {
		Battler &whose = s.battlers[targets[i]];
		Action a = actionOf(c, targets[i]);
		a.hit = true;
		bool kept = false;  // by the target's ability: the move still lands, with the same draws after
		bool gated = false;  // the move's own test at the foe failed (Captivate)
		if (!change.self) {
			auto hit = aimHits(c, targets[i], c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			if (a.hit) {
				auto passed = passesGate(c, whose);
				if (!passed) {
					return std::unexpected(passed.error());
				}
				gated = !*passed;
				auto blocked = keptByAbility(whose, change.stage);
				if (!blocked) {
					return std::unexpected(blocked.error());
				}
				kept = *blocked;
			}
		}
		// Both stages at the limit: the move fails, with a miss's draws (battle.md: Calm Mind; Tickle).
		const std::uint8_t limit = change.amount > 0 ? kMaxStage : kMinStage;
		const bool failed = gated || (change.also != Hp && whose.stages[change.stage] == limit &&
		                              whose.stages[change.also] == limit);
		if (a.hit && !failed) {
			// Each stage on its own: one at the limit does not stop the other (battle.md, Stat stages).
			for (const Stage st : {change.stage, change.also}) {
				if (!kept && st != Hp) {
					std::uint8_t &stage = whose.stages[st];
					stage = static_cast<std::uint8_t>(std::clamp<int>(stage + change.amount, kMinStage, kMaxStage));
				}
			}
			pass(s);
		}
		c.turn.actions.push_back(a);
	}
	pass(s);
	return {};
}

Result<void> playStat(Context &c) {
	return changeStats(c, *statChange(c.move));
}

// Memento (battle-moves.md, Memento): the user's HP goes to 0 before the accuracy draw, then the target's
// Attack and Special Attack fall by two as a stat move's, failing with both at the limit; the user faints
// after, whether or not it lands.
Result<void> playMemento(Context &c) {
	c.state.battlers[c.who].hp = 0;
	if (auto r = changeStats(c, StatChange{Attack, kMementoDrop, false, SpAttack}); !r) {
		return r;
	}
	return knockedOut(c.state, c.who, c.data, c.turn);
}

// Bide (battle-moves.md, Bide): the lock, a turn of storing, then twice the damage taken at the last battler
// that dealt it, or a foe drawn when that one is down. No draw of its own; a pass on each turn as for a move
// that lands, and at the end.
Result<void> playBide(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = true;
	if (!c.biding) {
		self.condition |= kBideLock | kBideStart;
		s.stored[c.who] = 0;
		s.struckBy[c.who] = kNoBattler;
	} else if (((self.condition -= kBideTurn) & kBideTurns) == 0) {
		self.condition &= ~kBideLock;
		if (s.stored[c.who] == 0 || s.struckBy[c.who] == kNoBattler) {
			a.hit = false;
		} else {
			const std::uint8_t target = aimAt(s, c.who, s.struckBy[c.who]);
			Battler &foe = s.battlers[target];
			if (foe.types[0] == Type::Ghost || foe.types[1] == Type::Ghost || !standing(s, target)) {
				return fail("battle: Bide's release at a Ghost type or with both foes down is not measured");
			}
			a.target = target;
			a.damage = taken(c, target, 2u * s.stored[c.who]);
			if (a.damage == foe.hp && s.count == 4) {
				return fail("battle: a faint from Bide in a double battle is not measured");
			}
			strike(c, target, a.damage);
		}
	}
	if (a.hit) {
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Lock-On: no draw (its accuracy is 0), the lock on the target, a pass and one at the end (battle-moves.md,
// Lock-On).
Result<void> playLock(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = true;
	c.state.locked[target] = kLockTurns;
	c.state.lockedBy[target] = c.who;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Foresight: no draw and no failure; the target is identified, so the chart's rows after its mark are skipped
// against it. A pass for its message and one at the end (battle-moves.md, Foresight).
Result<void> playForesight(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = true;
	c.state.battlers[target].condition |= kIdentified;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Yawn (battle-moves.md, Yawn): no draw; it fails at a target with a status or already drowsy, else the target
// is drowsy, with a pass, and falls asleep at the end of the next turn. A pass at the end. Insomnia, Vital Spirit,
// Leaf Guard, Safeguard and an uproar are refused.
Result<void> playYawn(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	constexpr std::array kWakeful{Ability::Insomnia, Ability::VitalSpirit, Ability::LeafGuard};
	if (std::ranges::contains(kWakeful, static_cast<Ability>(foe.ability)) || s.safeguard[target % kSides] != 0 ||
	    std::ranges::any_of(s.battlers, [](const Battler &x) { return (x.condition & kUproarTurns) != 0; })) {
		return fail("battle: Yawn at Insomnia, Vital Spirit, Leaf Guard, Safeguard or in an uproar is not measured");
	}
	Action a = actionOf(c, target);
	a.hit = foe.status == 0 && (foe.moveEffects & kDrowsy) == 0;
	if (a.hit) {
		foe.moveEffects |= kDrowsyStart;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Mean Look: no draw; the target is held, so it cannot run or switch; it fails at a target already held (battle.md,
// Mean Look).
Result<void> playMeanLook(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Battler &foe = c.state.battlers[target];
	Action a = actionOf(c, target);
	a.hit = (foe.condition & kHeld) == 0;
	if (a.hit) {
		foe.condition |= kHeld;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Future Sight at its use (battle-moves.md, Future Sight): while one is due on the target's slot it fails
// after an accuracy draw; else one draw, the random factor, gives the damage it will deal, and the slot's
// countdown starts.
Result<void> playFutureSight(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = s.foreseen[target] == 0;
	if (!a.hit) {
		(void)s.rng.next();  // the accuracy draw; it fails either way
	} else {
		if (screenedAt(s, target, c.move) != Screened::None) {
			return fail("battle: Future Sight at a side with a screen is not measured");
		}
		auto d = foreseenDamage(s.battlers[c.who], s.battlers[target], c.move, randomFactor(s));
		if (!d) {
			return std::unexpected(d.error());
		}
		s.foreseen[target] = kForeseeTurns;
		s.foreseenBy[target] = c.who;
		s.foreseenMove[target] = a.move;
		s.foreseenDamage[target] = *d;
		s.foreseeing[target % 2] = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Imprison (battle-moves.md, Imprison): no draw. Both foes take a mark whether it works or not; it fails when
// the user has Imprison's mark already, or when no battler on the other side knows one of the user's moves.
Result<void> playImprison(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const auto sharesMove = [&](const Battler &foe) {
		return std::ranges::any_of(foe.moves, [&](std::uint16_t m) {
			return m != 0 && std::ranges::find(self.moves, m) != self.moves.end();
		});
	};
	bool shared = false;
	for (std::size_t b = (c.who + 1u) % 2; b < s.count; b += 2) {
		s.battlers[b].moveEffects |= kImprisonSeen;
		shared = shared || sharesMove(s.battlers[b]);
	}
	Action a = actionOf(c, c.who);
	a.hit = (self.moveEffects & kImprisoning) == 0 && shared;
	if (a.hit) {
		self.moveEffects |= kImprisoning;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

Result<void> play(Context &c, const Move &m);

// The foe a move without a chosen target strikes (battle-moves.md, Metronome): the other side's Follow Me
// user while it stands; else with both foes standing one draw, whose low bit picks the foe; else the standing
// one.
std::uint8_t pickFoe(BattleState &s, std::uint8_t who) {
	const std::uint8_t follow = s.followed[(who + 1u) % kSides];
	if (follow != kNoBattler && standing(s, follow)) {
		return follow;
	}
	const auto foes = foesOf(who);
	if (standing(s, foes[0]) && standing(s, foes[1])) {
		return foes[(s.rng.next() & 1) ^ 1u];
	}
	return standing(s, foes[0]) ? foes[0] : foes[1];
}

// Uproar (battle-moves.md, Uproar): the foe drawn as it starts, as `pickFoe`, then plain damage at it; its
// first hit's chance sets the uproar's turns (`secondary`). Beside Follow Me, and a later miss, it is
// refused.
Result<void> playUproar(Context &c) {
	BattleState &s = c.state;
	if (s.followed[(c.who + 1u) % kSides] != kNoBattler) {
		return fail("battle: Uproar beside Follow Me is not measured");
	}
	const std::uint8_t foe = pickFoe(s, c.who);
	const bool started = (s.battlers[c.who].condition & kUproarTurns) != 0;
	Move aimedMove = c.move;
	aimedMove.target = raw(Target::Chosen);
	Context aimed{.state = s, .who = c.who, .choice = {c.choice.slot, foe}, .move = aimedMove, .data = c.data,
	              .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	              .previous = c.previous};
	if (auto done = playDamage(aimed); !done) {
		return done;
	}
	if (started && !c.turn.actions.back().hit) {
		return fail("battle: Uproar missing during the uproar is not measured");
	}
	return {};
}

// Petal Dance (battle-moves.md, Petal Dance): plain damage at the one foe of a single battle; its first hit's
// chance sets the turns (`secondary`). In a double battle it is refused: the foe each turn is not measured.
Result<void> playRampage(Context &c) {
	if (c.state.count == kDoubleCount) {
		return fail("battle: Petal Dance in a double battle is not measured");
	}
	Move aimedMove = c.move;
	aimedMove.target = raw(Target::Chosen);
	const auto foe = static_cast<std::uint8_t>(c.who ^ 1);
	Context aimed{.state = c.state, .who = c.who, .choice = {c.choice.slot, foe}, .move = aimedMove,
	              .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	              .previous = c.previous};
	return playDamage(aimed);
}

// Metronome (battle-moves.md, Metronome): one draw a pick, move (value mod 467) + 1, again while the user
// knows it or it is on the ROM's list; then the called move plays as if chosen, at a foe it picks when it
// takes one.
Result<void> playMetronome(Context &c) {
	if (c.state.gravity != 0) {
		return fail("battle: Metronome under Gravity is not measured");
	}
	BattleState &s = c.state;
	const Battler &self = s.battlers[c.who];
	std::uint16_t called = 0;
	for (std::uint32_t tries = 0; called == 0; ++tries) {
		if (tries == kMetronomeTries) {
			return fail("battle: Metronome found no move to call");
		}
		const auto pick = static_cast<std::uint16_t>(s.rng.next() % kMetronomeSpan + 1);
		const bool known = std::ranges::find(self.moves, pick) != self.moves.end();
		const bool barred = std::ranges::find(c.data.uncallable, pick) != c.data.uncallable.end();
		called = known || barred ? 0 : pick;
	}
	if (s.count != kDoubleCount) {
		return fail(std::format("battle: Metronome in a single battle (it called move {}) is not measured", called));
	}
	if (auto p = played(called, c.data); !p) {
		return fail(std::format("battle: Metronome called move {}, which is not played: {}", called, p.error().message));
	}
	const Move &m = c.data.moves[called];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]), sportsOn(std::span(s.battlers).first(s.count)));
	std::uint8_t target = c.choice.target;
	if (m.target == Target::Chosen) {
		target = pickFoe(s, c.who);
	}
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = called};
	return play(calledContext, m);
}

Result<void> playFailed(Context &c);

// Stockpile (battle-moves.md, Stockpile, Spit Up and Swallow): at a count of 3 it fails; else the count rises
// with a pass, and Defense and Sp. Def each rise a stage where not at the limit, with no pass, the stages it
// added counted.
Result<void> playStockpile(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = s.stockpile[c.who] < kStockpileMost;
	if (a.hit) {
		++s.stockpile[c.who];
		pass(s);
		for (const auto &[stat, added] : {std::pair{Defence, &s.piledDefence[c.who]},
		                                  std::pair{SpDefence, &s.piledSpDefence[c.who]}}) {
			if (std::uint8_t &stage = self.stages[stat]; stage != kMaxStage) {
				++stage;
				++*added;
			}
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// The count goes and the stages it added come off, each at least 0 (battle-moves.md, Stockpile, Spit Up and
// Swallow).
void unpile(BattleState &s, std::uint8_t who) {
	Battler &self = s.battlers[who];
	self.stages[Defence] = static_cast<std::uint8_t>(std::max(self.stages[Defence] - s.piledDefence[who], 0));
	self.stages[SpDefence] = static_cast<std::uint8_t>(std::max(self.stages[SpDefence] - s.piledSpDefence[who], 0));
	s.stockpile[who] = s.piledDefence[who] = s.piledSpDefence[who] = 0;
}

// Spit Up: at a count of 0 it fails after the accuracy draw; else 100 power for each count, the count and its stages
// gone before the hit.
Result<void> playSpitUp(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t count = s.stockpile[c.who];
	if (count == 0) {
		return playFailed(c);
	}
	unpile(s, c.who);
	Move spat = c.move;
	spat.power = static_cast<std::uint16_t>(kSpitPower * count);
	Context spatContext{.state = s, .who = c.who, .choice = c.choice, .move = spat, .data = c.data,
	                    .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                    .previous = c.previous};
	return playDamage(spatContext);
}

// Swallow: at a count of 0 it fails; else the count and its stages go, and it heals the maximum HP shifted right by
// 3 less the count (at least 1), failing at full HP.
Result<void> playSwallow(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const std::uint8_t count = s.stockpile[c.who];
	Action a = actionOf(c, c.who);
	a.hit = count != 0;
	if (a.hit) {
		unpile(s, c.who);
		const auto heal = static_cast<std::uint16_t>(std::max(self.maxHp >> (kStockpileMost - count), 1));
		a.hit = self.hp < self.maxHp;
		if (a.hit) {
			self.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(self.hp + heal, self.maxHp));
			pass(s);
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Copycat (battle-moves.md, Copycat): the last move any battler used, unless none was or it is on Metronome's
// list, which fails with no draw and a pass at the end; else that move as if chosen, at a foe drawn when it
// takes one.
Result<void> playCopycat(Context &c) {
	BattleState &s = c.state;
	const std::uint16_t copied = s.battleLast;
	const bool barred = copied == 0 || std::ranges::contains(c.data.uncallable, copied);
	if (s.count != kDoubleCount) {
		return fail("battle: Copycat in a single battle is not measured");
	}
	if (barred) {
		Action a = actionOf(c, c.who);
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (auto p = played(copied, c.data); !p) {
		return fail(std::format("battle: Copycat called move {}, which is not played: {}", copied, p.error().message));
	}
	const Move &m = c.data.moves[copied];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]), sportsOn(std::span(s.battlers).first(s.count)));
	const std::uint8_t target = m.target == Target::Chosen ? pickFoe(s, c.who) : c.choice.target;
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = copied};
	return play(calledContext, m);
}

// Assist (battle-moves.md, Assist): the moves of the user's party but itself, a fainted member's too, one
// entry a move slot, without 0 and Metronome's list; with none it fails, else one draw picks one, % the
// count, and it is played as if chosen, a foe drawn as Metronome's is. The engine keeps a double battle's
// party only when its members are the two out, so a side with a member in reserve, a single battle and a
// multi battle are refused.
Result<void> playAssist(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t reserves = c.who % kSides == 0 ? s.playerReserves : s.reserves;
	if (s.count != kDoubleCount || s.multi || reserves != 0 || s.gravity != 0) {
		return fail("battle: Assist with a party member not out, under Gravity, or in a single or multi battle is "
		            "not measured");
	}
	std::vector<std::uint16_t> candidates;
	for (std::uint16_t move : s.battlers[c.who ^ kSides].moves) {
		if (move != 0 && !std::ranges::contains(c.data.uncallable, move)) {
			candidates.push_back(move);
		}
	}
	if (candidates.empty()) {
		Action a = actionOf(c, c.who);
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const std::uint16_t called = candidates[s.rng.next() % candidates.size()];
	if (auto p = played(called, c.data); !p) {
		return fail(std::format("battle: Assist called move {}, which is not played: {}", called, p.error().message));
	}
	const Move &m = c.data.moves[called];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]),
	                          sportsOn(std::span(s.battlers).first(s.count)));
	const std::uint8_t target = m.target == Target::Chosen ? pickFoe(s, c.who) : c.choice.target;
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = called};
	return play(calledContext, m);
}

// Mirror Move (battle-moves.md, Mirror Move): the last move with the mirror flag aimed at the user. With
// none, or one whose effect is on Encore's list, it fails with a pass; else the move is played as if chosen,
// a foe drawn as Metronome's is. A battler that came in during the battle, where the game's draws for a move
// used at it before are not measured, is refused.
Result<void> playMirrorMove(Context &c) {
	BattleState &s = c.state;
	if (s.arrived[c.who] != 0) {
		return fail("battle: Mirror Move by a battler that came in during the battle is not measured");
	}
	const std::uint16_t called = s.mirrored[c.who];
	const bool barred = called == 0 || called >= c.data.moves.size() ||
	                    std::ranges::any_of(kEncoreBarred, [&](MoveId id) {
		                    return raw(id) < c.data.moves.size() &&
		                           c.data.moves[raw(id)].effect == c.data.moves[called].effect;
	                    });
	if (barred) {
		Action a = actionOf(c, c.who);
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (auto p = played(called, c.data); !p) {
		return fail(std::format("battle: Mirror Move called move {}, which is not played: {}", called,
		                        p.error().message));
	}
	const Move &m = c.data.moves[called];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]),
	                          sportsOn(std::span(s.battlers).first(s.count)));
	const std::uint8_t target = m.target == Target::Chosen ? pickFoe(s, c.who) : c.choice.target;
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = called};
	return play(calledContext, m);
}

// Follow Me (battle-moves.md, Follow Me): no draw and no failure; the user's side takes it as its Follow Me
// user, the last one this turn, for the rest of the turn.
Result<void> playFollowMe(Context &c) {
	c.state.followed[c.who % kSides] = c.who;
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// The mark each self-marking move sets in its user's move-effect word (battle.md: Mud Sport; Water Sport;
// Aqua Ring; battle-moves.md, Ingrain).
constexpr std::array<std::pair<Effect, std::uint32_t>, 4> kMarks{{
	{Effect::MudSport, kMudSport},
	{Effect::WaterSport, kWaterSport},
	{Effect::AquaRing, kAquaRing},
	{Effect::Ingrain, kRooted},
}};

// Mud Sport, Water Sport and Aqua Ring (battle-moves.md, Mud Sport; Water Sport; Aqua Ring): no draw; it
// fails while its user carries the move's mark, else the mark is set.
Result<void> playMark(Context &c) {
	const auto found = std::ranges::find(kMarks, static_cast<Effect>(c.move.effect), &std::pair<Effect, std::uint32_t>::first);
	if (found == kMarks.end()) {
		return fail(std::format("battle: effect {} sets no mark", c.move.effect));
	}
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = (self.moveEffects & found->second) == 0;
	if (a.hit) {
		self.moveEffects |= found->second;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Magnet Rise (battle-moves.md, Magnet Rise): no draw; it fails while its turns run, or with Levitate; else
// five turns.
Result<void> playMagnetRise(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if ((self.moveEffects & kRooted) != 0) {
		return fail("battle: Magnet Rise by a battler rooted by Ingrain is not measured");
	}
	Action a = actionOf(c, c.who);
	a.hit = (self.counters & kRiseTurns) == 0 && self.ability != Ability::Levitate;
	if (a.hit) {
		self.moveEffects |= kMagnetRisen;
		self.counters |= kRiseStart;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Haze: no draw and no failure; every battler's stages back to neutral and Focus Energy cleared
// (battle-moves.md, Haze).
Result<void> playHaze(Context &c) {
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		c.state.battlers[b].stages.fill(kNeutralStage);
		c.state.battlers[b].condition &= ~kFocused;
	}
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Psych Up: no draw and no failure; the user takes the target's eight stages, and Focus Energy if the target
// has it (its own is kept). A pass for its message and one at the end (battle-moves.md, Psych Up).
Result<void> playPsychUp(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Battler &self = c.state.battlers[c.who];
	const Battler &foe = c.state.battlers[target];
	self.stages = foe.stages;
	self.condition |= foe.condition & kFocused;
	Action a = actionOf(c, target);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Focus Energy: no draw, a pass if it takes and one at the end; it fails while the user has it
// (battle-moves.md, Focus Energy).
Result<void> playFocus(Context &c) {
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = (self.condition & kFocused) == 0;
	if (a.hit) {
		self.condition |= kFocused;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Lucky Chant: no draw, a pass if it takes and one at the end; it fails while the side has it
// (battle-moves.md, Lucky Chant).
// Safeguard (battle-moves.md, Safeguard): no draw; five turns on the user's side, a pass if it takes and one
// at the end, as Lucky Chant; it fails while the side has it.
Result<void> playSafeguard(Context &c) {
	std::uint8_t &left = c.state.safeguard[c.who % kSides];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kSafeguardTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Chatter (battle-moves.md, Chatter): plain damage, with no draw but by a foe Chatot (`secondary`). The
// player's Chatot is refused: its odds come from the cry the player recorded, which the engine does not keep.
Result<void> playChatter(Context &c) {
	if (c.state.battlers[c.who].species == kChatot && c.who % kSides == 0) {
		return fail("battle: Chatter by the player's Chatot is not measured");
	}
	return playDamage(c);
}

// Sandstorm, Sunny Day, Rain Dance and Hail (battle-moves.md, Sandstorm; Sunny Day; Rain Dance and Hail): no
// draw; five turn ends of the move's weather in place of any other, a pass if it takes and one at the end; it
// fails while that weather is up, Cloud Nine or not.
Result<void> playWeather(Context &c) {
	BattleState &s = c.state;
	const Weather set = weatherSetBy(c.move.effect);
	Action a = actionOf(c, c.who);
	a.hit = s.weather != set;
	if (a.hit) {
		s.weather = set;
		s.weatherLeft = kWeatherTurns;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Stealth Rock (battle-moves.md, Stealth Rock): in a double battle, the foe pick's draw first, taken or not;
// rocks on the foes' side, a pass if it takes and one at the end, as Safeguard; it fails while they lie
// there.
Result<void> playStealthRock(Context &c) {
	bool &rocks = c.state.rocks[(c.who + 1u) % kSides];
	if (c.state.count == kDoubleCount) {
		c.state.rng.next();  // the foe it is aimed at, which changes nothing it does
	}
	Action a = actionOf(c, c.who);
	a.hit = !rocks;
	if (a.hit) {
		rocks = true;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Toxic Spikes (battle-moves.md, Toxic Spikes): no draw; a layer on the foes' side, a pass if it takes and
// one at the end, as Stealth Rock; it fails at two layers.
Result<void> playToxicSpikes(Context &c) {
	if (c.state.count == kDoubleCount) {
		return fail("battle: Toxic Spikes in a double battle is not measured");
	}
	std::uint8_t &layers = c.state.toxicSpikes[(c.who + 1u) % kSides];
	Action a = actionOf(c, c.who);
	a.hit = layers < kToxicSpikesMost;
	if (a.hit) {
		++layers;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Tailwind (battle-moves.md, Tailwind): no draw; three turn ends on the user's side, a pass if it takes and
// one at the end, as Safeguard; it fails while the side has it.
Result<void> playTailwind(Context &c) {
	std::uint8_t &left = c.state.tailwind[c.who % kSides];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kTailwindTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

Result<void> playChant(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = c.state.chant[c.who % 2] == 0;
	if (a.hit) {
		c.state.chant[c.who % 2] = kChantTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Reflect and Light Screen: no draw, a pass if it takes and one at the end, as Lucky Chant; it fails while the side has
// it (battle-moves.md, Reflect and Light Screen). Light Clay's longer screen is refused.
Result<void> playScreen(Context &c) {
	if (c.state.battlers[c.who].item == kLightClay) {
		return fail("battle: a screen with Light Clay is not measured");
	}
	const Screen screen = c.move.effect == Effect::Reflect ? kReflect : kLightScreen;
	std::uint8_t &left = c.state.screens[c.who % kSides][screen];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kScreenTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Morning Sun, Synthesis and Moonlight, and Recover's moves: no draw; the user heals half its maximum HP, a
// pass if it heals and one at the end; it fails at full HP (battle-moves.md, Morning Sun). Morning Sun's
// moves in sand, rain or hail heal a quarter, at least 1 (battle-moves.md, Sandstorm; Rain Dance and Hail),
// and in sun 20/30, at least 1 (battle-moves.md, Sunny Day).
Result<void> playMorningSun(Context &c) {
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = self.hp < self.maxHp;
	if (a.hit) {
		const Weather w = c.move.effect == Effect::MorningSun ? weatherAt(c.state) : Weather::None;
		const std::uint32_t heal =
			w == Weather::None  ? std::uint32_t{self.maxHp} / kSunlessHealShare
			: w == Weather::Sun ? std::max<std::uint32_t>(self.maxHp * kSunHealTop / kSunHealShare, 1u)
			                    : std::max<std::uint32_t>(self.maxHp / kWeatherHealShare, 1u);
		self.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(self.hp + heal, self.maxHp));
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Rest (battle-moves.md, Rest): no draw. At full HP it fails; otherwise the user's other status is cleared,
// its sleep counter set to kRestSleep and its HP to the maximum. Insomnia, Vital Spirit, an uproar and a user
// already asleep are refused.
Result<void> playRest(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Insomnia || self.ability == Ability::VitalSpirit) {
		return fail(std::format("battle: Rest with ability {} is not measured", self.ability));
	}
	if ((self.status & kSleepTurns) != 0) {
		return fail("battle: Rest by a battler asleep is not measured");
	}
	const auto active = std::span(c.state.battlers).first(c.state.count);
	if (std::ranges::any_of(active, [](const Battler &b) { return (b.condition & kUproarTurns) != 0; })) {
		return fail("battle: Rest during an uproar is not measured");
	}
	Action a = actionOf(c, c.who);
	a.hit = self.hp < self.maxHp;
	if (a.hit) {
		self.status = kRestSleep;
		self.hp = self.maxHp;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// The two-turn moves, and the effect each strikes with on its second turn (battle-moves.md, Bounce; Dig).
struct TwoTurn {
	Effect effect, strike;
	std::uint32_t mark;  // in the move-effect word between the turns
};
constexpr std::array<TwoTurn, 2> kTwoTurnStrikes{{{Effect::Bounce, Effect::ParalysisChance, kInAir},
                                                 {Effect::Dig, Effect::PlainDamage, kUnderground}}};

// Whether `b` is between the turns of Bounce or Dig.
bool hiddenAway(const Battler &b, const Data &data) {
	return airborne(b, data) || underground(b, data);
}

// Bounce and Dig (battle-moves.md, Bounce; Dig): on the first turn the user goes up or underground, with two
// passes, and the move is locked; on the second it comes back and strikes, Bounce as a move with a chance to
// paralyse, Dig as a plain hit. A battler held between the turns is refused.
Result<void> playBounce(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if (c.state.count == kDoubleCount) {
		return fail(std::format("battle: move of effect {} in a double battle is not measured", c.move.effect));
	}
	const auto *row = std::ranges::find(kTwoTurnStrikes, static_cast<Effect>(c.move.effect), &TwoTurn::effect);
	if (row == kTwoTurnStrikes.end()) {
		return fail(std::format("battle: no two-turn strike for effect {}", c.move.effect));
	}
	if (!hiddenAway(self, c.data)) {
		self.condition |= kChargeLock;
		self.moveEffects |= row->mark;
		Action a = actionOf(c, c.who);
		c.turn.actions.push_back(a);
		pass(c.state);  // its going up, and the move's end
		pass(c.state);
		return {};
	}
	self.condition &= ~kChargeLock;
	self.moveEffects &= ~row->mark;
	Move strike = c.move;
	strike.effect = raw(row->strike);
	Context down{.state = c.state, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	             .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	             .previous = c.previous};
	if (auto r = hitOne(down, aimAt(c.state, c.who, c.choice.target)); !r) {
		return r;
	}
	const std::uint8_t target = c.turn.actions.back().target;
	if (!c.turn.actions.back().hit || unhurt(strike, c.state.battlers[target], c.data.types)) {
		pass(c.state);  // a miss as it comes back, or a target its type cannot touch, passes once more
	}
	pass(c.state);
	return {};
}

// SolarBeam (battle-moves.md, SolarBeam): in sun it strikes at once; else on the first turn it charges, with
// two passes and no draw, and the move is locked; on the second it strikes as a plain hit, with a pass at the
// end. Rain, sand or hail, where its damage is halved, and a double battle are refused.
Result<void> playSolarBeam(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (s.count == kDoubleCount || (s.weather != Weather::None && s.weather != Weather::Sun)) {
		return fail("battle: SolarBeam in a double battle, or in rain, sand or hail, is not measured");
	}
	const bool charged = (self.condition & kChargeLock) != 0;
	if (!charged && s.weather != Weather::Sun) {
		self.condition |= kChargeLock;
		c.turn.actions.push_back(actionOf(c, c.who));
		pass(s);  // its charge, and the move's end
		pass(s);
		return {};
	}
	self.condition &= ~kChargeLock;
	Move strike = c.move;
	strike.effect = raw(Effect::PlainDamage);
	Context beam{.state = s, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	             .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	             .previous = c.previous};
	if (auto r = hitOne(beam, aimAt(s, c.who, c.choice.target)); !r) {
		return r;
	}
	pass(s);
	return {};
}

// Last Resort (battle-moves.md, Last Resort): with two moves or more, all but one of them used since the user
// came in (itself not counted), a plain hit; else it fails after the accuracy draw, as a move that fails.
Result<void> playLastResort(Context &c) {
	if (lastResortReady(c.state.battlers[c.who], usedCount(c.state.usedMoves[c.who]))) {
		return playDamage(c);
	}
	return playFailed(c);
}

// Roost (battle-moves.md, Roost): no draw; the user heals half its maximum HP, at least 1, a pass if it heals
// and one at the end; it fails at full HP. After a heal its Flying type is gone until the step ends: the other
// type stands alone, and a battler of Flying alone has no type.
Result<void> playRoost(Context &c) {
	if (c.state.count == kDoubleCount) {
		return fail("battle: Roost in a double battle is not measured");
	}
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = self.hp < self.maxHp;
	if (a.hit) {
		const std::uint32_t heal = std::max<std::uint32_t>(self.maxHp / kSunlessHealShare, 1u);
		self.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(self.hp + heal, self.maxHp));
		std::optional<std::array<std::uint8_t, 2>> &kept = c.state.roosted[c.who];
		if (!kept && std::ranges::contains(self.types, raw(Type::Flying))) {
			kept = self.types;
			for (std::size_t i = 0; i < self.types.size(); ++i) {
				const std::uint8_t other = (*kept)[1 - i];
				if (self.types[i] == raw(Type::Flying)) {
					self.types[i] = other == raw(Type::Flying) ? raw(Type::Typeless) : other;
				}
			}
		}
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Acupressure (battle-moves.md, Acupressure): at the user, or its partner where chosen and standing. The
// stages below +6, Attack to evasion in order, are listed; with none it fails with no draw. Else one draw
// picks one, which rises 2 (at most to +6), with a pass. A pass at the end.
Result<void> playAcupressure(Context &c) {
	BattleState &s = c.state;
	const auto partner = static_cast<std::uint8_t>(c.who ^ 2u);
	const bool atPartner = s.count == kDoubleCount && c.choice.target == partner && standing(s, partner);
	const std::uint8_t target = atPartner ? partner : c.who;
	Battler &whose = s.battlers[target];
	std::array<Stage, 7> open{};
	std::size_t count = 0;
	for (const Stage st : {Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion}) {
		if (whose.stages[st] < kMaxStage) {
			open[count++] = st;
		}
	}
	Action a = actionOf(c, target);
	a.hit = count != 0;
	if (a.hit) {
		std::uint8_t &stage = whose.stages[open[s.rng.next() % count]];
		stage = static_cast<std::uint8_t>(std::min<int>(stage + kAcupressureRise, kMaxStage));
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Refresh (battle-moves.md, Refresh): no draw; with the user poisoned, badly poisoned, burned or paralysed it
// clears the status word, with a pass, and fails otherwise, asleep or frozen too. A pass at the end.
Result<void> playRefresh(Context &c) {
	Battler &self = c.state.battlers[c.who];
	constexpr std::uint32_t kCured = kPoisoned | kBadlyPoisoned | kBurned | kParalysed;
	Action a = actionOf(c, c.who);
	a.hit = (self.status & kCured) != 0;
	if (a.hit) {
		self.status = 0;  // the whole word, the Toxic counter with it
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Fling with no held item (battle-moves.md, Fling): it fails after the accuracy draw, as Feint does. The
// engine refuses a battler holding an item it does not play, so Fling never has one to throw.
Result<void> playFling(Context &c) {
	if (c.state.battlers[c.who].item != 0) {
		return fail("battle: Fling with a held item is not measured");
	}
	return playFailed(c);
}

// Recycle (battle-moves.md, Recycle): no draw; it fails while the user holds an item or has used none up;
// else the item it used up comes back, with a pass, and the record is cleared. A pass at the end.
Result<void> playRecycle(Context &c) {
	Battler &self = c.state.battlers[c.who];
	std::uint16_t &used = c.state.usedItem[c.who];
	Action a = actionOf(c, c.who);
	a.hit = self.item == 0 && used != 0;
	if (a.hit) {
		self.item = used;
		used = 0;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// A move that fails after the accuracy draw, with the pass at the end (battle-moves.md, Feint).
Result<void> playFailed(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = false;
	(void)c.state.rng.next();  // the accuracy draw; it fails either way
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Feint works only at a target that protected itself this turn: it lifts the protection, then deals plain damage;
// elsewhere it fails (battle-moves.md, Feint).
Result<void> playFeint(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (!c.turn.shielded[target]) {
		return playFailed(c);
	}
	c.turn.shielded[target] = false;
	return playDamage(c);
}

// Protect and Detect (battle-moves.md, Protect and Detect): the counter is cleared unless the user's last
// move was one of the chain; then one 16-bit draw, which must not pass the counter's top, and the user must
// not be the last to act.
// Success marks the user for the turn and counts up, with a pass; failure clears the counter. A pass at the end.
Result<void> playProtect(Context &c) {
	BattleState &s = c.state;
	std::uint8_t &uses = s.protects[c.who];
	if (!std::ranges::contains(kProtectChain, static_cast<MoveId>(c.previous))) {
		uses = 0;
	}
	if (c.turn.left[c.who] == 0) {
		return fail("battle: Protect outside a turn of moves is not measured");
	}
	const auto draw = static_cast<std::uint16_t>(s.rng.next());
	Action a = actionOf(c, c.who);
	a.hit = draw <= kProtectOdds[uses] && c.turn.left[c.who] > 1;
	if (a.hit) {
		(c.move.effect == Effect::Endure ? c.turn.endured : c.turn.shielded)[c.who] = true;
		uses = static_cast<std::uint8_t>(std::min<std::size_t>(uses + 1u, kProtectOdds.size() - 1));
		pass(s);
	} else {
		uses = 0;
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Curse's stages for a user that is not a Ghost, in the game's order; each at its limit stays
// (battle-moves.md, Curse).
constexpr std::array<std::pair<Stage, std::int8_t>, 3> kCurseStages{{{Speed, -1}, {Attack, 1}, {Defence, 1}}};

// Curse (battle-moves.md, Curse), no accuracy draw. A Ghost user pays half its maximum HP to curse the
// target, which fails at a target already cursed or protected; any other user's stages change, with no
// failure. A pass if it takes, and one at the end.
Result<void> playCurse(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (!ghostly(self)) {
		Action a = actionOf(c, c.who);
		a.hit = true;
		for (const auto &[stage, by] : kCurseStages) {
			std::uint8_t &at = self.stages[stage];
			at = static_cast<std::uint8_t>(std::clamp<int>(at + by, kMinStage, kMaxStage));
		}
		pass(s);
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	a.hit = !c.turn.shielded[target] && (foe.condition & kCursed) == 0;
	if (a.hit) {
		const auto cost = static_cast<std::uint16_t>(std::max(self.maxHp / kCurseCostShare, 1));
		if (cost >= self.hp) {
			return fail("battle: a Ghost's Curse that knocks out its user is not measured");
		}
		foe.condition |= kCursed;
		self.hp = static_cast<std::uint16_t>(self.hp - cost);
		a.recoiled = cost;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Spite (battle-moves.md, Spite): after the accuracy draw, the target's last move, in the first slot that
// holds it, loses 4 PP or what it has left; it fails when the target has no last move, no longer holds it, or
// has no PP left for it.
// A pass if it takes, and one at the end.
Result<void> playSpite(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint16_t last = s.used[target];
	const auto slot = static_cast<std::size_t>(std::ranges::find(foe.moves, last) - foe.moves.begin());
	a.hit = *hit && last != 0 && slot < foe.moves.size() && foe.pp[slot] != 0;
	if (a.hit) {
		foe.pp[slot] = static_cast<std::uint8_t>(foe.pp[slot] - std::min(foe.pp[slot], kSpitePp));
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Taunt (battle-moves.md, Taunt): after the accuracy draw it fails at a target already taunted; else one draw
// sets the target's turns, 3 to 5, with a pass. A pass at the end.
Result<void> playTaunt(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && s.taunted[target] == 0;
	if (a.hit) {
		s.taunted[target] = static_cast<std::uint8_t>(kTauntLeast + s.rng.next() % kTauntSpread);
		a.inflicted = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Sucker Punch (battle-moves.md, Sucker Punch): damage when its target has yet to use a move with power this
// turn; else it fails after the accuracy draw, as Feint does.
Result<void> playSuckerPunch(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	const std::uint16_t coming = c.turn.pending[target];
	if (coming != 0 && coming < c.data.moves.size() && c.data.moves[coming].power > 0) {
		return playDamage(c);
	}
	return playFailed(c);
}

// A recharge move (battle-moves.md, Recharge): plain damage; a hit that lands marks the user, a miss or no
// effect does not.
Result<void> playRecharge(Context &c) {
	const std::size_t before = c.turn.actions.size();
	if (auto r = playDamage(c); !r) {
		return r;
	}
	const bool landed = std::any_of(c.turn.actions.begin() + static_cast<std::ptrdiff_t>(before), c.turn.actions.end(),
	                                [&](const Action &a) { return a.battler == c.who && a.hit && a.damage > 0; });
	if (landed) {
		c.state.battlers[c.who].condition |= kRecharging;
	}
	return {};
}

// Swagger (battle-moves.md, Swagger): after the accuracy draw, the target's Attack two stages up unless at
// the top, then confusion unless confused; it fails at the top and confused.
Result<void> playSwagger(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const bool top = foe.stages[Attack] == kMaxStage, confused = (foe.condition & kConfusionTurns) != 0;
	a.hit = *hit && !(top && confused);
	if (a.hit) {
		if (!top) {
			foe.stages[Attack] = static_cast<std::uint8_t>(std::min<int>(foe.stages[Attack] + kSwaggerStages, kMaxStage));
		}
		if (!confused && !guarded(s, target)) {
			if (auto r = confuseTarget(s.rng, foe); !r) {
				return std::unexpected(r.error());
			}
			a.inflicted = a.confusedTarget = true;
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Gravity (battle-moves.md, Gravity): no draw; five turns, failing while they run. Gravity beside a battler
// under Magnet Rise is refused: what it clears is not measured.
Result<void> playGravity(Context &c) {
	BattleState &s = c.state;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if ((s.battlers[b].moveEffects & kMagnetRisen) != 0 || hiddenAway(s.battlers[b], c.data)) {
			return fail("battle: Gravity beside Magnet Rise or a battler in the air or underground is not measured");
		}
	}
	Action a = actionOf(c, c.who);
	a.hit = s.gravity == 0;
	if (a.hit) {
		s.gravity = kGravityTurns;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Mimic (battle-moves.md, Mimic): no draw and only the pass at the end; the target's last used move takes
// Mimic's slot for the battle, with at most 5 PP.
// It fails with no last move, one the user knows, or one on the list. Single battles, whose party keeps only the PP,
// are refused.
Result<void> playMimic(Context &c) {
	BattleState &s = c.state;
	if (s.count != kDoubleCount) {
		return fail("battle: Mimic in a single battle is not measured");
	}
	Battler &self = s.battlers[c.who];
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const std::uint16_t copied = s.used[target];
	Action a = actionOf(c, target);
	const auto slot = static_cast<std::size_t>(std::ranges::find(self.moves, c.id) - self.moves.begin());
	a.hit = copied != 0 && copied < c.data.moves.size() && slot < self.moves.size() &&
	        !std::ranges::contains(kUnmimicable, copied) && !std::ranges::contains(self.moves, copied);
	if (a.hit) {
		self.moves[slot] = copied;
		self.pp[slot] = std::min(c.data.moves[copied].pp, kMimicPp);
		self.counters |= kMimickedFirst << slot;
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Splash (battle.md, Splash): nothing happens; no draw, a pass as for a move that takes, and the pass at the end.
Result<void> playSplash(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Charge (battle-moves.md, Charge): no draw and no failure; the mark and its two turns, again at each use,
// then sp. def +1 with a pass, none at the limit, and the pass at the end.
Result<void> playCharge(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	self.moveEffects |= kCharged;
	s.charged[c.who] = kChargeTurns;
	Action a = actionOf(c, c.who);
	a.hit = true;
	if (std::uint8_t &stage = self.stages[SpDefence]; stage != kMaxStage) {
		++stage;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Encore (battle-moves.md, Encore): after the accuracy draw it fails at a target already encored, one that
// has not moved, or whose last move is gone, out of PP or of a barred effect; else one draw sets its count,
// with a pass.
Result<void> playEncore(Context &c) {
	BattleState &s = c.state;
	if (s.count != kDoubleCount) {
		return fail("battle: Encore in a single battle is not measured");
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint16_t last = s.used[target];
	const auto slot = static_cast<std::uint8_t>(std::ranges::find(foe.moves, last) - foe.moves.begin());
	const bool barred = last >= c.data.moves.size() || std::ranges::any_of(kEncoreBarred, [&](MoveId id) {
		return raw(id) < c.data.moves.size() && c.data.moves[raw(id)].effect == c.data.moves[last].effect;
	});
	a.hit = *hit && s.encored[target] == 0 && last != 0 && slot < foe.moves.size() && foe.pp[slot] != 0 && !barred;
	if (a.hit) {
		s.encored[target] = last;
		s.encoreSlot[target] = slot;
		s.encoreLeft[target] = static_cast<std::uint8_t>(kEncoreLeast + s.rng.next() % kEncoreSpread);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Disable (battle-moves.md, Disable): after the accuracy draw it fails at a target with a move already
// disabled, or whose last move is none, gone or out of PP; else one draw sets the count, 3 to 6, with a pass.
// A pass at the end.
Result<void> playDisable(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint16_t last = s.used[target];
	const auto slot = static_cast<std::size_t>(std::ranges::find(foe.moves, last) - foe.moves.begin());
	a.hit = *hit && s.disabled[target] == 0 && last != 0 && slot < foe.moves.size() && foe.pp[slot] != 0;
	if (a.hit) {
		s.disabled[target] = last;
		s.disableLeft[target] = static_cast<std::uint8_t>(kDisableLeast + s.rng.next() % kDisableSpread);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Helping Hand (battle-moves.md, Helping Hand): no draw; it fails outside a double battle, at a partner down
// or that has had its turn, or when the user or the partner is already helped. Else the partner is helped
// this turn, with a pass. A pass at the end.
Result<void> playHelpingHand(Context &c) {
	BattleState &s = c.state;
	const auto partner = static_cast<std::uint8_t>(c.who ^ 2u);
	Action a = actionOf(c, partner);
	a.hit = s.count == kDoubleCount && standing(s, partner) && c.turn.pending[partner] != 0 &&
	        !c.turn.helped[c.who] && !c.turn.helped[partner];
	if (a.hit) {
		c.turn.helped[partner] = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Worry Seed (battle-moves.md, Worry Seed): after the accuracy draw it fails at Truant, Multitype or a
// Griseous Orb; else the target's ability becomes Insomnia, with a pass. A pass at the end. A sleeping target
// is refused: its waking is not measured.
Result<void> playWorrySeed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && foe.ability != Ability::Truant && foe.ability != Ability::Multitype &&
	        foe.item != kGriseousOrb;
	if (a.hit) {
		if ((foe.status & kSleepBits) != 0) {
			return fail("battle: Worry Seed at a sleeping battler is not measured");
		}
		foe.ability = raw(Ability::Insomnia);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Role Play (battle-moves.md, Role Play): no draw. It fails for a user with Multitype or a Griseous Orb, or
// at a target with Wonder Guard, Multitype or no ability; else the user takes the target's ability, with a
// pass. A pass at the end. Taking Truant, Slow Start, Trace or Forecast, or a double battle, is refused.
Result<void> playRolePlay(Context &c) {
	BattleState &s = c.state;
	if (s.count == kDoubleCount) {
		return fail("battle: Role Play in a double battle is not measured");
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &self = s.battlers[c.who];
	const Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	a.hit = self.ability != raw(Ability::Multitype) && self.item != kGriseousOrb &&
	        !std::ranges::contains(kUncopied, static_cast<Ability>(foe.ability)) && foe.ability != 0;
	if (a.hit) {
		if (std::ranges::contains(kCopyUnmeasured, static_cast<Ability>(foe.ability))) {
			return fail(std::format("battle: Role Play taking ability {} is not measured", foe.ability));
		}
		self.ability = foe.ability;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Leech Seed (battle-moves.md, Leech Seed): after the accuracy draw it fails at a Grass target or one already
// seeded; else the target gets the mark and the user's battler. A pass if it takes, and one at the end.
Result<void> playLeechSeed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const bool grass = foe.types[0] == Type::Grass || foe.types[1] == Type::Grass;
	a.hit = *hit && !grass && (foe.moveEffects & kSeeded) == 0;
	if (a.hit) {
		foe.moveEffects |= kSeeded | c.who;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Roar's switch in a single battle, at either side (battle-moves.md, Roar and Whirlwind): with the user below
// the target's level, a draw whose low byte times the two levels' sum, over 256, plus 1, must pass a quarter
// of the target's level, or the move fails. Then draws pick a place in the target's party, % its size, again
// until a reserve's; that reserve comes in, with its ability pass. A target that has not yet moved this turn,
// and Stealth Rock on its side, are refused.
constexpr std::uint32_t kLevelByte = 0xFF, kLevelShift = 8, kLevelQuarter = 4;

// Roar's level test: a user at the target's level or above passes with no draw.
bool levelPasses(BattleState &s, const Battler &user, const Battler &foe) {
	if (user.level >= foe.level) {
		return true;
	}
	const std::uint32_t roll = s.rng.next() & kLevelByte;
	return (roll * (user.level + foe.level) >> kLevelShift) + 1 > foe.level / kLevelQuarter;
}

Result<void> roarOut(Context &c, Action &a, std::uint8_t target) {
	BattleState &s = c.state;
	const Battler &user = s.battlers[c.who], &foe = s.battlers[target];
	if (std::ranges::none_of(c.turn.actions, [target](const Action &x) { return x.battler == target; })) {
		return fail("battle: Roar before its target moved is not measured");
	}
	Bench bench = benchOf(s, target);
	if (hazardous(s, target) || bench.party <= bench.count || bench.party > bench.member.size() + 1) {
		return fail("battle: Roar's switch onto Stealth Rock or Toxic Spikes, or with no party size, is not "
		            "measured");
	}
	if (!levelPasses(s, user, foe)) {
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const auto reserved = std::span(bench.place).first(bench.count);
	auto found = reserved.end();
	while (found == reserved.end()) {
		const auto place = static_cast<std::uint8_t>(s.rng.next() % bench.party);
		found = std::ranges::find(reserved, place);
	}
	a.hit = true;
	c.turn.actions.push_back(a);
	swapIn(s, target, static_cast<std::size_t>(found - reserved.begin()));
	pass(s);  // the newcomer's ability pass: a pass, a draw for each battler
	(target % kSides == 1 ? c.turn.forcedIn : c.turn.playerForcedIn) = bench.out;
	pass(s);
	return {};
}

// Roar and Whirlwind (battle-moves.md, Roar and Whirlwind): after the accuracy draw, it fails at a target
// with Suction Cups or Ingrain. A single wild battle ends after the level test. In a trainer battle it fails
// unless the target's side has more members able to fight than battlers out (in a double both of its places
// count, a fainted partner's too), and forces a switch (`roarOut`). A double battle's switch at the
// trainer's side or with no party seated, a wild double battle and a multi battle's split parties are
// refused.
Result<void> playRoar(Context &c) {
	BattleState &s = c.state;
	if (s.multi || (s.kind == Kind::Wild && s.count == kDoubleCount)) {
		return fail("battle: Roar in a multi battle or a wild double battle is not measured");
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &foe = s.battlers[target];
	if (foe.ability == Ability::Soundproof) {
		return fail("battle: Roar at Soundproof is not measured");
	}
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint8_t partner = target ^ kSides;
	const int places = s.count == kDoubleCount ? kSides : 1;
	const int out = int(standing(s, target)) + (s.count == kDoubleCount ? int(standing(s, partner)) : 0);
	const int reserves = target % kSides == 0 ? s.playerReserves : s.reserves;
	const bool kept = foe.ability == Ability::SuctionCups || (foe.moveEffects & kRooted) != 0;
	if (*hit && !kept && s.kind == Kind::Wild) {
		// A wild battle ends after the level test, whichever side used it: nothing comes in
		// (battle-moves.md, Roar and Whirlwind).
		a.hit = levelPasses(s, s.battlers[c.who], foe);
		c.turn.actions.push_back(a);
		s.over = s.ran = a.hit;
		if (!a.hit) {
			pass(s);  // an end has no pass, as a run's
		}
		return {};
	}
	if (*hit && !kept && out + reserves > places) {
		if (s.count == kDoubleCount && (target % kSides == 1 || s.playerParty == 0)) {
			return fail("battle: Roar's switch in a double battle at the trainer, or with no party, is not "
			            "measured");
		}
		return roarOut(c, a, target);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Which of the bench Baton Pass or U-turn brings in: the trainer's pick as after a faint (no draw), or the
// member of the party place the player chose with the move.
Result<std::size_t> passedTo(Context &c, const Bench &bench) {
	BattleState &s = c.state;
	const std::span<const Battler> members(bench.member.data(), bench.count);
	if (c.who == 1) {
		return bench.count == 1 ? Result<std::size_t>{0} :
		                          nextMember(members, s.battlers[1], s.battlers[0], c.data);
	}
	const auto places = std::span(bench.place).first(bench.count);
	const auto at = c.choice.passTo ? std::ranges::find(places, *c.choice.passTo) : places.end();
	if (at == places.end() || members[static_cast<std::size_t>(at - places.begin())].hp == 0) {
		return fail("battle: the player's Baton Pass or U-turn needs a member able to fight chosen");
	}
	return static_cast<std::size_t>(at - places.begin());
}

// Baton Pass (battle-moves.md, Baton Pass): no draw of its own. It fails with no member on the user's side
// to come in. Otherwise the user goes back, the member its trainer picks (`passedTo`) comes in, and the
// stages and the kept bits of the condition and move-effect words pass to it; then the newcomer's ability
// pass. One in a double battle and one onto Stealth Rock are refused.
Result<void> playBatonPass(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t side = c.who;
	if (s.count == kDoubleCount || s.multi) {
		return fail("battle: Baton Pass in a double battle is not measured");
	}
	Bench bench = benchOf(s, side);
	Action a = actionOf(c, side);
	a.hit = std::ranges::any_of(std::span(bench.member).first(bench.count),
	                            [](const Battler &b) { return b.hp != 0; });
	if (!a.hit) {
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (hazardous(s, side)) {
		return fail("battle: Baton Pass onto Stealth Rock or Toxic Spikes is not measured");
	}
	auto picked = passedTo(c, bench);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	const Battler leaving = s.battlers[side];
	c.turn.actions.push_back(a);
	swapIn(s, side, *picked);
	Battler &in = s.battlers[side];
	in.stages = leaving.stages;
	in.condition = leaving.condition & kPassedCondition;
	in.moveEffects = leaving.moveEffects & kPassedMoveEffects;
	pass(s);  // the newcomer's ability pass
	(side == 1 ? c.turn.forcedIn : c.turn.playerForcedIn) = bench.out;
	pass(s);
	return {};
}

// U-turn (battle-moves.md, U-turn): a hit with no chance draw; then, with the user and its target standing
// and a member of the user's side able to fight, the user goes back and the member its trainer picks as
// after a faint comes in, or the member the player chose with the move, with no pass of its own. One that
// knocks its target out with a member to send, and one in a double battle, are refused.
Result<void> playUTurn(Context &c) {
	BattleState &s = c.state;
	if (s.count == kDoubleCount || s.multi) {
		return fail("battle: U-turn in a double battle is not measured");
	}
	Move strike = c.move;
	strike.effect = raw(Effect::PlainDamage);
	Context hit{.state = c.state, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	            .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	            .previous = c.previous};
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	if (auto r = hitOne(hit, target); !r) {
		return r;
	}
	const Bench bench = benchOf(s, c.who);
	const bool able = std::ranges::any_of(std::span(bench.member).first(bench.count),
	                                      [](const Battler &b) { return b.hp != 0; });
	if (!c.turn.actions.back().hit || s.battlers[c.who].hp == 0 || !able) {
		pass(s);
		return {};
	}
	if (s.battlers[target].hp == 0) {
		return fail("battle: U-turn knocking its target out with a member to send is not measured");
	}
	if (hazardous(s, c.who)) {
		return fail("battle: U-turn onto Stealth Rock or Toxic Spikes is not measured");
	}
	auto picked = passedTo(c, bench);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	swapIn(s, c.who, *picked);
	(c.who == 1 ? c.turn.forcedIn : c.turn.playerForcedIn) = bench.out;
	pass(s);
	return {};
}

// Teleport fails in a trainer's battle: no draw, the pass at the end (battle.md, Teleport).
Result<void> playTeleport(Context &c) {
	if (c.state.kind != Kind::Trainer) {
		return fail("battle: Teleport outside a trainer battle is not measured");
	}
	Action a = actionOf(c, c.who);
	a.hit = true;
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// An effect family: its handler, and the target fields it plays.
struct Family {
	Handler handler;
	bool chosen = false, bothFoes = false, allOthers = false, user = false, userSide = false, field = false,
	     varies = false, ally = false, userOrAlly = false, foeSide = false, randomFoe = false;
	// its handler's accuracy draw meets a protection (battle-moves.md, Protect and Detect)
	bool aimed = false;
};

const Family kDamageFamily{.handler = playDamage, .chosen = true, .bothFoes = true, .allOthers = true, .aimed = true};
const Family kChatterFamily{.handler = playChatter, .chosen = true, .aimed = true};
const Family kUproarFamily{.handler = playUproar, .randomFoe = true, .aimed = true};
const Family kRampageFamily{.handler = playRampage, .randomFoe = true, .aimed = true};
const Family kMementoFamily{.handler = playMemento, .chosen = true, .aimed = true};
const Family kMultiHitFamily{.handler = playMultiHit, .chosen = true, .aimed = true};
const Family kBeatUpFamily{.handler = playBeatUp, .chosen = true, .aimed = true};
const Family kFixedFamily{.handler = playFixed, .chosen = true, .aimed = true};
const Family kStatusFamily{.handler = playStatus, .chosen = true, .aimed = true};
const Family kStatFamily{.handler = playStat, .chosen = true, .bothFoes = true, .user = true, .aimed = true};
const Family kBideFamily{.handler = playBide, .user = true};
const Family kLockFamily{.handler = playLock, .chosen = true};
const Family kChantFamily{.handler = playChant, .userSide = true};
const Family kSafeguardFamily{.handler = playSafeguard, .userSide = true};
const Family kTailwindFamily{.handler = playTailwind, .userSide = true};
const Family kWeatherFamily{.handler = playWeather, .field = true};
const Family kStealthRockFamily{.handler = playStealthRock, .foeSide = true};
const Family kToxicSpikesFamily{.handler = playToxicSpikes, .foeSide = true};
const Family kScreenFamily{.handler = playScreen, .userSide = true};
const Family kMorningSunFamily{.handler = playMorningSun, .user = true};
const Family kRefreshFamily{.handler = playRefresh, .user = true};
const Family kAcupressureFamily{.handler = playAcupressure, .userOrAlly = true};
const Family kFeintFamily{.handler = playFeint, .chosen = true, .aimed = true};
const Family kProtectFamily{.handler = playProtect, .user = true};
const Family kRoostFamily{.handler = playRoost, .user = true};
const Family kRestFamily{.handler = playRest, .user = true};
const Family kBounceFamily{.handler = playBounce, .chosen = true, .aimed = true};
const Family kSolarBeamFamily{.handler = playSolarBeam, .chosen = true, .aimed = true};
const Family kLastResortFamily{.handler = playLastResort, .chosen = true, .aimed = true};
const Family kUTurnFamily{.handler = playUTurn, .chosen = true, .aimed = true};
const Family kTauntFamily{.handler = playTaunt, .chosen = true, .aimed = true};
const Family kCurseFamily{.handler = playCurse, .chosen = true};
const Family kSplashFamily{.handler = playSplash, .user = true};
const Family kRageFamily{.handler = playRage, .chosen = true, .aimed = true};
const Family kLeechSeedFamily{.handler = playLeechSeed, .chosen = true, .aimed = true};
const Family kWorrySeedFamily{.handler = playWorrySeed, .chosen = true, .aimed = true};
const Family kRolePlayFamily{.handler = playRolePlay, .chosen = true, .aimed = true};
const Family kHelpingHandFamily{.handler = playHelpingHand, .ally = true};
const Family kEndureFamily{.handler = playProtect, .user = true};
const Family kRolloutFamily{.handler = playRollout, .chosen = true, .aimed = true};
const Family kSelfdestructFamily{.handler = playSelfdestruct, .allOthers = true, .aimed = true};
const Family kMagnitudeFamily{.handler = playMagnitude, .allOthers = true, .aimed = true};
const Family kEncoreFamily{.handler = playEncore, .chosen = true, .aimed = true};
const Family kChargeFamily{.handler = playCharge, .user = true};
const Family kSpiteFamily{.handler = playSpite, .chosen = true, .aimed = true};
const Family kDisableFamily{.handler = playDisable, .chosen = true, .aimed = true};
const Family kSuckerFamily{.handler = playSuckerPunch, .chosen = true, .aimed = true};
const Family kSwaggerFamily{.handler = playSwagger, .chosen = true, .aimed = true};
const Family kRechargeFamily{.handler = playRecharge, .chosen = true, .aimed = true};
const Family kGravityFamily{.handler = playGravity, .field = true};
const Family kMimicFamily{.handler = playMimic, .chosen = true};
const Family kFocusFamily{.handler = playFocus, .user = true};
const Family kTeleportFamily{.handler = playTeleport, .user = true};
const Family kRoarFamily{.handler = playRoar, .chosen = true, .aimed = true};
const Family kBatonFamily{.handler = playBatonPass, .user = true};
const Family kForesightFamily{.handler = playForesight, .chosen = true};
const Family kMeanLookFamily{.handler = playMeanLook, .chosen = true};
const Family kYawnFamily{.handler = playYawn, .chosen = true};
const Family kPsychUpFamily{.handler = playPsychUp, .chosen = true};
const Family kFlingFamily{.handler = playFling, .chosen = true};
const Family kRecycleFamily{.handler = playRecycle, .user = true};
const Family kHazeFamily{.handler = playHaze, .field = true};
const Family kForeseeFamily{.handler = playFutureSight, .chosen = true};
const Family kImprisonFamily{.handler = playImprison, .user = true};
const Family kRiseFamily{.handler = playMagnetRise, .user = true};
const Family kMudSportFamily{.handler = playMark, .field = true};
const Family kFollowFamily{.handler = playFollowMe, .user = true};
const Family kMetronomeFamily{.handler = playMetronome, .varies = true};
const Family kStockpileFamily{.handler = playStockpile, .user = true};
const Family kSpitUpFamily{.handler = playSpitUp, .chosen = true, .aimed = true};
const Family kSwallowFamily{.handler = playSwallow, .user = true};
const Family kCopycatFamily{.handler = playCopycat, .varies = true};
const Family kAssistFamily{.handler = playAssist, .varies = true};
const Family kMirrorMoveFamily{.handler = playMirrorMove, .varies = true};
const Family kAquaRingFamily{.handler = playMark, .user = true};

// The handlers by effect (docs/design/battle-engine.md, Move effects).
const std::array<std::pair<Effect, const Family *>, 168> kFamilies{{
	{Effect::PlainDamage, &kDamageFamily},
	{Effect::PriorityDamage, &kDamageFamily},
	{Effect::NeverMiss, &kDamageFamily},
	{Effect::VitalThrow, &kDamageFamily},
	{Effect::Drain, &kDamageFamily},
	{Effect::Recoil, &kDamageFamily},
	{Effect::RecoilThird, &kDamageFamily},
	{Effect::LowerOwnDefences, &kDamageFamily},
	{Effect::CrashOnMiss, &kDamageFamily},
	{Effect::Pursuit, &kDamageFamily},
	{Effect::ParalysisChance, &kDamageFamily},
	{Effect::ConfusionChance, &kDamageFamily},
	{Effect::PoisonChance, &kDamageFamily},
	{Effect::BurnChance, &kDamageFamily},
	{Effect::FreezeChance, &kDamageFamily},
	{Effect::Flail, &kDamageFamily},
	{Effect::BurnAndThaw, &kDamageFamily},
	{Effect::FlinchChance, &kDamageFamily},
	{Effect::FakeOut, &kDamageFamily},
	{Effect::Stomp, &kDamageFamily},
	{Effect::Twister, &kDamageFamily},
	{Effect::Gust, &kDamageFamily},
	{Effect::IceFang, &kDamageFamily},
	{Effect::FireFang, &kDamageFamily},
	{Effect::ThunderFang, &kDamageFamily},
	{Effect::PoisonFang, &kDamageFamily},
	{Effect::Trap, &kDamageFamily},
	{Effect::Whirlpool, &kDamageFamily},  // battle-moves.md, Whirlpool
	{Effect::WringOut, &kDamageFamily},  // battle-moves.md, Wring Out
	{Effect::SolarBeam, &kSolarBeamFamily},  // battle-moves.md, SolarBeam
	{Effect::LastResort, &kLastResortFamily},  // battle-moves.md, Last Resort
	{Effect::SpAttackFall, &kDamageFamily},  // battle-moves.md, Leaf Storm
	{Effect::LowerAttackChance, &kDamageFamily},
	{Effect::LowerDefenceChance, &kDamageFamily},
	{Effect::LowerSpeedChance, &kDamageFamily},
	{Effect::LowerSpAttackChance, &kDamageFamily},
	{Effect::LowerSpDefenceChance, &kDamageFamily},
	{Effect::LowerAccuracyChance, &kDamageFamily},
	{Effect::MultiHit, &kMultiHitFamily},
	{Effect::BeatUp, &kBeatUpFamily},  // battle-moves.md, Beat Up
	{Effect::DoubleHit, &kMultiHitFamily},
	{Effect::LevelDamage, &kFixedFamily},
	{Effect::SonicBoom, &kFixedFamily},
	{Effect::DragonRage, &kFixedFamily},
	{Effect::Endeavor, &kFixedFamily},
	{Effect::PutToSleep, &kStatusFamily},
	{Effect::Paralyse, &kStatusFamily},
	{Effect::Confuse, &kStatusFamily},
	{Effect::RaiseAttack, &kStatFamily},
	{Effect::RaiseDefence, &kStatFamily},
	{Effect::RaiseSpAttack, &kStatFamily},
	{Effect::RaiseEvasion, &kStatFamily},
	{Effect::LowerAttack, &kStatFamily},
	{Effect::LowerDefence, &kStatFamily},
	{Effect::Tickle, &kStatFamily},
	{Effect::LowerSpeed, &kStatFamily},
	{Effect::LowerAccuracy, &kStatFamily},
	{Effect::LowerEvasion, &kStatFamily},
	{Effect::SharplyRaiseAttack, &kStatFamily},
	{Effect::SharplyRaiseDefence, &kStatFamily},
	{Effect::SharplyRaiseSpeed, &kStatFamily},
	{Effect::SharplyRaiseSpAttack, &kStatFamily},
	{Effect::SharplyRaiseSpDefence, &kStatFamily},
	{Effect::HarshlyLowerAttack, &kStatFamily},
	{Effect::HarshlyLowerDefence, &kStatFamily},
	{Effect::HarshlyLowerSpeed, &kStatFamily},
	{Effect::HarshlyLowerSpDefence, &kStatFamily},
	{Effect::DefenseCurl, &kStatFamily},
	{Effect::CalmMind, &kStatFamily},
	{Effect::DragonDance, &kStatFamily},  // battle-moves.md, Dragon Dance
	{Effect::Captivate, &kStatFamily},
	{Effect::Bide, &kBideFamily},
	{Effect::LockOn, &kLockFamily},
	{Effect::LuckyChant, &kChantFamily},
	{Effect::Safeguard, &kSafeguardFamily},
	{Effect::Tailwind, &kTailwindFamily},
	{Effect::Sandstorm, &kWeatherFamily},
	{Effect::SunnyDay, &kWeatherFamily},
	{Effect::RainDance, &kWeatherFamily},
	{Effect::Hail, &kWeatherFamily},
	{Effect::StealthRock, &kStealthRockFamily},
	{Effect::ToxicSpikes, &kToxicSpikesFamily},  // battle-moves.md, Toxic Spikes
	{Effect::FocusEnergy, &kFocusFamily},
	{Effect::Poison, &kStatusFamily},
	{Effect::Toxic, &kStatusFamily},
	{Effect::WillOWisp, &kStatusFamily},
	{Effect::Foresight, &kForesightFamily},
	{Effect::MeanLook, &kMeanLookFamily},
	{Effect::Yawn, &kYawnFamily},
	{Effect::PsychUp, &kPsychUpFamily},
	{Effect::Fling, &kFlingFamily},
	{Effect::Recycle, &kRecycleFamily},
	{Effect::Haze, &kHazeFamily},
	{Effect::FutureSight, &kForeseeFamily},
	{Effect::GyroBall, &kDamageFamily},
	{Effect::Imprison, &kImprisonFamily},
	{Effect::MagnetRise, &kRiseFamily},
	{Effect::MudSport, &kMudSportFamily},
	{Effect::WaterSport, &kMudSportFamily},
	{Effect::AquaRing, &kAquaRingFamily},
	{Effect::Ingrain, &kAquaRingFamily},
	{Effect::Minimize, &kStatFamily},
	{Effect::WakeUpSlap, &kDamageFamily},
	{Effect::Revenge, &kDamageFamily},
	{Effect::Payback, &kDamageFamily},
	{Effect::BrickBreak, &kDamageFamily},
	{Effect::UTurn, &kUTurnFamily},
	{Effect::Assurance, &kDamageFamily},
	{Effect::Brine, &kDamageFamily},  // battle-moves.md, Brine
	{Effect::BugBite, &kDamageFamily},  // battle-moves.md, Bug Bite and Pluck
	{Effect::KnockOff, &kDamageFamily},  // battle-moves.md, Knock Off
	{Effect::Chatter, &kChatterFamily},
	{Effect::Uproar, &kUproarFamily},  // battle-moves.md, Uproar
	{Effect::Rampage, &kRampageFamily},  // battle-moves.md, Petal Dance
	{Effect::Memento, &kMementoFamily},  // battle-moves.md, Memento
	{Effect::FuryCutter, &kDamageFamily},
	{Effect::Reflect, &kScreenFamily},
	{Effect::MorningSun, &kMorningSunFamily},
	{Effect::Recover, &kMorningSunFamily},
	{Effect::Roost, &kRoostFamily},
	{Effect::Rest, &kRestFamily},  // battle-moves.md, Rest
	{Effect::Bounce, &kBounceFamily},
	{Effect::Dig, &kBounceFamily},  // battle-moves.md, Dig
	{Effect::Refresh, &kRefreshFamily},
	{Effect::Acupressure, &kAcupressureFamily},
	{Effect::Feint, &kFeintFamily},
	{Effect::Protect, &kProtectFamily},
	{Effect::Taunt, &kTauntFamily},
	{Effect::Curse, &kCurseFamily},
	{Effect::Spite, &kSpiteFamily},
	{Effect::Disable, &kDisableFamily},
	{Effect::Splash, &kSplashFamily},
	{Effect::Charge, &kChargeFamily},
	{Effect::Magnitude, &kMagnitudeFamily},
	{Effect::Rage, &kRageFamily},
	{Effect::Rollout, &kRolloutFamily},
	{Effect::Endure, &kEndureFamily},
	{Effect::LeechSeed, &kLeechSeedFamily},
	{Effect::WorrySeed, &kWorrySeedFamily},
	{Effect::RolePlay, &kRolePlayFamily},  // battle-moves.md, Role Play
	{Effect::HelpingHand, &kHelpingHandFamily},
	{Effect::HiddenPower, &kDamageFamily},
	{Effect::Encore, &kEncoreFamily},
	{Effect::Selfdestruct, &kSelfdestructFamily},
	{Effect::SuckerPunch, &kSuckerFamily},
	{Effect::Swagger, &kSwaggerFamily},
	{Effect::Recharge, &kRechargeFamily},
	{Effect::Gravity, &kGravityFamily},
	{Effect::Mimic, &kMimicFamily},
	{Effect::LightScreen, &kScreenFamily},
	{Effect::WeightPower, &kDamageFamily},
	{Effect::FollowMe, &kFollowFamily},
	{Effect::Metronome, &kMetronomeFamily},
	{Effect::Assist, &kAssistFamily},
	{Effect::MirrorMove, &kMirrorMoveFamily},
	{Effect::Copycat, &kCopycatFamily},
	{Effect::Stockpile, &kStockpileFamily},
	{Effect::SpitUp, &kSpitUpFamily},
	{Effect::Swallow, &kSwallowFamily},
	{Effect::Return, &kDamageFamily},
	{Effect::Frustration, &kDamageFamily},
	{Effect::RaiseAllChance, &kDamageFamily},
	{Effect::RaiseAttackChance, &kDamageFamily},
	{Effect::RaiseDefenceChance, &kDamageFamily},
	{Effect::HighCritical, &kDamageFamily},
	{Effect::Earthquake, &kDamageFamily},
	{Effect::Roar, &kRoarFamily},
	{Effect::BatonPass, &kBatonFamily},
}};

const Family *familyOf(const Move &m) {
	if (m.effect == Effect::Teleport) {
		return &kTeleportFamily;
	}
	for (const auto &[e, f] : kFamilies) {
		if (e == m.effect) {
			return f;
		}
	}
	return nullptr;
}

// The move's family plays it. A move a protection stops, of a family whose handler does not test it, is refused
// while another battler is protected (battle-moves.md, Protect and Detect).
Result<void> play(Context &c, const Move &m) {
	const Family *family = familyOf(m);
	bool guarded = false;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		guarded = guarded || (b != c.who && c.turn.shielded[b]);
	}
	if (!family->aimed && (m.flags & kProtectable) != 0 && guarded) {
		return fail(std::format("battle: move of effect {} beside a protected battler is not measured", m.effect));
	}
	// Only a plain hit's miss at a battler in the air or underground is measured (battle-moves.md, Bounce; Dig).
	constexpr std::array kAtFoes{Target::Chosen, Target::Varies, Target::RandomFoe, Target::BothFoes,
	                             Target::AllOthers};
	bool foeAloft = false;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		foeAloft = foeAloft || (b != c.who && hiddenAway(c.state.battlers[b], c.data));
	}
	if (foeAloft && family != &kDamageFamily && family != &kBounceFamily &&
	    std::ranges::contains(kAtFoes, static_cast<Target>(m.target))) {
		return fail(std::format("battle: move of effect {} at a battler in the air or underground is not measured",
		                        m.effect));
	}
	return family->handler(c);
}

// Whether the family plays the move at its target field: a damaging one needs power and a kind that deals damage,
// a multi-hit one a kind that deals damage, a stat move on the user aims at the user and one on a foe at foes.
bool fits(const Family &f, const Move &m) {
	// The family's flag for each target field.
	constexpr std::array<std::pair<Target, bool Family::*>, 11> kAims{{{Target::Chosen, &Family::chosen},
	                                                                  {Target::Varies, &Family::varies},
	                                                                  {Target::RandomFoe, &Family::randomFoe},
	                                                                  {Target::BothFoes, &Family::bothFoes},
	                                                                  {Target::AllOthers, &Family::allOthers},
	                                                                  {Target::User, &Family::user},
	                                                                  {Target::UserSide, &Family::userSide},
	                                                                  {Target::Field, &Family::field},
	                                                                  {Target::FoeSide, &Family::foeSide},
	                                                                  {Target::Ally, &Family::ally},
	                                                                  {Target::UserOrAlly,
	                                                                   &Family::userOrAlly}}};
	const auto aim = std::ranges::find_if(kAims, [&](const auto &a) { return m.target == a.first; });
	if (aim == kAims.end() || !(f.*(aim->second))) {
		return false;
	}
	if (&f == &kDamageFamily) {
		return damaging(m);
	}
	if (&f == &kMultiHitFamily) {
		return m.kind != MoveKind::Status;
	}
	if (&f == &kStatFamily) {
		return statChange(m)->self == (m.target == Target::User);
	}
	return true;
}

// The before-move hooks, in the game's order (battle.md, Freeze; Flinching; Sleep; Confusion; Paralysis): false when
// the battler does not move. A battler that does not move uses no PP.
Result<bool> beforeMove(BattleState &s, std::uint8_t who, std::uint16_t id, const Data &data, Turn &turn) {
	const Move &m = data.moves[id];
	Battler &self = s.battlers[who];
	const bool confused = (self.condition & kConfusionTurns) != 0, biding = (self.condition & kBideTurns) != 0;
	if (confused && self.status != 0) {
		return fail(std::format("battle: battler {} both confused and with a status is not measured", who));
	}
	if (biding && (confused || (self.status & (kSleepTurns | kFreezeBit)) != 0)) {
		return fail(std::format("battle: Bide's turns of battler {} confused, asleep or frozen are not measured", who));
	}
	// The recharge comes after the sleep and freeze checks and before the others, and spends the action with no draw;
	// asleep or frozen the mark would wait for the turn's end (battle-moves.md, Recharge).
	if ((self.condition & kRecharging) != 0) {
		if ((self.status & (kSleepTurns | kFreezeBit)) != 0) {
			return fail(std::format("battle: battler {} recharging while asleep or frozen is not measured", who));
		}
		self.condition &= ~kRecharging;
		turn.recharged[who] = true;
		return false;
	}
	if (staysFrozen(s.rng, self, m)) {  // before a flinch (battle.md, Freeze)
		turn.frozen[who] = true;
		return false;
	}
	if (turn.flinched[who]) {
		// Burn, poison and paralysis play no part before the flinch (battle.md, Flinching).
		if ((self.status & kSleepTurns) != 0 || confused) {
			return fail(std::format("battle: a flinch of battler {} asleep or confused is not measured",
			                        who));
		}
		self.condition &= ~(kBideLock | kBideTurns);  // a flinch ends Bide (battle-moves.md, Bide)
		return false;
	}
	if (sleeps(self)) {
		turn.slept[who] = true;
		return false;
	}
	// Disable's bar, then Taunt's: after a flinch and sleep, before confusion (battle.md: Disable; Taunt).
	if (s.disabled[who] != 0 && s.disabled[who] == id) {
		turn.barred[who] = true;
		return false;
	}
	if (s.taunted[who] != 0 && m.power == 0) {
		turn.barred[who] = true;
		return false;
	}
	auto hurt = hurtsItself(s.rng, self, data.types);
	if (!hurt) {
		return std::unexpected(hurt.error());
	}
	turn.hurtItself[who] = *hurt;
	if (*hurt && self.hp == 0) {
		if (auto r = knockedOut(s, who, data, turn); !r) {
			return std::unexpected(r.error());
		}
		return false;
	}
	if (*hurt || cannotMove(s.rng, self)) {
		turn.fullyParalysed[who] = !*hurt;
		self.condition &= ~(kBideLock | kBideTurns);  // full paralysis ends Bide (battle-moves.md, Bide)
		return false;
	}
	return true;
}

}  // namespace

Result<void> played(std::uint16_t id, const Data &data) {
	auto found = moveOf(data, id);
	if (!found) {
		return std::unexpected(found.error());
	}
	const Move &m = **found;
	const Family *f = familyOf(m);
	if (f == nullptr) {
		return fail(std::format("battle: move {} has effect {}, which no handler plays", id, m.effect));
	}
	if (!fits(*f, m)) {
		return fail(std::format("battle: move {} (effect {}, target field {:#x}) is not played", id, m.effect, m.target));
	}
	return {};
}

Result<void> pursue(BattleState &state, std::uint8_t who, std::uint8_t slot, std::uint8_t target, const Data &data,
                    Turn &turn) {
	Battler &self = state.battlers[who], &foe = state.battlers[target];
	const std::uint16_t id = self.moves[slot];
	// The PP comes off the first slot holding the move, as for any move.
	const auto spent = static_cast<std::size_t>(std::find(self.moves.begin(), self.moves.end(), id) - self.moves.begin());
	if (id >= data.moves.size() || self.pp[spent] == 0) {
		return fail(std::format("battle: Pursuit from slot {} with no move or PP", slot));
	}
	if (self.status != 0 || self.condition != 0 || foe.ability == Ability::Pressure) {
		return fail("battle: Pursuit at a switch from a battler with a status or condition, or at Pressure, is not "
		            "measured");
	}
	self.pp[spent] -= 1;
	Move m = data.moves[id];
	m.power = static_cast<std::uint8_t>(std::min<unsigned>(m.power * kPursuitFactor, UINT8_MAX));
	const std::array<std::uint8_t, 4> order{0, 1, 2, 3};
	Context c{.state = state, .who = who, .choice = {.slot = slot, .target = target}, .move = m, .data = data,
	          .speedOrder = order, .turn = turn, .biding = false, .id = id};
	if (unhurt(m, foe, data.types)) {
		return untouchable(c, target);
	}
	Action a = actionOf(c, target);
	a.hit = true;
	if (state.criticals) {
		auto critical = criticalHit(state, who, target, m);
		if (!critical) {
			return std::unexpected(critical.error());
		}
		a.critical = *critical;
	}
	const std::uint8_t random = randomFactor(state);
	auto d = damage(self, braced(state, target), m, data.types, a.critical, random, false,
	                screenedAt(state, target, m), weatherAt(state));
	if (!d) {
		return std::unexpected(d.error());
	}
	a.damage = taken(c, target, *d);
	if (a.damage == foe.hp) {
		return fail("battle: a knock-out by Pursuit at a switch is not measured");
	}
	strike(c, target, a.damage);
	pass(state);
	turn.actions.push_back(a);
	return {};
}

std::uint16_t heldHeal(BattleState &state, std::uint8_t who, const Data &data) {
	Battler &b = state.battlers[who];
	if (b.hp == 0 || b.item == 0 || b.item >= data.holds.size() || b.hp > b.maxHp / kBerryShare) {
		return 0;
	}
	const auto [effect, parameter] = data.holds[b.item];
	std::uint32_t heal = 0;
	switch (static_cast<HoldEffect>(effect)) {
	case HoldEffect::HealFlat:
		heal = parameter;
		break;
	case HoldEffect::HealShare:
		heal = std::max<std::uint32_t>(std::uint32_t{b.maxHp} * parameter / kHealPercent, 1);
		break;
	default:
		return 0;
	}
	const auto gained = static_cast<std::uint16_t>(std::min<std::uint32_t>(heal, b.maxHp - b.hp));
	b.hp = static_cast<std::uint16_t>(b.hp + gained);
	state.usedItem[who] = b.item;
	b.item = 0;
	return gained;
}

// Levitate's hold against Ground moves is played in a single battle, as a type that cannot be touched
// (battle.md, A type it cannot touch); in a double battle, or against Mold Breaker, a Ground move that can
// reach a battler with it is refused (battle-moves.md, Earthquake).
Result<void> levitating(const BattleState &state, std::uint8_t who, const Move &m) {
	if (m.type != Type::Ground || m.kind == MoveKind::Status ||
	    (state.count < kDoubleCount && state.battlers[who].ability != Ability::MoldBreaker)) {
		return {};
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (b != who && standing(state, b) && state.battlers[b].ability == Ability::Levitate) {
			return fail("battle: a Ground move beside Levitate is not measured");
		}
	}
	return {};
}
// The bit of a move's flags that lets Mirror Move copy it (battle-moves.md, Mirror Move).
constexpr std::uint8_t kMirrorFlag = 0x10;

// After a move with the mirror flag: each battler it was aimed at, hit or missed, keeps it as the last move at it
// (battle-moves.md, Mirror Move).
void noteMirrored(BattleState &state, const Turn &turn, std::size_t from, const Data &data) {
	for (std::size_t i = from; i < turn.actions.size(); ++i) {
		const Action &a = turn.actions[i];
		const bool mirrorable = a.move < data.moves.size() && (data.moves[a.move].flags & kMirrorFlag) != 0;
		if (mirrorable && a.target < state.count && a.target != a.battler) {
			state.mirrored[a.target] = a.move;
		}
	}
}


// What Gravity changes that the engine does not play is refused: a barred move used, and a Ground move beside a
// battler that is Flying or has Levitate, which Gravity brings down (battle-moves.md, Gravity).
Result<void> underGravity(const BattleState &state, std::uint8_t who, std::uint16_t id, const Move &m) {
	if (state.gravity == 0) {
		return {};
	}
	if (std::ranges::contains(kGrounded, id)) {
		return fail(std::format("battle: move {} under Gravity is not measured", id));
	}
	const auto aloft = [&](std::uint8_t b) {
		const Battler &x = state.battlers[b];
		return standing(state, b) && (std::ranges::contains(x.types, raw(Type::Flying)) || x.ability == Ability::Levitate);
	};
	bool any = false;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		any = any || (b != who && aloft(b));
	}
	if (m.type == Type::Ground && m.kind != MoveKind::Status && any) {
		return fail("battle: a Ground move beside a Flying or Levitate battler under Gravity is not measured");
	}
	return {};
}

// Struggle (battle-moves.md, Struggle): a hit with no accuracy draw and no type, so no type factor and no
// same-type bonus; then its user loses a quarter of its maximum HP, at least 1, which may knock it out after
// the target.
Result<void> playStruggle(Context &c) {
	Move hit = c.move;
	hit.type = raw(Type::Typeless);
	hit.effect = raw(Effect::NeverMiss);
	Context struck{.state = c.state, .who = c.who, .choice = c.choice, .move = hit, .data = c.data,
	               .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	               .previous = c.previous};
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (auto r = hitOne(struck, target); !r) {
		return r;
	}
	Action &a = c.turn.actions.back();
	if (a.hit) {
		Battler &self = c.state.battlers[c.who];
		a.recoiled = std::min(std::max<std::uint16_t>(1, self.maxHp / kStruggleShare), self.hp);
		self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
		if (auto r = knockedOut(c.state, c.who, c.data, c.turn); !r) {
			return r;
		}
	}
	pass(c.state);
	return {};
}

Result<void> act(BattleState &state, std::uint8_t who, Choice choice, const Data &data,
                 const std::array<std::uint8_t, 4> &speedOrder, Turn &turn) {
	Battler &self = state.battlers[who];
	const bool struggling = choice.slot == kStruggleSlot;
	if (struggling && (state.encored[who] != 0 || state.count != 2)) {
		return fail("battle: Struggle under Encore or in a double battle is not measured");
	}
	if (state.encored[who] != 0) {
		choice.slot = state.encoreSlot[who];  // Encore, even one that landed this turn, holds the slot (battle.md)
	}
	const std::uint16_t id = moveIn(self, choice.slot);
	if (auto p = struggling ? moveOf(data, id).transform([](const Move *) {}) : played(id, data); !p) {
		return p;
	}
	if (imprisoned(state, who, id)) {
		return fail(std::format("battle: battler {}'s move {}, blocked by Imprison after it was chosen, is not measured",
		                        who, id));
	}
	const Move &m = data.moves[id];
	if (auto l = levitating(state, who, m); !l) {
		return l;
	}
	if (auto g = underGravity(state, who, id, m); !g) {
		return g;
	}
	auto moves = beforeMove(state, who, id, data, turn);
	if (!moves) {
		return std::unexpected(moves.error());
	}
	const bool rolling = (m.effect == Effect::Rollout && (self.condition & kRollLock) != 0) ||
	                     (m.effect == Effect::Uproar && (self.condition & kUproarTurns) != 0) ||
	                     (m.effect == Effect::Rampage && (self.condition & kRampageTurns) != 0);
	// Kept from moving, Petal Dance's lock ends at the turn's end (`rampageStep`).
	if (!*moves && rolling && m.effect != Effect::Rampage) {
		return fail(std::format("battle: battler {} kept from moving in Rollout's chain is not measured", who));
	}
	if (!*moves && hiddenAway(self, data)) {
		return fail(std::format("battle: battler {} kept from coming back from Bounce or Dig is not measured", who));
	}
	if (!*moves) {
		state.used[who] = 0;  // no move ran: the last move is cleared (battle-moves.md, Spite)
		state.furyCuts[who] = 0;  // and Fury Cutter's count (battle-moves.md, Fury Cutter)
		pass(state);  // the move's end still passes
		return {};
	}
	// An encored battler aims at a foe drawn as it moves (battle-moves.md, Encore).
	if (state.encored[who] != 0 && m.target == Target::Chosen) {
		choice.target = pickFoe(state, who);
	}
	// The PP comes off the first slot holding the move (battle-doubles.md, Double battles).
	const auto spent = static_cast<std::size_t>(std::find(self.moves.begin(), self.moves.end(), id) - self.moves.begin());
	// No PP on Bide's later turns or in Rollout's chain (battle-moves.md, Bide; Rollout).
	const bool biding = m.effect == Effect::Bide && (self.condition & kBideTurns) != 0;
	// No PP as Bounce comes down or Dig comes up (battle-moves.md, Bounce; Dig).
	const bool comingBack = (m.effect == Effect::Bounce || m.effect == Effect::Dig) && hiddenAway(self, data);
	const bool landing = comingBack || (m.effect == Effect::SolarBeam && (self.condition & kChargeLock) != 0);
	if (!biding && !rolling && !struggling && !landing) {  // Struggle spends no PP (battle-moves.md, Struggle)
		if (self.pp[spent] == 0) {
			return fail(std::format("battle: move {} chosen from slot {} while slot {} holds it without PP is not "
			                        "measured", id, choice.slot, spent));
		}
		self.pp[spent] -= 1;
	}
	noteUsed(state.usedMoves[who], id, m);
	const std::uint16_t previous = state.used[who];
	state.used[who] = id;
	const Move used = sported(charged(hidden(m, self), self), sportsOn(std::span(state.battlers).first(state.count)));
	Context c{.state = state, .who = who, .choice = choice, .move = used, .data = data, .speedOrder = speedOrder,
	          .turn = turn, .biding = biding, .id = id,
	          .previous = previous};
	const std::size_t before = turn.actions.size();
	auto r = struggling ? playStruggle(c) : play(c, m);
	noteMirrored(state, turn, before, data);
	state.battleLast = id;  // after the move: Copycat reads the one before it (battle-moves.md, Copycat)
	// Fury Cutter's count: one more after a hit, 0 after a miss; another move leaves it (battle-moves.md,
	// Fury Cutter).
	if (m.effect == Effect::FuryCutter) {
		const bool cut =
			std::ranges::any_of(turn.actions, [&](const Action &a) { return a.battler == who && a.hit; });
		const int cuts = cut ? std::min(state.furyCuts[who] + 1, int{kFuryMost}) : 0;
		state.furyCuts[who] = static_cast<std::uint8_t>(cuts);
	}
	return r;
}

// Future Sight at a turn's end (battle-moves.md, Future Sight): each slot's countdown falls, and at 0 the
// move lands on whoever stands there: one accuracy draw for the stored user, then the stored damage, with no
// type factor.
Result<void> foreseenLanding(BattleState &s, const Data &data, Turn &turn) {
	std::uint8_t landed = 0;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if (s.foreseen[b] == 0) {
			continue;
		}
		Battler &foe = s.battlers[b];
		const std::uint8_t by = s.foreseenBy[b];
		if (foe.hp == 0 || s.battlers[by].hp == 0) {
			return fail("battle: Future Sight due on a slot, or from a user, that is down is not measured");
		}
		if (--s.foreseen[b] != 0) {
			continue;
		}
		if (++landed > 1) {
			return fail("battle: two Future Sights landing at one turn's end are not measured");
		}
		s.foreseeing[b % 2] = false;
		if (turn.shielded[b]) {
			return fail("battle: Future Sight landing on a protected battler is not measured");
		}
		auto m = moveOf(data, s.foreseenMove[b]);
		if (!m) {
			return std::unexpected(m.error());
		}
		const std::uint32_t factor = typeScore((*m)->type, foe.types, data.types, kNeutralScore);
		if (factor == 0 || factor > kNeutralScore) {
			return fail("battle: Future Sight landing on a type immune to it or weak to it is not measured");
		}
		Action a{.battler = by, .slot = 0, .target = b, .move = s.foreseenMove[b]};
		auto hit = hits(s.battlers[by], foe, **m, static_cast<std::uint16_t>(s.rng.next()), s.gravity != 0,
		                veiled(s, by, b));
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
		if (a.hit) {
			if (s.foreseenDamage[b] >= foe.hp) {
				return fail("battle: a knock-out by Future Sight is not measured");
			}
			a.damage = s.foreseenDamage[b];
			foe.hp = static_cast<std::uint16_t>(foe.hp - a.damage);
		}
		turn.actions.push_back(a);
	}
	return {};
}

}  // namespace pt::sim::battle
