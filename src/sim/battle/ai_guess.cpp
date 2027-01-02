// Trainer AI: the ability guess of flag 0 (battle.md, The AI's ability guess).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <vector>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// One of flag 0's loads of the target's ability, and the abilities its script tests next (battle.md, The AI's
// ability guess).
struct AbilityLoad {
	std::array<Ability, 7> tested{};
	std::size_t count = 0;
	bool scored = true;  // an ability tested ends flag 0 at -10; false: what it does is not measured
};
constexpr AbilityLoad kAbsorbLoad{{Ability::VoltAbsorb, Ability::MotorDrive, Ability::WaterAbsorb, Ability::FlashFire,
                                   Ability::WonderGuard, Ability::Levitate},
                                  6};
constexpr AbilityLoad kSoundLoad{{Ability::Soundproof}, 1};
constexpr AbilityLoad kCutterLoad{{Ability::HyperCutter}, 1};
constexpr AbilityLoad kClearBodyLoad{{Ability::ClearBody, Ability::WhiteSmoke}, 2};
constexpr AbilityLoad kPoisonLoad{{Ability::Immunity, Ability::MagicGuard, Ability::PoisonHeal, Ability::LeafGuard}, 4};
constexpr AbilityLoad kRainLoad{{Ability::Hydration}, 1, false};
constexpr AbilityLoad kIceBodyLoad{{Ability::IceBody}, 1, false};
constexpr AbilityLoad kWispLoad{{Ability::WaterVeil, Ability::MagicGuard}, 2};
constexpr AbilityLoad kCurseLoad{{Ability::MagicGuard}, 1};
constexpr AbilityLoad kNoGuardLoad{{Ability::NoGuard}, 1};
constexpr AbilityLoad kWonderGuardLoad{{Ability::WonderGuard}, 1};
constexpr AbilityLoad kDampLoad{{Ability::Damp}, 1};  // Self-Destruct's (battle-moves.md, Self-Destruct)
// Worry Seed's (battle-moves-2.md, Worry Seed).
constexpr AbilityLoad kWorryLoad{
	{Ability::Truant, Ability::Insomnia, Ability::VitalSpirit, Ability::Multitype}, 4};
// Gastro Acid's, and Psycho Shift's by the status it would give (battle-moves-4.md, Gastro Acid; Psycho Shift).
constexpr AbilityLoad kAcidLoad{
	{Ability::Stench, Ability::RunAway, Ability::Pickup, Ability::Truant, Ability::SlowStart, Ability::HoneyGather, Ability::Multitype}, 7};
constexpr AbilityLoad kShiftPoisonLoad{{Ability::Immunity, Ability::PoisonHeal, Ability::MagicGuard}, 3};
constexpr AbilityLoad kShiftBurnLoad{{Ability::MagicGuard, Ability::WaterVeil}, 2};
constexpr AbilityLoad kShiftParalysisLoad{{Ability::Limber}, 1};
const AbilityLoad *shiftLoad(const Scoring &c) {
	if (shiftWasted(c)) {
		return nullptr;
	}
	const std::uint32_t own = c.self.status;
	return (own & (kPoisoned | kBadlyPoisoned)) != 0 ? &kShiftPoisonLoad : (own & kBurned) != 0 ? &kShiftBurnLoad : (own & kParalysed) != 0 ? &kShiftParalysisLoad : nullptr;
}
// Magnitude's: a Mold Breaker test on the load before, then Levitate's load (battle-moves.md, Magnitude).
constexpr AbilityLoad kMagnitudeLoad{{Ability::MoldBreaker, Ability::Levitate}, 2, false};
// Sleep's, paralysis's, Thunder Wave's second and Accuracy down's first (battle.md, The AI's ability guess).
constexpr AbilityLoad kSleepLoad{{Ability::Insomnia, Ability::VitalSpirit}, 2};
constexpr AbilityLoad kLimberLoad{{Ability::Limber, Ability::MagicGuard}, 2};
constexpr AbilityLoad kVoltLoad{{Ability::MotorDrive, Ability::VoltAbsorb}, 2};
constexpr AbilityLoad kKeenEyeLoad{{Ability::KeenEye, Ability::NoGuard}, 2};
constexpr AbilityLoad kOwnTempoLoad{{Ability::OwnTempo}, 1};  // the confusing moves' (battle-moves.md, Swagger)
constexpr AbilityLoad kLoveLoad{{Ability::Oblivious}, 1};  // Attract's
constexpr AbilityLoad kCharmLoad{{Ability::Oblivious, Ability::ClearBody, Ability::WhiteSmoke}, 3};  // Captivate's
constexpr AbilityLoad kStickyLoad{{Ability::StickyHold}, 1};    // Knock Off's and Trick's
constexpr AbilityLoad kCupsLoad{{Ability::SuctionCups}, 1};     // Roar's
constexpr std::uint16_t kThunderWave = 86;  // the one paralysis move with a second load
// The stat drops whose guess is Clear Body's load past the stage test, and the stat each lowers.
constexpr std::array<std::pair<Effect, std::size_t>, 4> kClearBodyDrops{{{Effect::LowerDefence, Defence},
                                                                         {Effect::HarshlyLowerDefence, Defence},
                                                                         {Effect::HarshlyLowerSpeed, Speed},
                                                                         {Effect::HarshlyLowerSpDefence, SpDefence}}};
