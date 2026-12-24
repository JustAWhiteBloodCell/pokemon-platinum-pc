// Trainer AI: flag 0, the basic scoring: moves that cannot work and the ability guess (battle.md, Flag 0;
// The AI's ability guess).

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

// Flag 0's Acupressure limit with Simple: past +2 (battle-moves.md, Acupressure).
constexpr std::uint8_t kSimpleLimit = kNeutralStage + 3;

// Haze changes nothing when none of the user's stages is below neutral and none of the target's above it (battle.md,
// Haze).
// The stages flag 0's Psych Up test reads, and those flag 2's reads (battle-moves.md, Psych Up).
constexpr std::uint16_t kFirstBerry = 149, kLastBerry = 212;     // the items Natural Gift's AI counts
constexpr std::uint32_t kDrumHealthy = 51;                       // Belly Drum's HP percent
constexpr std::uint8_t kSimpleDrumTop = kNeutralStage + 3;         // its stage at -10 with Simple
constexpr std::array kPsychStages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion};

// Whether the target is ahead of the AI's battler in either of two stages (battle-moves.md, Power Swap and Guard
// Swap).
bool swapGains(const Scoring &c, std::array<Stage, 2> stages) {
	return std::ranges::any_of(stages, [&](Stage k) { return c.target.stages[k] > c.self.stages[k]; });
}

