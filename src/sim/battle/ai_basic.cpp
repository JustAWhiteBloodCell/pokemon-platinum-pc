// Trainer AI: flag 0, the basic scoring: moves that cannot work and the ability guess (battle.md, Flag 0;
// The AI's ability guess).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>

namespace pt::sim::battle {
// Flag 0's Acupressure limit with Simple: past +2 (battle-moves.md, Acupressure).
constexpr std::uint8_t kSimpleLimit = kNeutralStage + 3;

// Haze changes nothing when none of the user's stages is below neutral and none of the target's above it (battle.md,
// Haze).
// The stages flag 0's Psych Up test reads, and those flag 2's reads (battle-moves.md, Psych Up).
constexpr std::uint32_t kDrumHealthy = 51;                       // Belly Drum's HP percent
constexpr std::uint8_t kSimpleDrumTop = kNeutralStage + 3;         // its stage at -10 with Simple
constexpr std::array kPsychStages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion};

// Whether the target is ahead of the AI's battler in either of two stages (battle-moves.md, Power Swap and Guard
// Swap).
bool swapGains(const Scoring &c, std::array<Stage, 2> stages) {
	return std::ranges::any_of(stages, [&](Stage k) { return c.target.stages[k] > c.self.stages[k]; });
}

// Healing Wish (battle-moves-4.md, Healing Wish): -20, and -10 more with nobody it would heal: no member to come in, or none of
// them with a status and no other member below its whole HP, a fallen one among these.
constexpr int kWishChange = -20;
int wishChange(const Scoring &c) {
	const bool heals = !c.selfBench.empty() && (c.selfFallen || std::ranges::any_of(c.selfBench, [](const Battler &b) {
		return b.status != 0 || b.hp != b.maxHp;
	}));
	return kWishChange + (heals ? 0 : score::kUseless);
}