// The effects whose own part loads an ability at a place that is not measured.
constexpr std::array kGuessRefused{Effect::OneHitKnockOut, Effect::LockOn};
// Those whose own part is Wonder Guard's test, past the immune one.
constexpr std::array kWonderGuardPart{Effect::Bide, Effect::SuperFang, Effect::Present, Effect::Punishment, Effect::Psywave,
                                      Effect::WeightPower, Effect::Return, Effect::Frustration, Effect::LevelDamage, Effect::Superpower,
                                      Effect::GyroBall, Effect::Recharge, Effect::Flail, Effect::Endeavor,
                                      Effect::HiddenPower, Effect::Counter, Effect::MirrorCoat, Effect::MetalBurst};

// Whether the draws of flag 0's loads are known for a move of `effect`. Past the common two loads, most effects have no
// part that loads (battle.md, The AI's ability guess).
bool abilityGuessWalked(std::uint16_t effect) {
	return !std::ranges::contains(kGuessRefused, static_cast<Effect>(effect));
}

// Flag 0 estimates all four moves twice for each damaging move, before the ability loads and again before the sound
// load; each time a Psywave among them draws, as in the battle (battle-moves-2.md, Psywave's estimate).
void drawEstimates(Scoring &c, const Move &m) {
	if (!aiDamaging(m) || unestimated(m)) {
		return;
	}
	for (std::size_t s = 0; s < c.moves.size(); ++s) {
		if (c.moves[s] != nullptr && c.moves[s]->effect == Effect::Psywave) {
			const std::uint32_t tenths = c.rng.next() % kPsywaveSpan + kPsywaveLeast;
			c.estimated[s] = static_cast<std::uint16_t>(c.self.level * tenths / kPsywaveShare);
		}
	}
}

// Whether the AI has two abilities to guess from: its target's species has two and none has been shown (battle.md, The
// AI's memory of an ability).
bool twoAbilities(const Scoring &c) {
	if (c.targetShown != 0) {
		return false;
	}
	const auto &pair = c.data.species[c.target.species].abilities;
	return pair[0] != 0 && pair[1] != 0;
}

// The ability the AI takes its target to have where it draws nothing: the one shown, one it always knows, else its
// species' one, not the battler's own (battle.md, Soundproof).
Ability undrawnAbility(const Scoring &c) {
	const auto own = static_cast<Ability>(c.target.ability);
	if (c.targetShown != 0) {
		return static_cast<Ability>(c.targetShown);
	}
	const auto &pair = c.data.species[c.target.species].abilities;
	const std::uint16_t one = pair[0] != 0 ? pair[0] : pair[1];
	return std::ranges::contains(kAlwaysKnown, own) || one == 0 ? own : static_cast<Ability>(one);
}