const std::array<Useless, 81> kUselessWhen{{
	// Endeavor at a type it cannot touch (battle-moves.md, Endeavor); Hidden Power again (battle-moves.md,
	// Hidden Power).
	{Effect::Endeavor, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::HiddenPower, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Encore, [](const Scoring &c, const Move &) { return c.targetEncored; }, score::kEncored},
	{Effect::Disable, [](const Scoring &c, const Move &) { return c.targetDisabled; }, score::kDisabled},
	// Helping Hand with no partner standing (battle-moves.md, Helping Hand; `guess`).
	{Effect::HelpingHand, [](const Scoring &c, const Move &) { return c.partner == nullptr; }},
	// Worry Seed at an ability it cannot change or that already keeps sleep off, or at a sleeping target not seen
	// using a move to use asleep (battle-moves-2.md, Worry Seed).
	{Effect::WorrySeed, [](const Scoring &c, const Move &) {
		 constexpr std::array kKept{Ability::Truant, Ability::Insomnia, Ability::VitalSpirit,
		                            Ability::Multitype};
		 const bool sleepMove = std::ranges::any_of(c.targetSeen, [](std::uint16_t m) {
			 return m == raw(MoveId::SleepTalk) || m == raw(MoveId::Snore);
		 });
		 return std::ranges::contains(kKept, static_cast<Ability>(c.target.ability)) ||
		        ((c.target.status & kSleepBits) != 0 && !sleepMove);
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
	// Metal Burst when the AI moves first (battle-moves-2.md, Metal Burst).
	{Effect::MetalBurst,
	 [](const Scoring &c, const Move &) { return aiSpeed(c.self, c.winds[0]) > aiSpeed(c.target, c.winds[1]); }},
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
		 return c.target.item == 0 || c.target.ability == Ability::StickyHold;
	 }},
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
	// battle-moves.md, Leech Seed
	{Effect::LeechSeed, [](const Scoring &c, const Move &) { return seedless(c.target); }},
	// Roar and Whirlwind with no member on the target's side to come in, or at Suction Cups (battle-moves.md,
	// Roar and Whirlwind); Roar's test for Soundproof is not measured, as the sound load refuses Soundproof.
	{Effect::Roar,
	 [](const Scoring &c, const Move &) {
		 return c.targetReserves == 0 || c.target.ability == Ability::SuctionCups;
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
}};

// Flag 0: a move that cannot work loses (battle.md, The enemy's choice; Confusion; Sleep; Teleport;
// battle-moves.md, Lucky Chant; Lock-On; Calm Mind).
// One of flag 0's loads of the target's ability, and the abilities its script tests next (battle.md, The AI's
// ability guess).
struct AbilityLoad {
	std::array<Ability, 6> tested{};
	std::size_t count = 0;
};
constexpr AbilityLoad kAbsorbLoad{{Ability::VoltAbsorb, Ability::MotorDrive, Ability::WaterAbsorb, Ability::FlashFire,
                                   Ability::WonderGuard, Ability::Levitate},
                                  6};
constexpr AbilityLoad kSoundLoad{{Ability::Soundproof}, 1};
constexpr AbilityLoad kCutterLoad{{Ability::HyperCutter}, 1};
constexpr AbilityLoad kClearBodyLoad{{Ability::ClearBody, Ability::WhiteSmoke}, 2};
constexpr AbilityLoad kPoisonLoad{{Ability::Immunity, Ability::MagicGuard, Ability::PoisonHeal, Ability::LeafGuard}, 4};
constexpr AbilityLoad kRainLoad{{Ability::Hydration}, 1};
constexpr AbilityLoad kIceBodyLoad{{Ability::IceBody}, 1};
constexpr AbilityLoad kWispLoad{{Ability::WaterVeil, Ability::MagicGuard}, 2};
constexpr AbilityLoad kCurseLoad{{Ability::MagicGuard}, 1};
constexpr AbilityLoad kNoGuardLoad{{Ability::NoGuard}, 1};
constexpr AbilityLoad kWonderGuardLoad{{Ability::WonderGuard}, 1};
constexpr AbilityLoad kDampLoad{{Ability::Damp}, 1};  // Self-Destruct's (battle-moves.md, Self-Destruct)
// Worry Seed's (battle-moves-2.md, Worry Seed).
constexpr AbilityLoad kWorryLoad{
	{Ability::Truant, Ability::Insomnia, Ability::VitalSpirit, Ability::Multitype}, 4};
// Magnitude's: a Mold Breaker test on the load before, then Levitate's load (battle-moves.md, Magnitude).
constexpr AbilityLoad kMagnitudeLoad{{Ability::MoldBreaker, Ability::Levitate}, 2};
// Sleep's, paralysis's, Thunder Wave's second and Accuracy down's first (battle.md, The AI's ability guess).
constexpr AbilityLoad kSleepLoad{{Ability::Insomnia, Ability::VitalSpirit}, 2};
constexpr AbilityLoad kLimberLoad{{Ability::Limber, Ability::MagicGuard}, 2};
constexpr AbilityLoad kVoltLoad{{Ability::MotorDrive, Ability::VoltAbsorb}, 2};
constexpr AbilityLoad kKeenEyeLoad{{Ability::KeenEye, Ability::NoGuard}, 2};
constexpr AbilityLoad kOwnTempoLoad{{Ability::OwnTempo}, 1};  // the confusing moves' (battle-moves.md, Swagger)
constexpr std::uint16_t kThunderWave = 86;  // the one paralysis move with a second load
// The stat drops whose guess is Clear Body's load past the stage test, and the stat each lowers.
constexpr std::array<std::pair<Effect, std::size_t>, 4> kClearBodyDrops{{{Effect::LowerDefence, Defence},
                                                                         {Effect::HarshlyLowerDefence, Defence},
                                                                         {Effect::HarshlyLowerSpeed, Speed},
                                                                         {Effect::HarshlyLowerSpDefence, SpDefence}}};
// The effects whose guess is the sound load alone (battle.md, The AI's ability guess).
constexpr std::array kSoundOnly{Effect::PlainDamage, Effect::PriorityDamage, Effect::ParalysisChance,
                                Effect::PoisonChance, Effect::BurnChance,
                                Effect::FlinchChance, Effect::ConfusionChance, Effect::RaiseDefence, Effect::LowerAttack, Effect::Poison, Effect::FocusEnergy,
                                // the stat drops by chance load as plain damage (battle.md, The AI's ability guess)
                                Effect::LowerAttackChance, Effect::LowerDefenceChance, Effect::LowerSpeedChance,
                                Effect::LowerSpAttackChance, Effect::LowerSpDefenceChance, Effect::LowerAccuracyChance,
                                Effect::FakeOut, Effect::Drain, Effect::MudSport, Effect::WaterSport,
                                Effect::AquaRing, Effect::Ingrain, Effect::RaiseAllChance, Effect::WakeUpSlap,
                                Effect::FollowMe, Effect::Metronome, Effect::RaiseAttackChance,
                                Effect::RaiseDefenceChance,
                                Effect::Reflect, Effect::LightScreen, Effect::MorningSun, Effect::Recover,
                                Effect::Roost, Effect::Rest,
                                Effect::Refresh, Effect::Acupressure, Effect::Feint, Effect::Gravity,
                                Effect::Mimic, Effect::HighCritical, Effect::Earthquake, Effect::Revenge,
                                Effect::SuckerPunch, Effect::Recharge, Effect::Safeguard, Effect::Flail,
                                Effect::Protect, Effect::Taunt, Effect::Torment, Effect::Spite, Effect::Gust,
                                Effect::SkyUppercut,
                                Effect::Splash,
                                Effect::Charge, Effect::Endeavor, Effect::Rage, Effect::HiddenPower,
                                Effect::Encore, Effect::Selfdestruct, Effect::Rollout, Effect::Endure,
                                Effect::Copycat, Effect::Stockpile, Effect::SpitUp, Effect::Swallow,
                                Effect::Assist, Effect::Wish,
                                Effect::FalseSwipe, Effect::Payback, Effect::Assurance, Effect::BrickBreak,
                                Effect::FuryCutter,
                                Effect::UTurn, Effect::BeatUp, Effect::Disable, Effect::HelpingHand,
                                Effect::BugBite, Effect::KnockOff, Effect::Chatter, Effect::Uproar,
                                Effect::Rampage, Effect::Tailwind,
                                Effect::Sandstorm, Effect::StealthRock, Effect::Roar,
                                Effect::ToxicSpikes,
                                Effect::BatonPass, Effect::RolePlay, Effect::MultiHit,
                                // no block of their own (~/pt-explainer/out/ability-guess-effects-2.txt)
                                Effect::BurnAndThaw, Effect::Pursuit, Effect::Stomp, Effect::NeverMiss,
                                Effect::LowerOwnDefences, Effect::Recoil, Effect::HammerArm,
                                Effect::PowerSwap, Effect::GuardSwap, Effect::BellyDrum,
                                Effect::NaturalGift, Effect::SharplyRaiseSpeed, Effect::SpAttackFall, Effect::Brine,
                                Effect::Bounce, Effect::FireFang, Effect::IceFang, Effect::RecoilThird,
                                Effect::HealBell};
// The effects with a branch of their own in guessAbilities.
constexpr std::array kGuessBranches{Effect::LowerAttack, Effect::HarshlyLowerAttack, Effect::LowerSpeed,
                                    Effect::LowerAccuracy, Effect::LowerEvasion, Effect::Confuse, Effect::Swagger,
                                    Effect::PutToSleep, Effect::Paralyse, Effect::Poison, Effect::Toxic,
                                    Effect::WillOWisp, Effect::SunnyDay, Effect::RainDance, Effect::Hail,
                                    Effect::Curse, Effect::LeechSeed, Effect::Bide, Effect::SuperFang,
                                    Effect::Punishment, Effect::Psywave,
                                    Effect::Minimize,
                                    Effect::WeightPower, Effect::Return, Effect::Frustration, Effect::Selfdestruct,
                                    Effect::WorrySeed, Effect::Tickle, Effect::Memento, Effect::Magnitude};

// Flag 0's loads of the target's ability for one move, before its scores: a target whose species has two abilities
// draws once per load, an odd draw the first. The engine reads the true ability after, so a load whose tests one of
// the two abilities meets is refused, as are the loads of effects not walked. The AI's memory of a shown ability is
// not played: a load always draws (battle.md, The AI's ability guess).
bool abilityGuessWalked(std::uint16_t effect) {
	const auto e = static_cast<Effect>(effect);
	return std::ranges::contains(kSoundOnly, e) || std::ranges::contains(kGuessBranches, e) ||
	       std::ranges::contains(kClearBodyDrops, e, &std::pair<Effect, std::size_t>::first);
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

Result<void> guessAbilities(Scoring &c, std::size_t s, const Move &m) {
	const Battler &target = c.target;
	if (target.species >= c.data.species.size()) {
		return fail(std::format("battle: no species {}", target.species));
	}
	const auto &pair = c.data.species[target.species].abilities;
	const auto known = static_cast<Ability>(target.ability);
	const bool reached = !untouched(m, target, c.data.types);
	if (pair[0] == 0 || pair[1] == 0 || std::ranges::find(kAlwaysKnown, known) != kAlwaysKnown.end()) {
		if (reached) {
			drawEstimates(c, m);
		}
		return {};
	}
	std::array<const AbilityLoad *, 4> loads{};
	std::size_t count = 0;
	if (aiDamaging(m) && untouched(m, target, c.data.types)) {
		return fail("battle: the trainer AI's ability guess for a move without effect is not measured");
	}
	if (aiDamaging(m) && c.estimated[s] != 0 && c.self.ability != static_cast<std::uint8_t>(Ability::MoldBreaker)) {
		loads[count++] = &kAbsorbLoad;
	}
	loads[count++] = &kSoundLoad;
	const bool poisonProof = std::ranges::any_of(target.types, [](std::uint8_t t) {
		return t == raw(Type::Poison) || t == raw(Type::Steel);
	});
	// Charm's harsh drop loads as Attack down does (the explainer's forest read-ahead, block 0x341).
	if ((m.effect == Effect::LowerAttack || m.effect == Effect::HarshlyLowerAttack) &&
	    target.stages[Attack] != kMinStage) {
		loads[count++] = &kCutterLoad;
		loads[count++] = &kClearBodyLoad;
	} else if (m.effect == Effect::LowerSpeed) {
		// Past the lowest-stage and Speed Boost tests, which read no draw (battle.md, The AI's ability guess).
		if (target.stages[Speed] != kMinStage && pair[0] != raw(Ability::SpeedBoost) &&
		    pair[1] != raw(Ability::SpeedBoost)) {
			loads[count++] = &kClearBodyLoad;
		}
	} else if (const auto drop = std::ranges::find(kClearBodyDrops, static_cast<Effect>(m.effect),
	                                               &std::pair<Effect, std::size_t>::first);
	           drop != kClearBodyDrops.end()) {
		if (target.stages[drop->second] != kMinStage) {
			loads[count++] = &kClearBodyLoad;
		}
	} else if (m.effect == Effect::LowerAccuracy || m.effect == Effect::LowerEvasion) {
		const std::size_t stat = m.effect == Effect::LowerAccuracy ? Accuracy : Evasion;
		if (target.stages[stat] != kMinStage && c.self.ability != raw(Ability::NoGuard)) {
			loads[count++] = m.effect == Effect::LowerAccuracy ? &kKeenEyeLoad : &kNoGuardLoad;
			loads[count++] = &kClearBodyLoad;
		}
	} else if (m.effect == Effect::Confuse || m.effect == Effect::Swagger) {
		// Past the already-confused test, which reads no draw.
		if ((target.condition & kConfusionTurns) == 0) {
			loads[count++] = &kOwnTempoLoad;
		}
	} else if (m.effect == Effect::PutToSleep) {
		if (target.status == 0 && !c.targetGuarded) {
			loads[count++] = &kSleepLoad;
		}
	} else if (m.effect == Effect::Paralyse) {
		if (!untouched(m, target, c.data.types)) {
			loads[count++] = &kLimberLoad;
			if (c.self.moves[s] == kThunderWave && c.self.ability != raw(Ability::MoldBreaker)) {
				loads[count++] = &kVoltLoad;
			}
		}
	} else if ((m.effect == Effect::Poison || m.effect == Effect::Toxic) && !poisonProof) {
		loads[count++] = &kPoisonLoad;
		loads[count++] = &kRainLoad;
	} else if (m.effect == Effect::WillOWisp) {
		loads[count++] = &kWispLoad;
	} else if (m.effect == Effect::SunnyDay || (m.effect == Effect::RainDance && !rainAbility(c.self))) {
		if (c.self.ability != Ability::FlowerGift) {  // it skips to the sun test (battle-moves-2.md, Flower Gift)
			loads[count++] = &kRainLoad;
		}
	} else if (m.effect == Effect::Hail) {
		// Only past the test for hail already up (battle-moves.md, Rain Dance and Hail).
		if (c.weather != Weather::Hail) {
			loads[count++] = &kIceBodyLoad;
		}
	} else if (m.effect == Effect::Curse) {
		// A Ghost's Curse loads the target's again unless it is already cursed (battle-moves.md, Curse).
		if (ghostly(c.self) && (target.condition & kCursed) == 0) {
			loads[count++] = &kCurseLoad;
		}
	} else if (m.effect == Effect::LeechSeed) {
		// Only past the seeded and Grass tests (battle-moves.md, Leech Seed).
		if (!seedless(target)) {
			loads[count++] = &kCurseLoad;
		}
	} else if (m.effect == Effect::Bide || m.effect == Effect::SuperFang || m.effect == Effect::Punishment ||
	           m.effect == Effect::Psywave) {
		// Bide's block (Sonic Boom's) loads the target's again for Wonder Guard, past the immune test (battle.md,
		// The AI's ability guess).
		if (!untouched(m, target, c.data.types)) {
			loads[count++] = &kWonderGuardLoad;
		}
	} else if (m.effect == Effect::Minimize) {
		loads[count++] = &kNoGuardLoad;
	} else if (m.effect == Effect::WeightPower || m.effect == Effect::Return || m.effect == Effect::Frustration) {
		loads[count++] = &kWonderGuardLoad;
	} else if (m.effect == Effect::Selfdestruct) {
		if (c.self.ability != raw(Ability::MoldBreaker)) {
			loads[count++] = &kDampLoad;
		}
	} else if (m.effect == Effect::WorrySeed) {
		loads[count++] = &kWorryLoad;
	} else if (m.effect == Effect::Tickle || m.effect == Effect::Memento) {
		// Clear Body's load, unless the user has Mold Breaker (battle-moves.md, Tickle; Memento).
		if (c.self.ability != raw(Ability::MoldBreaker)) {
			loads[count++] = &kClearBodyLoad;
		}
	} else if (m.effect == Effect::Magnitude) {
		loads[count++] = &kMagnitudeLoad;
		loads[count++] = &kWonderGuardLoad;
	} else if (std::ranges::find(kSoundOnly, static_cast<Effect>(m.effect)) == kSoundOnly.end()) {
		return fail(std::format("battle: the trainer AI's ability guess with a move of effect {} is not measured",
		                        static_cast<int>(m.effect)));
	}
	for (std::size_t i = 0; i < count; ++i) {
		if (loads[i] == &kSoundLoad && reached) {
			drawEstimates(c, m);
		}
		if (loads[i] == &kOwnTempoLoad) {
			// Its test reads the drawn ability: an odd draw gives the first, an even one the second.
			const std::uint8_t drawn = (c.rng.next() & 1) != 0 ? pair[0] : pair[1];
			c.guessedOwnTempo[s] = drawn == raw(Ability::OwnTempo);
			continue;
		}
		c.rng.next();  // the guess: the engine reads the true ability, so the drawn one is not kept
		const auto tested = std::span(loads[i]->tested).first(loads[i]->count);
		for (std::uint8_t a : pair) {
			if (std::ranges::find(tested, static_cast<Ability>(a)) != tested.end()) {
				return fail(std::format("battle: the trainer AI's guess between abilities {} and {} is not measured",
				                        pair[0], pair[1]));
			}
		}
	}
	return {};
}

namespace {

// Whether flag 0 reads Own Tempo on the target: the drawn ability when its species has two, else the one it has.
bool ownTempo(const Scoring &c, std::size_t s) {
	const auto &pair = c.data.species[c.target.species].abilities;
	const bool two = pair[0] != 0 && pair[1] != 0;
	return two ? c.guessedOwnTempo[s] : c.target.ability == raw(Ability::OwnTempo);
}

}  // namespace

Result<void> scoreBasic(Scoring &c, std::size_t s, const Move &m) {
	drawEstimates(c, m);
	if (auto r = guessAbilities(c, s, m); !r) {
		return r;
	}
	const Battler &self = c.self, &target = c.target;
	if ((m.effect == Effect::Confuse || m.effect == Effect::Swagger) && (target.condition & kConfusionTurns) != 0) {
		c.score[s] += score::kConfused;
	} else if ((m.effect == Effect::Confuse || m.effect == Effect::Swagger) &&
	           (ownTempo(c, s) || c.targetGuarded)) {
		c.score[s] += score::kUseless;  // battle-moves.md, Swagger; Safeguard
	}
	if ((m.effect == Effect::PutToSleep || m.effect == Effect::Paralyse || m.effect == Effect::Yawn) &&
	    target.status != 0) {
		c.score[s] += score::kUseless;
	}
	// A damaging move the chart gives no effect against the target (battle.md, The enemy's choice: flag 0); Natural
	// Gift's and the one-hit knock-outs' own blocks read it (battle-moves.md, Natural Gift; Horn Drill).
	if (aiDamaging(m) && m.effect != Effect::NaturalGift && m.effect != Effect::OneHitKnockOut &&
	    untouched(m, target, c.data.types)) {
		c.score[s] += score::kUseless;
	}
	// A move on the AI's sound list at Soundproof, unless the AI has Mold Breaker (battle.md, Abilities).
	// The AI reads the species' ability: a battler whose ability is not its species' one is refused (two
	// abilities, one of them Soundproof, the guess refuses).
	const auto &kinds = c.data.species[target.species].abilities;
	const bool single = kinds[1] == 0 || kinds[1] == kinds[0];
	const auto sound = raw(Ability::Soundproof);
	if (single && kinds[0] != target.ability && (kinds[0] == sound || target.ability == sound)) {
		return fail("battle: the trainer AI at Soundproof not its species' own is not measured");
	}
	if (single && kinds[0] == sound && self.ability != Ability::MoldBreaker &&
	    std::ranges::contains(kAiSoundMoves, static_cast<MoveId>(self.moves[s]))) {
		c.score[s] += score::kUseless;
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
		auto blocked = keptByAbility(target, change->stage);
		if (!blocked) {
			return std::unexpected(blocked.error());
		}
		c.score[s] += *blocked ? score::kUseless : 0;
	}
	return {};
}

}  // namespace pt::sim::battle