constexpr std::uint32_t kSubstituteLowHp = 25;
const auto kUselessWhen = std::to_array<Useless>({
	// Substitute with one up, or too little HP for it (battle-moves-3.md, Substitute).
	{Effect::Substitute, [](const Scoring &c, const Move &) { return (c.self.condition & kSubstitute) != 0; }, score::kEncored},
	{Effect::Substitute, [](const Scoring &c, const Move &) { return hpPercent(c.self) <= kSubstituteLowHp; }},
	// Endeavor at a type it cannot touch (battle-moves.md, Endeavor); Hidden Power again (battle-moves.md,
	// Hidden Power).
	{Effect::Endeavor, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::HiddenPower, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::SuperFang, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Present, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Encore, [](const Scoring &c, const Move &) { return c.targetEncored; }, score::kEncored},
	{Effect::Disable, [](const Scoring &c, const Move &) { return c.targetDisabled; }, score::kDisabled},
	// Helping Hand with no partner standing (battle-moves.md, Helping Hand; `guess`).
	{Effect::HelpingHand, [](const Scoring &c, const Move &) { return c.partner == nullptr; }},
	// Worry Seed at an ability it cannot change or that already keeps sleep off, or at a sleeping target not seen
	// using a move to use asleep (battle-moves-2.md, Worry Seed).
	{Effect::WorrySeed, [](const Scoring &c, const Move &) {
		 const bool sleepMove = std::ranges::any_of(c.targetSeen, [](std::uint16_t m) {
			 return m == raw(MoveId::SleepTalk) || m == raw(MoveId::Snore);
		 });
		 return (c.target.status & kSleepBits) != 0 && !sleepMove;
	 }},
	// Stockpile at a count of 3; Spit Up and Swallow at 0, Swallow also at a type it cannot touch and, as
	// Recover's block, at full HP (battle-moves.md, Stockpile, Spit Up and Swallow). Spit Up's untouched
	// target is the damage test's.
	{Effect::Stockpile, [](const Scoring &c, const Move &) { return c.stockpile == kStockpileMost; }},
	{Effect::SpitUp, [](const Scoring &c, const Move &m) {
		 return c.stockpile == 0 && !untouched(m, c.target, c.data.types);
	 }},
	{Effect::Swallow, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Swallow, [](const Scoring &c, const Move &) { return c.stockpile == 0; }},
	{Effect::Swallow, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; }, score::kFullHp},
	// Copycat before any move, when the AI moves first (battle-moves.md, Copycat).
	// Dream Eater at a target awake (battle-moves-2.md, Dream Eater).
	{Effect::DreamEater, [](const Scoring &c, const Move &) { return (c.target.status & kSleepBits) == 0; }},
	{Effect::Copycat,
	 [](const Scoring &c, const Move &) {
		 return c.nothingUsed && aiSpeed(c.self, c.winds[0]) > aiSpeed(c.target, c.winds[1]);
	 }},
	// Self-Destruct: at a type it cannot touch; by the AI's last member against a side with more, or with none
	// (battle-moves.md, Self-Destruct).
	{Effect::Selfdestruct, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Selfdestruct, [](const Scoring &c, const Move &) { return c.selfReserves == 0 && c.targetReserves != 0; }},
	{Effect::Selfdestruct, [](const Scoring &c, const Move &) { return c.selfReserves == 0; }, score::kLastBlast},
	// Memento (battle-moves.md, Memento): at a Clear Body or White Smoke target unless the AI's has Mold
	// Breaker; at a target's Attack at the limit; -8 at its Special Attack there; with no member to come in.
	{Effect::Memento, [](const Scoring &c, const Move &) {
		 const auto a = static_cast<Ability>(c.target.ability);
		 return c.self.ability != raw(Ability::MoldBreaker) &&
		        (a == Ability::ClearBody || a == Ability::WhiteSmoke);
	 }},
	{Effect::Memento, [](const Scoring &c, const Move &) { return c.target.stages[Attack] == kMinStage; }},
	{Effect::Memento, [](const Scoring &c, const Move &) { return c.target.stages[SpAttack] == kMinStage; },
	 score::kMementoSpAttack},
	{Effect::Memento, [](const Scoring &c, const Move &) { return c.selfReserves == 0; }},
	// Last Resort that would fail (battle-moves.md, Last Resort).
	{Effect::LastResort,
	 [](const Scoring &c, const Move &) { return !lastResortReady(c.self, c.usedMoves); }},
	{Effect::Teleport, [](const Scoring &, const Move &) { return true; }},
	// Baton Pass with no member on the AI's side to come in (battle-moves.md, Baton Pass).
	{Effect::BatonPass, [](const Scoring &c, const Move &) { return c.selfReserves == 0; }},
	{Effect::LuckyChant, [](const Scoring &c, const Move &) { return c.chanting; }},
	{Effect::LockOn,
	 [](const Scoring &c, const Move &) {
		 return c.targetLocked || c.self.ability == Ability::NoGuard || c.target.ability == Ability::NoGuard;
	 }},
	{Effect::Foresight, [](const Scoring &c, const Move &) { return (c.target.condition & kIdentified) != 0; }},
	{Effect::MiracleEye, [](const Scoring &c, const Move &) { return (c.target.moveEffects & kMiracleEyed) != 0; }},
	{Effect::MeanLook, [](const Scoring &c, const Move &) { return (c.target.condition & kHeld) != 0; }},
	// Perish Song at a target with a count (battle-moves.md, Perish Song).
	{Effect::PerishSong, [](const Scoring &c, const Move &) { return (c.target.moveEffects & kPerishing) != 0; }},
	{Effect::Torment, [](const Scoring &c, const Move &) { return (c.target.condition & kTormented) != 0; }},
	{Effect::Haze, [](const Scoring &c, const Move &) { return hazeChangesNothing(c); }},
	// Fling with nothing to throw (battle-moves.md, Fling).
	{Effect::Fling, [](const Scoring &c, const Move &) { return c.self.item == 0; }},
	// Recycle with nothing used up; a held item is not read (battle-moves.md, Recycle).
	{Effect::Recycle, [](const Scoring &c, const Move &) { return c.usedItem == 0; }},
	// Psych Up with no stage of its own below neutral and none of the target's above (battle-moves.md, Psych
	// Up).
	{Effect::PsychUp, [](const Scoring &c, const Move &) {
		 return std::ranges::none_of(kPsychStages, [&](Stage k) {
			 return c.self.stages[k] < kNeutralStage || c.target.stages[k] > kNeutralStage;
		 });
	 }},
	// Power Swap and Guard Swap unless the target is ahead in one of the two stages (battle-moves.md, Power Swap
	// and Guard Swap).
	{Effect::PowerSwap, [](const Scoring &c, const Move &) { return !swapGains(c, {Attack, SpAttack}); }},
	// A one-hit knock-out at a type it cannot touch, at Sturdy unless the AI has Mold Breaker, or from a lower level
	// (battle-moves.md, Horn Drill).
	{Effect::OneHitKnockOut, [](const Scoring &c, const Move &m) {
		 return untouched(m, c.target, c.data.types) ||
		        (c.target.ability == Ability::Sturdy && c.self.ability != Ability::MoldBreaker) ||
		        c.self.level < c.target.level;
	 }},
	// Natural Gift without a berry held, the raw item read, or at a target its own type cannot touch (battle-moves.md,
	// Natural Gift).
	{Effect::NaturalGift, [](const Scoring &c, const Move &m) {
		 return c.self.item < kFirstBerry || c.self.item > kLastBerry || untouched(m, c.target, c.data.types);
	 }},
	// Belly Drum below 51% of its HP, at Attack +6, or with Simple at +3 or more (battle-moves.md, Belly Drum).
	{Effect::BellyDrum, [](const Scoring &c, const Move &) {
		 const std::uint8_t top = c.self.ability == Ability::Simple ? kSimpleDrumTop : kMaxStage;
		 return hpPercent(c.self) < kDrumHealthy || c.self.stages[Attack] >= top;
	 }},
	{Effect::GuardSwap, [](const Scoring &c, const Move &) { return !swapGains(c, {Defence, SpDefence}); }},
	{Effect::FutureSight,
	 [](const Scoring &c, const Move &m) { return c.foreseeing && !untouched(m, c.target, c.data.types); },
	 score::kForeseen},
	{Effect::Imprison,
	 [](const Scoring &c, const Move &) {
		 return (c.self.moveEffects & kImprisoning) == 0 && (c.target.moveEffects & kImprisonSeen) != 0;
	 }},
	{Effect::Captivate,
	 [](const Scoring &c, const Move &) {
		 return c.target.ability == Ability::Oblivious || !attracted(c.self, c.target, c.data);
	 }},
	// Attract at a target already infatuated, with Oblivious, or of the user's gender or none (battle-moves.md,
	// Attract).
	{Effect::Attract,
	 [](const Scoring &c, const Move &) {
		 return (c.target.condition & kInfatuation) != 0 || c.target.ability == Ability::Oblivious ||
		        !attracted(c.self, c.target, c.data);
	 }},
	{Effect::FocusEnergy, [](const Scoring &c, const Move &) { return (c.self.condition & kFocused) != 0; }},
	{Effect::FakeOut, [](const Scoring &c, const Move &) { return c.settled; }},
	{Effect::MudSport, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kMudSport) != 0; }},
	{Effect::WaterSport, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kWaterSport) != 0; }},
	{Effect::AquaRing, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kAquaRing) != 0; }},
	{Effect::Ingrain, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kRooted) != 0; }},
	{Effect::Reflect, [](const Scoring &c, const Move &) { return c.screened[kReflect]; }, score::kScreenUp},
	{Effect::LightScreen, [](const Scoring &c, const Move &) { return c.screened[kLightScreen]; }, score::kScreenUp},
	{Effect::MorningSun, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; }, score::kFullHp},
	{Effect::Recover, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; },
	 score::kFullHp},
	{Effect::Roost, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; }, score::kFullHp},
	// Acupressure with one of the AI's own stages at +6, or past +2 with Simple (battle-moves.md,
	// Acupressure).
	{Effect::Acupressure, [](const Scoring &c, const Move &) {
		 const auto stages = std::span(c.self.stages).subspan(Attack);
		 const std::uint8_t limit = c.self.ability == Ability::Simple ? kSimpleLimit : kMaxStage;
		 return std::ranges::any_of(stages, [&](std::uint8_t st) { return st >= limit; });
	 }},
	// Refresh with nothing to cure (battle-moves.md, Refresh).
	{Effect::Refresh, [](const Scoring &c, const Move &) {
		 return (c.self.status & (kPoisoned | kBadlyPoisoned | kBurned | kParalysed)) == 0;
	 }},
	{Effect::Gravity, [](const Scoring &c, const Move &) { return c.gravity; }},
	// Embargo at a target already under it (battle-moves.md, Embargo). The game's other -10, a known held
	// item in a facility's battle, needs a held item, which the engine refuses.
	{Effect::Embargo,
	 [](const Scoring &c, const Move &) { return (c.target.moveEffects & kEmbargoed) != 0; }},
	{Effect::Poison,
	 [](const Scoring &c, const Move &) {
		 return c.target.status != 0 || std::ranges::any_of(c.target.types, [](std::uint8_t t) {
			        return t == raw(Type::Poison) || t == raw(Type::Steel);
		        });
	 }},
	{Effect::Toxic,
	 [](const Scoring &c, const Move &) {
		 return c.target.status != 0 || std::ranges::any_of(c.target.types, [](std::uint8_t t) {
			        return t == raw(Type::Poison) || t == raw(Type::Steel);
		        });
	 }},
	{Effect::Safeguard, [](const Scoring &c, const Move &) { return c.guarded; }, score::kSafeguardUp},
	{Effect::Mist, [](const Scoring &c, const Move &) { return c.misted; }, score::kMistUp},
	// battle-moves.md, Tailwind
	{Effect::Tailwind, [](const Scoring &c, const Move &) { return c.winds[0]; }},
	{Effect::Sandstorm, [](const Scoring &c, const Move &) { return c.weather == Weather::Sand; },
	 score::kWeatherUp},  // battle-moves.md, Sandstorm
	// Sunny Day at a target with Hydration and a status, else with sun up (battle-moves.md, Sunny Day).
	{Effect::SunnyDay,
	 [](const Scoring &c, const Move &) {
		 return c.self.ability != Ability::FlowerGift && c.target.ability == Ability::Hydration && c.target.status != 0;
	 }},
	{Effect::SunnyDay, [](const Scoring &c, const Move &) { return c.weather == Weather::Sun; },
	 score::kWeatherUp},
	// Rain Dance at a target with Hydration and a status, else with rain up; Hail with hail up, else at a
	// target with Ice Body (battle-moves.md, Rain Dance and Hail).
	{Effect::RainDance,
	 [](const Scoring &c, const Move &) {
		 return !rainAbility(c.self) && c.target.ability == Ability::Hydration && c.target.status != 0;
	 },
	 score::kWeatherUp},
	{Effect::RainDance, [](const Scoring &c, const Move &) { return c.weather == Weather::Rain; },
	 score::kWeatherUp},
	{Effect::Hail, [](const Scoring &c, const Move &) { return c.weather == Weather::Hail; },
	 score::kWeatherUp},
	{Effect::Hail, [](const Scoring &c, const Move &) { return c.target.ability == Ability::IceBody; },
	 score::kWeatherUp},
	// Knock Off at a target with no item, or with Sticky Hold (battle-moves.md, Knock Off).
	{Effect::KnockOff, [](const Scoring &c, const Move &) {
		 return c.target.item == 0;
	 }},
	{Effect::Trick, [](const Scoring &c, const Move &) { return c.target.item == 0; }},
	// Stealth Rock with rocks already on the target's side, or no member there to come in (battle-moves.md,
	// Stealth Rock).
	{Effect::StealthRock,
	 [](const Scoring &c, const Move &) { return c.targetRocks || c.targetReserves == 0; }},
	// Toxic Spikes at two layers on the target's side, or no member there to come in (battle-moves.md, Toxic
	// Spikes).
	{Effect::ToxicSpikes,
	 [](const Scoring &c, const Move &) {
		 return c.targetSpikes == kToxicSpikesMost || c.targetReserves == 0;
	 }},
	// Spikes the same way at three (battle-moves-4.md, Spikes).
	{Effect::Spikes,
	 [](const Scoring &c, const Move &) { return c.targetPlainSpikes == kSpikesMost || c.targetReserves == 0; }},
	{Effect::GastroAcid, [](const Scoring &c, const Move &) { return (c.target.moveEffects & kAbilityOut) != 0; }},
	{Effect::PsychoShift, [](const Scoring &c, const Move &) { return shiftWasted(c); }},
	{Effect::HealBlock, [](const Scoring &c, const Move &) { return (c.target.moveEffects & kHealBlocked) != 0; }},
	// battle-moves.md, Leech Seed
	{Effect::LeechSeed, [](const Scoring &c, const Move &) { return seedless(c.target); }},
	// Roar and Whirlwind with no member on the target's side to come in, or at Suction Cups (battle-moves.md,
	// Roar and Whirlwind); both abilities are the guess's.
	{Effect::Roar,
	 [](const Scoring &c, const Move &) {
		 return c.targetReserves == 0;
	 }},
	// Curse: a Ghost's at a target already cursed; another's with its Attack stage at the limit, else its Defence's
	// (battle-moves.md, Curse).
	{Effect::Curse,
	 [](const Scoring &c, const Move &) {
		 return ghostly(c.self) ? (c.target.condition & kCursed) != 0 : c.self.stages[Attack] == kMaxStage;
	 }},
	{Effect::Curse, [](const Scoring &c, const Move &) { return !ghostly(c.self) && c.self.stages[Defence] == kMaxStage; },
	 score::kCurseDefenceTop},
	{Effect::Snore, [](const Scoring &c, const Move &) { return (c.self.status & kSleepTurns) == 0; },
	 score::kSnoreAwake},
	{Effect::WillOWisp,
	 [](const Scoring &c, const Move &) {
		 return c.targetGuarded || c.target.status != 0 ||
		        std::ranges::any_of(c.target.types, [](std::uint8_t t) { return t == raw(Type::Fire); });
	 }},
	{Effect::MagnetRise,
	 [](const Scoring &c, const Move &) {
		 return (c.self.moveEffects & kMagnetRisen) != 0 || c.self.ability == Ability::Levitate ||
		        std::ranges::find(c.self.types, raw(Type::Flying)) != c.self.types.end();
	 }},
});