namespace {

// One load: the ability the AI takes the target to have. Of two an odd draw gives the first; one shown takes no draw.
Ability loaded(Scoring &c) {
	const auto &pair = c.data.species[c.target.species].abilities;
	if (!twoAbilities(c) || std::ranges::contains(kAlwaysKnown, static_cast<Ability>(c.target.ability))) {
		return undrawnAbility(c);
	}
	return static_cast<Ability>((c.rng.next() & 1) != 0 ? pair[0] : pair[1]);
}

// The first load's test: an ability that takes the move, or Wonder Guard at one that is not super effective.
bool absorbs(const Scoring &c, Ability a, const Move &m) {
	switch (a) {
	case Ability::VoltAbsorb:
	case Ability::MotorDrive:
		return m.type == Type::Electric;
	case Ability::WaterAbsorb:
		return m.type == Type::Water;
	case Ability::FlashFire:
		return m.type == Type::Fire;
	case Ability::Levitate:
		return m.type == Type::Ground;
	case Ability::WonderGuard:
		return !superEffective(m, c.target, c.data.types);
	default:
		return false;
	}
}

// The loads of the move's own part, after the sound one, and none past a test of the part that ends it before.
std::vector<const AbilityLoad *> partLoads(const Scoring &c, std::size_t s, const Move &m) {
	const Battler &target = c.target;
	const auto e = static_cast<Effect>(m.effect);
	const bool breaker = c.self.ability == raw(Ability::MoldBreaker);
	const auto falls = [&](Stage stage) { return target.stages[stage] != kMinStage; };
	const bool poisonProof = std::ranges::any_of(target.types, [](std::uint8_t t) {
		return t == raw(Type::Poison) || t == raw(Type::Steel);
	});
	std::vector<const AbilityLoad *> loads;
	// Charm's harsh drop loads as Attack down does (the explainer's forest read-ahead, block 0x341).
	if ((m.effect == Effect::LowerAttack || m.effect == Effect::HarshlyLowerAttack) &&
	    falls(Attack)) {
		loads.push_back(&kCutterLoad);
		loads.push_back(&kClearBodyLoad);
	} else if (m.effect == Effect::LowerSpeed) {
		// Past the lowest-stage and Speed Boost tests, which read no draw (battle.md, The AI's ability guess).
		const auto &pair = c.data.species[target.species].abilities;
		if (falls(Speed) && !std::ranges::contains(pair, raw(Ability::SpeedBoost))) {
			loads.push_back(&kClearBodyLoad);
		}
	} else if (const auto drop = std::ranges::find(kClearBodyDrops, static_cast<Effect>(m.effect),
	                                               &std::pair<Effect, std::size_t>::first);
	           drop != kClearBodyDrops.end()) {
		if (target.stages[drop->second] != kMinStage) {
			loads.push_back(&kClearBodyLoad);
		}
	} else if (m.effect == Effect::LowerAccuracy || m.effect == Effect::LowerEvasion) {
		const std::size_t stat = m.effect == Effect::LowerAccuracy ? Accuracy : Evasion;
		if (target.stages[stat] != kMinStage && c.self.ability != raw(Ability::NoGuard)) {
			loads.push_back(m.effect == Effect::LowerAccuracy ? &kKeenEyeLoad : &kNoGuardLoad);
			loads.push_back(&kClearBodyLoad);
		}
	} else if (m.effect == Effect::Confuse || m.effect == Effect::Swagger) {
		// Past the already-confused test, which reads no draw.
		if ((target.condition & kConfusionTurns) == 0) {
			loads.push_back(&kOwnTempoLoad);
		}
	} else if (m.effect == Effect::PutToSleep || m.effect == Effect::Yawn) {
		if (target.status == 0 && !c.targetGuarded) {
			loads.push_back(&kSleepLoad);
		}
	} else if (m.effect == Effect::Paralyse) {
		if (!untouched(m, target, c.data.types)) {
			loads.push_back(&kLimberLoad);
			if (c.self.moves[s] == kThunderWave && !breaker) {
				loads.push_back(&kVoltLoad);
			}
		}
	} else if ((m.effect == Effect::Poison || m.effect == Effect::Toxic) && !poisonProof) {
		loads.push_back(&kPoisonLoad);
		loads.push_back(&kRainLoad);
	} else if (m.effect == Effect::Attract) {
		if ((target.condition & kInfatuation) == 0) {
			loads.push_back(&kLoveLoad);
		}
	} else if (m.effect == Effect::Captivate) {
		if (!breaker) {
			loads.push_back(&kCharmLoad);
		}
	} else if (m.effect == Effect::WillOWisp) {
		loads.push_back(&kWispLoad);
	} else if (m.effect == Effect::SunnyDay || (m.effect == Effect::RainDance && !rainAbility(c.self))) {
		if (c.self.ability != Ability::FlowerGift) {  // it skips to the sun test (battle-moves-2.md, Flower Gift)
			loads.push_back(&kRainLoad);
		}
	} else if (m.effect == Effect::Hail) {
		// Only past the test for hail already up (battle-moves.md, Rain Dance and Hail).
		if (c.weather != Weather::Hail) {
			loads.push_back(&kIceBodyLoad);
		}
	} else if (m.effect == Effect::Curse) {
		// A Ghost's Curse loads the target's again unless it is already cursed (battle-moves.md, Curse).
		if (ghostly(c.self) && (target.condition & kCursed) == 0) {
			loads.push_back(&kCurseLoad);
		}
	} else if (m.effect == Effect::LeechSeed) {
		// Only past the seeded and Grass tests (battle-moves.md, Leech Seed).
		if (!seedless(target)) {
			loads.push_back(&kCurseLoad);
		}
	} else if (std::ranges::contains(kWonderGuardPart, e)) {
		// Sonic Boom's block and the like, past the immune test (battle.md, The AI's ability guess).
		if (!untouched(m, target, c.data.types)) {
			loads.push_back(&kWonderGuardLoad);
		}
	} else if (m.effect == Effect::KnockOff || m.effect == Effect::Trick) {
		loads.push_back(&kStickyLoad);
	} else if (m.effect == Effect::Roar) {
		if (c.targetReserves != 0 && !breaker) {
			loads.push_back(&kCupsLoad);
		}
	} else if (m.effect == Effect::Minimize || m.effect == Effect::RaiseEvasion) {
		loads.push_back(&kNoGuardLoad);
	} else if (m.effect == Effect::Selfdestruct) {
		if (!breaker) {
			loads.push_back(&kDampLoad);
		}
	} else if (m.effect == Effect::WorrySeed) {
		loads.push_back(&kWorryLoad);
	} else if (m.effect == Effect::GastroAcid) {
		if ((c.target.moveEffects & kAbilityOut) == 0) {
			loads.push_back(&kAcidLoad);
		}
	} else if (m.effect == Effect::PsychoShift) {
		if (const auto *load = shiftLoad(c); load != nullptr) {
			loads.push_back(load);
		}
	} else if (m.effect == Effect::Tickle || m.effect == Effect::Memento) {
		// Clear Body's load, unless the user has Mold Breaker (battle-moves.md, Tickle; Memento).
		if (!breaker) {
			loads.push_back(&kClearBodyLoad);
		}
	} else if (m.effect == Effect::Magnitude) {
		loads.push_back(&kMagnitudeLoad);
		loads.push_back(&kWonderGuardLoad);
	}
	return loads;
}

}  // namespace

Result<bool> guessAbilities(Scoring &c, std::size_t s, const Move &m) {
	if (c.target.species >= c.data.species.size()) {
		return fail(std::format("battle: no species {}", c.target.species));
	}
	const auto end = [&](int change) {
		c.score[s] += change;
		return true;
	};
	const bool breaker = c.self.ability == raw(Ability::MoldBreaker);
	const bool reached = !untouched(m, grounded(c.target, m, c.gravity), c.data.types);
	// Natural Gift's and the one-hit knock-outs' own blocks read the chart (battle-moves.md, Natural Gift; Horn Drill).
	const bool ownChart = m.effect == Effect::NaturalGift || m.effect == Effect::OneHitKnockOut;
	const bool lifted = m.type == Type::Ground && c.target.ability == Ability::Levitate && !breaker && !c.gravity;
	if (aiDamaging(m) && (!reached || lifted) && !ownChart) {
		return end(score::kUseless);
	}
	if (twoAbilities(c) && !abilityGuessWalked(m.effect)) {
		return fail(std::format("battle: the trainer AI's ability guess with a move of effect {} is not measured",
		                        static_cast<int>(m.effect)));
	}
	if (aiDamaging(m) && c.estimated[s] != 0 && !breaker && absorbs(c, loaded(c), m)) {
		return end(score::kAbsorbed);
	}
	if (reached) {
		drawEstimates(c, m);
	}
	if (loaded(c) == Ability::Soundproof && !breaker &&
	    std::ranges::contains(kAiSoundMoves, static_cast<MoveId>(c.self.moves[s]))) {
		return end(score::kUseless);
	}
	if (!reached && m.effect == Effect::Paralyse) {
		return end(score::kUseless);
	}
	for (const AbilityLoad *load : partLoads(c, s, m)) {
		const Ability a = loaded(c);
		if (!std::ranges::contains(std::span(load->tested).first(load->count), a)) {
			continue;
		}
		if (!load->scored) {
			return fail(std::format("battle: the trainer AI's move of effect {} at ability {} is not measured",
			                        static_cast<int>(m.effect), static_cast<int>(raw(a))));
		}
		if (load == &kWonderGuardLoad && (breaker || superEffective(m, c.target, c.data.types))) {
			continue;
		}
		return end(score::kUseless);
	}
	return false;
}

}  // namespace pt::sim::battle