// Flag 0: a move that cannot work loses (battle.md, The enemy's choice; Confusion; Sleep; Teleport;
// battle-moves.md, Lucky Chant; Lock-On; Calm Mind).
Result<void> scoreBasic(Scoring &c, std::size_t s, const Move &m) {
	drawEstimates(c, m);
	auto ended = guessAbilities(c, s, m);
	if (!ended) {
		return std::unexpected(ended.error());
	}
	if (*ended) {
		return {};  // the first penalty ends flag 0's script for the move
	}
	const Battler &self = c.self, &target = c.target;
	if ((m.effect == Effect::Confuse || m.effect == Effect::Swagger) && (target.condition & kConfusionTurns) != 0) {
		c.score[s] += score::kConfused;
	} else if ((m.effect == Effect::Confuse || m.effect == Effect::Swagger) &&
	           c.targetGuarded) {
		c.score[s] += score::kUseless;  // battle-moves.md, Swagger; Safeguard
	}
	if ((m.effect == Effect::PutToSleep || m.effect == Effect::Paralyse || m.effect == Effect::Yawn) &&
	    target.status != 0) {
		c.score[s] += score::kUseless;
	}
	// Metal Burst when the AI moves first, by a draw at equal speeds (battle-moves-2.md, Metal Burst).
	if (m.effect == Effect::MetalBurst && !targetFirst(c, 0)) {
		c.score[s] += score::kUseless;
		return {};
	}
	if (m.effect == Effect::HealingWish) {
		c.score[s] += wishChange(c);
		return {};
	}
	for (const Useless &u : kUselessWhen) {
		if (m.effect == u.effect && u.test(c, m)) {
			c.score[s] += u.change;
			return {};  // the first penalty ends flag 0's script for the move (battle-moves.md, Captivate)
		}
	}
	const auto change = statChange(m);
	if (!change) {
		return {};
	}
	// The first stage at its limit, else the second (battle.md: Calm Mind; Tickle). The AI's own raise with Simple
	// counts any stage past +2 as at the limit (battle.md, Abilities).
	const Battler &whose = change->self ? self : target;
	const bool simple = change->self && change->amount > 0 && self.ability == Ability::Simple;
	const auto atLimit = [&](Stage st) {
		return change->amount > 0 ? whose.stages[st] >= (simple ? kSimpleLimit : kMaxStage)
		                          : whose.stages[st] == kMinStage;
	};
	if (atLimit(change->stage)) {
		c.score[s] += score::kUseless;
	} else if (change->also != Hp && atLimit(change->also)) {
		c.score[s] += score::kCalmMindHalf;
	} else if (!change->self) {
		if (!twoAbilities(c)) {  // with two, the guess above has read it
			Battler taken = target;
			taken.ability = raw(undrawnAbility(c));
			c.score[s] += keptByAbility(taken, change->stage) ? score::kUseless : 0;
		}
	}
	return {};
}

// battle-moves-4.md, Psycho Shift
bool shiftWasted(const Scoring &c) {
	const auto typed = [&](Type t) { return std::ranges::contains(c.target.types, raw(t)); };
	const std::uint32_t own = c.self.status;
	if (own == 0 || c.target.status != 0 || c.targetGuarded) {
		return true;
	}
	if ((own & (kPoisoned | kBadlyPoisoned)) != 0) {
		return c.self.ability == Ability::PoisonHeal || typed(Type::Poison) || typed(Type::Steel);
	}
	return (own & kBurned) != 0 && typed(Type::Fire);
}

}  // namespace pt::sim::battle
