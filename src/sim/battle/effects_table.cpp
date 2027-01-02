// Move effects: the effect table: each effect's handler and target fields, and the move's play (battle-
// moves.md).

#include "sim/battle/effects_internal.h"

#include <algorithm>
#include <bit>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

const Family kDamageFamily{.handler = playDamage, .chosen = true, .bothFoes = true, .allOthers = true, .aimed = true};
const Family kChatterFamily{.handler = playChatter, .chosen = true, .aimed = true};
const Family kUproarFamily{.handler = playUproar, .randomFoe = true, .aimed = true};
const Family kRampageFamily{.handler = playRampage, .randomFoe = true, .aimed = true};
const Family kMementoFamily{.handler = playMemento, .chosen = true, .aimed = true};
const Family kMultiHitFamily{.handler = playMultiHit, .chosen = true, .aimed = true};
const Family kBeatUpFamily{.handler = playBeatUp, .chosen = true, .aimed = true};
const Family kFixedFamily{.handler = playFixed, .chosen = true, .aimed = true};
const Family kOneHitFamily{.handler = playOneHit, .chosen = true, .aimed = true};
// Counter and Mirror Coat pick their own target (battle-moves.md, Counter and Mirror Coat).
const Family kCounterFamily{.handler = playCounter, .varies = true, .aimed = true};
const Family kTeeterFamily{.handler = playTeeterDance, .allOthers = true, .aimed = true};
const Family kStatusFamily{.handler = playStatus, .chosen = true, .aimed = true};
const Family kStatFamily{.handler = playStat, .chosen = true, .bothFoes = true, .user = true, .aimed = true};
const Family kBideFamily{.handler = playBide, .user = true};
const Family kLockFamily{.handler = playLock, .chosen = true};
const Family kChantFamily{.handler = playChant, .userSide = true};
const Family kSafeguardFamily{.handler = playSafeguard, .userSide = true};
const Family kWishFamily{.handler = playWish, .user = true};
const Family kCamouflageFamily{.handler = playCamouflage, .user = true};
const Family kPresentFamily{.handler = playPresent, .chosen = true, .aimed = true};
const Family kConversion2Family{.handler = playConversion2, .user = true};
const Family kMistFamily{.handler = playMist, .userSide = true};
const Family kTailwindFamily{.handler = playTailwind, .userSide = true};
const Family kWeatherFamily{.handler = playWeather, .field = true};
const Family kStealthRockFamily{.handler = playStealthRock, .foeSide = true};
const Family kToxicSpikesFamily{.handler = playToxicSpikes, .foeSide = true};
const Family kSpikesFamily{.handler = playSpikes, .foeSide = true};
const Family kScreenFamily{.handler = playScreen, .userSide = true};
const Family kMorningSunFamily{.handler = playMorningSun, .user = true};
const Family kRefreshFamily{.handler = playRefresh, .user = true};
const Family kHealBellFamily{.handler = playHealBell, .userSide = true};
const Family kHealBlockFamily{.handler = playHealBlock, .bothFoes = true, .aimed = true};
const Family kEmbargoFamily{.handler = playEmbargo, .chosen = true, .aimed = true};
const Family kSubstituteFamily{.handler = playSubstitute, .user = true};
const Family kSketchFamily{.handler = playSketch, .chosen = true, .aimed = true};
const Family kSnoreFamily{.handler = playSnore, .chosen = true, .aimed = true};
const Family kPainSplitFamily{.handler = playPainSplit, .chosen = true, .aimed = true};
const Family kAcupressureFamily{.handler = playAcupressure, .userOrAlly = true};
const Family kFeintFamily{.handler = playFeint, .chosen = true, .aimed = true};
const Family kProtectFamily{.handler = playProtect, .user = true};
const Family kRoostFamily{.handler = playRoost, .user = true};
const Family kRestFamily{.handler = playRest, .user = true};
const Family kBounceFamily{.handler = playBounce, .chosen = true, .aimed = true};
const Family kChargingFamily{.handler = playCharging, .chosen = true, .bothFoes = true, .aimed = true};
const Family kLastResortFamily{.handler = playLastResort, .chosen = true, .aimed = true};
const Family kUTurnFamily{.handler = playUTurn, .chosen = true, .aimed = true};
const Family kTauntFamily{.handler = playTaunt, .chosen = true, .aimed = true};
const Family kTormentFamily{.handler = playTorment, .chosen = true, .aimed = true};
const Family kAttractFamily{.handler = playAttract, .chosen = true, .aimed = true};
const Family kDestinyBondFamily{.handler = playDestinyBond, .user = true};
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
const Family kTriAttackFamily{.handler = playTriAttack, .chosen = true, .aimed = true};
const Family kEncoreFamily{.handler = playEncore, .chosen = true, .aimed = true};
const Family kChargeFamily{.handler = playCharge, .user = true};
const Family kSpiteFamily{.handler = playSpite, .chosen = true, .aimed = true};
const Family kDisableFamily{.handler = playDisable, .chosen = true, .aimed = true};
const Family kSuckerFamily{.handler = playSuckerPunch, .chosen = true, .aimed = true};
const Family kDreamFamily{.handler = playDreamEater, .chosen = true, .aimed = true};
const Family kSwaggerFamily{.handler = playSwagger, .chosen = true, .aimed = true};
const Family kRechargeFamily{.handler = playRecharge, .chosen = true, .aimed = true};
const Family kGravityFamily{.handler = playGravity, .field = true};
const Family kMimicFamily{.handler = playMimic, .chosen = true};
const Family kFocusFamily{.handler = playFocus, .user = true};
const Family kTeleportFamily{.handler = playTeleport, .user = true};
const Family kRoarFamily{.handler = playRoar, .chosen = true, .aimed = true};
const Family kTrickFamily{.handler = playTrick, .chosen = true, .aimed = true};
const Family kThiefFamily{.handler = playThief, .chosen = true, .aimed = true};
const Family kBatonFamily{.handler = playBatonPass, .user = true};
const Family kGastroAcidFamily{.handler = playGastroAcid, .chosen = true, .aimed = true};
const Family kSnatchFamily{.handler = playSnatch, .varies = true};
const Family kGrudgeFamily{.handler = playGrudge, .user = true};
const Family kPsychoShiftFamily{.handler = playPsychoShift, .chosen = true, .aimed = true};
const Family kHealingWishFamily{.handler = playHealingWish, .user = true};
const Family kForesightFamily{.handler = playForesight, .chosen = true};
const Family kMagicCoatFamily{.handler = playMagicCoat, .varies = true};
const Family kMiracleEyeFamily{.handler = playMiracleEye, .chosen = true};
const Family kMeanLookFamily{.handler = playMeanLook, .chosen = true};
const Family kYawnFamily{.handler = playYawn, .chosen = true};
const Family kPerishFamily{.handler = playPerishSong, .field = true};
const Family kPsychUpFamily{.handler = playPsychUp, .chosen = true};
const Family kSwapFamily{.handler = playSwap, .chosen = true};
const Family kNaturalGiftFamily{.handler = playNaturalGift, .chosen = true, .aimed = true};
const Family kBellyDrumFamily{.handler = playBellyDrum, .user = true};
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
const std::array<std::pair<Effect, const Family *>, 231> kFamilies{{
	{Effect::PlainDamage, &kDamageFamily},
	{Effect::Trick, &kTrickFamily},  // battle-moves-2.md, Trick and Switcheroo
	{Effect::Thief, &kThiefFamily},  // battle-moves-2.md, Thief and Covet
	{Effect::PriorityDamage, &kDamageFamily},
	{Effect::NeverMiss, &kDamageFamily},
	{Effect::VitalThrow, &kDamageFamily},
	{Effect::Drain, &kDamageFamily},
	{Effect::Recoil, &kDamageFamily},
	{Effect::RapidSpin, &kDamageFamily},  // battle-moves.md, Rapid Spin
	{Effect::RecoilThird, &kDamageFamily},
	{Effect::FlareBlitz, &kDamageFamily},
	{Effect::HeadSmash, &kDamageFamily},
	{Effect::Surf, &kDamageFamily},  // battle-moves.md, Surf
	{Effect::LowerOwnDefences, &kDamageFamily},
	{Effect::Superpower, &kDamageFamily},
	{Effect::Facade, &kDamageFamily},
	{Effect::HammerArm, &kDamageFamily},  // battle-moves.md, Hammer Arm
	{Effect::CrashOnMiss, &kDamageFamily},
	{Effect::Pursuit, &kDamageFamily},
	{Effect::ParalysisChance, &kDamageFamily},
	{Effect::ConfusionChance, &kDamageFamily},
	{Effect::PoisonChance, &kDamageFamily},
	{Effect::BurnChance, &kDamageFamily},
	{Effect::FreezeChance, &kDamageFamily},
	{Effect::Thunder, &kDamageFamily},   // battle-moves.md, Thunder and Blizzard
	{Effect::Blizzard, &kDamageFamily},
	{Effect::Flail, &kDamageFamily},
	{Effect::BurnAndThaw, &kDamageFamily},
	{Effect::FlinchChance, &kDamageFamily},
	{Effect::FakeOut, &kDamageFamily},
	{Effect::Stomp, &kDamageFamily},
	{Effect::Twister, &kDamageFamily},
	{Effect::Gust, &kDamageFamily},
	{Effect::SkyUppercut, &kDamageFamily},
	{Effect::IceFang, &kDamageFamily},
	{Effect::FireFang, &kDamageFamily},
	{Effect::ThunderFang, &kDamageFamily},
	{Effect::PoisonFang, &kDamageFamily},
	{Effect::CrossPoison, &kDamageFamily},
	{Effect::BlazeKick, &kDamageFamily},
	{Effect::Trap, &kDamageFamily},
	{Effect::Whirlpool, &kDamageFamily},  // battle-moves.md, Whirlpool
	{Effect::WringOut, &kDamageFamily},  // battle-moves.md, Wring Out
	{Effect::SolarBeam, &kChargingFamily},  // battle-moves-3.md, SolarBeam
	{Effect::RazorWind, &kChargingFamily},  // battle-moves-3.md, Razor Wind, Skull Bash and Sky Attack
	{Effect::SkullBash, &kChargingFamily},
	{Effect::SkyAttack, &kChargingFamily},
	{Effect::LastResort, &kLastResortFamily},  // battle-moves.md, Last Resort
	{Effect::SpAttackFall, &kDamageFamily},  // battle-moves.md, Leaf Storm
	{Effect::LowerAttackChance, &kDamageFamily},
	{Effect::LowerDefenceChance, &kDamageFamily},
	{Effect::LowerSpeedChance, &kDamageFamily},
	{Effect::LowerSpAttackChance, &kDamageFamily},
	{Effect::LowerSpDefenceChance, &kDamageFamily},
	{Effect::LowerAccuracyChance, &kDamageFamily},
	{Effect::MultiHit, &kMultiHitFamily},
	{Effect::TripleKick, &kMultiHitFamily},
	{Effect::BeatUp, &kBeatUpFamily},  // battle-moves.md, Beat Up
	{Effect::DoubleHit, &kMultiHitFamily},
	{Effect::LevelDamage, &kFixedFamily},
	{Effect::OneHitKnockOut, &kOneHitFamily},
	{Effect::Psywave, &kFixedFamily},
	{Effect::SonicBoom, &kFixedFamily},
	{Effect::DragonRage, &kFixedFamily},
	{Effect::SuperFang, &kFixedFamily},  // battle-moves-2.md, Super Fang
	{Effect::Endeavor, &kFixedFamily},
	{Effect::Counter, &kCounterFamily},
	{Effect::MirrorCoat, &kCounterFamily},
	{Effect::MetalBurst, &kCounterFamily},  // battle-moves-2.md, Metal Burst
	{Effect::PutToSleep, &kStatusFamily},
	{Effect::Paralyse, &kStatusFamily},
	{Effect::Confuse, &kStatusFamily},
	{Effect::TeeterDance, &kTeeterFamily},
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
	{Effect::CosmicPower, &kStatFamily},  // battle-moves.md, Cosmic Power
	{Effect::CalmMind, &kStatFamily},
	{Effect::DragonDance, &kStatFamily},  // battle-moves.md, Dragon Dance
	{Effect::Captivate, &kStatFamily},
	{Effect::Bide, &kBideFamily},
	{Effect::LockOn, &kLockFamily},
	{Effect::LuckyChant, &kChantFamily},
	{Effect::Safeguard, &kSafeguardFamily},
	{Effect::Wish, &kWishFamily},  // battle-moves.md, Wish
	{Effect::Camouflage, &kCamouflageFamily},  // battle-moves.md, Camouflage
	{Effect::Present, &kPresentFamily},        // battle-moves-2.md, Present
	{Effect::Conversion2, &kConversion2Family},  // battle-moves-2.md, Conversion 2
	{Effect::Mist, &kMistFamily},
	{Effect::Tailwind, &kTailwindFamily},
	{Effect::Sandstorm, &kWeatherFamily},
	{Effect::SunnyDay, &kWeatherFamily},
	{Effect::RainDance, &kWeatherFamily},
	{Effect::Hail, &kWeatherFamily},
	{Effect::StealthRock, &kStealthRockFamily},
	{Effect::GastroAcid, &kGastroAcidFamily},    // battle-moves-4.md, Gastro Acid
	{Effect::Snatch, &kSnatchFamily},            // battle-moves-4.md, Snatch
	{Effect::Grudge, &kGrudgeFamily},            // battle-moves-4.md, Grudge
	{Effect::PsychoShift, &kPsychoShiftFamily},  // battle-moves-4.md, Psycho Shift
	{Effect::HealingWish, &kHealingWishFamily},  // battle-moves-4.md, Healing Wish
	{Effect::Spikes, &kSpikesFamily},            // battle-moves-4.md, Spikes
	{Effect::ToxicSpikes, &kToxicSpikesFamily},  // battle-moves.md, Toxic Spikes
	{Effect::FocusEnergy, &kFocusFamily},
	{Effect::Poison, &kStatusFamily},
	{Effect::Toxic, &kStatusFamily},
	{Effect::WillOWisp, &kStatusFamily},
	{Effect::Foresight, &kForesightFamily},
	{Effect::MiracleEye, &kMiracleEyeFamily},  // battle-moves-2.md, Miracle Eye
	{Effect::MagicCoat, &kMagicCoatFamily},    // battle-moves-2.md, Magic Coat
	{Effect::MeanLook, &kMeanLookFamily},
	{Effect::Yawn, &kYawnFamily},
	{Effect::PerishSong, &kPerishFamily},  // battle-moves.md, Perish Song
	{Effect::PsychUp, &kPsychUpFamily},
	{Effect::PowerSwap, &kSwapFamily},  // battle-moves.md, Power Swap and Guard Swap
	{Effect::GuardSwap, &kSwapFamily},
	{Effect::BellyDrum, &kBellyDrumFamily},  // battle-moves.md, Belly Drum
	{Effect::NaturalGift, &kNaturalGiftFamily},  // battle-moves.md, Natural Gift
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
	{Effect::FalseSwipe, &kDamageFamily},
	{Effect::Payback, &kDamageFamily},
	{Effect::BrickBreak, &kDamageFamily},
	{Effect::UTurn, &kUTurnFamily},
	{Effect::Assurance, &kDamageFamily},
	{Effect::Brine, &kDamageFamily},  // battle-moves.md, Brine
	{Effect::Spout, &kDamageFamily},  // battle-moves.md, Eruption and Water Spout
	{Effect::Punishment, &kDamageFamily},  // battle-moves.md, Punishment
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
	{Effect::Dive, &kBounceFamily},  // battle-moves-2.md, Dive
	{Effect::Fly, &kBounceFamily},  // battle-moves-2.md, Fly
	{Effect::ShadowForce, &kBounceFamily},  // battle-moves-2.md, Shadow Force
	{Effect::Refresh, &kRefreshFamily},
	{Effect::HealBell, &kHealBellFamily},
	{Effect::Embargo, &kEmbargoFamily},
	{Effect::HealBlock, &kHealBlockFamily},
	{Effect::Substitute, &kSubstituteFamily},
	{Effect::PainSplit, &kPainSplitFamily},
	{Effect::Snore, &kSnoreFamily},
	{Effect::Sketch, &kSketchFamily},
	{Effect::Acupressure, &kAcupressureFamily},
	{Effect::Feint, &kFeintFamily},
	{Effect::Protect, &kProtectFamily},
	{Effect::Taunt, &kTauntFamily},
	{Effect::Torment, &kTormentFamily},  // battle-moves.md, Torment
	{Effect::Attract, &kAttractFamily},
	{Effect::DestinyBond, &kDestinyBondFamily},
	{Effect::Curse, &kCurseFamily},
	{Effect::Spite, &kSpiteFamily},
	{Effect::Disable, &kDisableFamily},
	{Effect::Splash, &kSplashFamily},
	{Effect::Charge, &kChargeFamily},
	{Effect::Magnitude, &kMagnitudeFamily},
	{Effect::TriAttack, &kTriAttackFamily},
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
	{Effect::DreamEater, &kDreamFamily},  // battle-moves-2.md, Dream Eater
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
	{Effect::RaiseSpAttackChance, &kDamageFamily},
	{Effect::RaiseDefenceChance, &kDamageFamily},
	{Effect::HighCritical, &kDamageFamily},
	{Effect::Earthquake, &kDamageFamily},
	{Effect::Roar, &kRoarFamily},
	{Effect::BatonPass, &kBatonFamily},
}};

bool playedIn(const Move &m, bool doubles) {
	const Family *f = familyOf(m);
	return !doubles || f == nullptr || f->battles == Battles::Any;
}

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

// What a substitute keeps off (battle-moves-3.md, What a substitute keeps off); a status move and a stage move ask for
// themselves, and a hit goes to the substitute.
constexpr std::array kKeptOff{Effect::LeechSeed, Effect::Mimic,    Effect::PainSplit, Effect::MeanLook, Effect::Swagger,
                              Effect::Yawn,      Effect::Embargo,  Effect::WorrySeed};
constexpr std::array kUnmeasuredAtSubstitute{Effect::SpitUp, Effect::LastResort};

// A move a substitute keeps off: its accuracy draw, if it has one, and the pass at the end.
Result<void> playKeptOff(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (c.move.accuracy == 0) {
		return playMissed(c, Outcome::Fails);
	}
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	return playMissed(c, *hit ? Outcome::Fails : Outcome::Misses);
}

// The move's family plays it. A move a protection stops, of a family whose handler does not test it, is refused
// while another battler is protected (battle-moves.md, Protect and Detect).
Result<void> play(Context &c, const Move &m) {
	const Family *family = familyOf(m);
	if (!playedIn(m, c.state.count == kDoubleCount)) {
		return fail(std::format("battle: move of effect {} in a {} battle is not measured", m.effect,
		                        c.state.count == kDoubleCount ? "double" : "single"));
	}
	bool guarded = false;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		guarded = guarded || (b != c.who && c.turn.shielded[b]);
	}
	if (!family->aimed && (m.flags & kProtectable) != 0 && guarded) {
		return fail(std::format("battle: move of effect {} beside a protected battler is not measured", m.effect));
	}
	constexpr std::array kAtFoes{Target::Chosen, Target::Varies, Target::RandomFoe, Target::BothFoes,
	                             Target::AllOthers};
	// The user's partner only where the move can reach it: chosen as the target, or a move at every other battler.
	const auto reaches = [&](std::uint8_t b) {
		const auto t = static_cast<Target>(m.target);
		return b != c.who && (b % kSides != c.who % kSides || t == Target::AllOthers ||
		                      (t == Target::Chosen && b == c.choice.target));
	};
	bool foeAloft = false;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		foeAloft = foeAloft || (reaches(b) && hiddenAway(c.state.battlers[b], c.data));
	}
	const bool tests = family == &kDamageFamily || family == &kBounceFamily || family == &kStatFamily ||
	                   family == &kMultiHitFamily || family == &kRolloutFamily || family == &kUTurnFamily ||
	                   family == &kChargingFamily ||  // their handlers ask `aloft`
	                   (family == &kForeseeFamily && c.state.count == kSides);  // its landing asks `hiddenAway`
	if (foeAloft && !tests && std::ranges::contains(kAtFoes, static_cast<Target>(m.target))) {
		// Another status move misses as it would fail, and so do these; the rest are not measured (battle-moves-2.md, What
		// misses a hidden battler).
		constexpr std::array kMissing{Effect::LevelDamage, Effect::SuperFang, Effect::OneHitKnockOut, Effect::Counter};
		const bool status = m.kind == MoveKind::Status && m.target == Target::Chosen && m.effect != Effect::Memento;
		if (c.state.count == kDoubleCount || !(status || std::ranges::contains(kMissing, static_cast<Effect>(m.effect)))) {
			return fail(std::format("battle: move of effect {} at a hidden battler is not measured", m.effect));
		}
		if (unguarded(c, aimAt(c.state, c.who, c.choice.target))) {
			return fail("battle: No Guard at a hidden battler is not measured");
		}
		if (m.accuracy != 0) {
			(void)c.state.rng.next();  // the accuracy draw is made
		}
		return playMissed(c);
	}
	// Magic Coat's bounce is not measured (battle-moves-2.md, Magic Coat).
	// Where the move goes is not asked of aimAt, which may draw: a move that may leave its chosen target counts at each.
	const bool sure = m.target == raw(Target::Chosen) && standing(c.state, c.choice.target) &&
	                  c.state.followed[(c.who + 1u) % kSides] == kNoBattler;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		const bool meant = !sure || b == c.choice.target;
		if (b % kSides != c.who % kSides && meant && c.turn.coated[b] && (m.flags & kBounceable) != 0) {
			return fail("battle: a move Magic Coat bounces is not measured");
		}
	}
	if (const auto by = snatcherOf(c); by) {
		return playSnatched(c, *by);
	}
	// Miracle Eye's mark lets a Psychic move reach a Dark type: not measured (battle-moves-2.md, Miracle Eye).
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		const Battler &x = c.state.battlers[b];
		const bool dark = x.types[0] == Type::Dark || x.types[1] == Type::Dark;
		if (b != c.who && (x.moveEffects & kMiracleEyed) != 0 && dark && m.type == Type::Psychic) {
			return fail("battle: a Psychic move beside a Dark battler marked by Miracle Eye is not measured");
		}
	}
	// Scrappy lets Normal and Fighting moves reach a Ghost, as Foresight's mark does; only its absence is
	// measured (battle.md, Abilities).
	const Battler &user = c.state.battlers[c.who];
	bool ghostFoe = false;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		ghostFoe = ghostFoe || (b != c.who && ghostly(c.state.battlers[b]));
	}
	const bool scrappyType = m.type == Type::Normal || m.type == Type::Fighting;
	if (user.ability == Ability::Scrappy && ghostFoe && scrappyType) {
		return fail("battle: Scrappy's Normal or Fighting move beside a Ghost is not measured");
	}
	if (std::ranges::contains(kKeptOff, static_cast<Effect>(m.effect))) {
		// Aimed once: a chosen target that is down takes a draw, and the handler asks again.
		c.choice.target = aimAt(c.state, c.who, c.choice.target);
		if (behindSubstitute(c.state, c.who, c.choice.target)) {
			return playKeptOff(c);
		}
	}
	bool walled = false;
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		walled = walled || behindSubstitute(c.state, c.who, b);
	}
	const bool cursing = m.effect == Effect::Curse && ghostly(c.state.battlers[c.who]);
	if (walled && (cursing || std::ranges::contains(kUnmeasuredAtSubstitute, static_cast<Effect>(m.effect)))) {
		return fail(std::format("battle: move of effect {} beside a substitute is not measured", m.effect));
	}
	if (auto r = family->handler(c); !r) {
		return r;
	}
	// A bonded foe knocked out by a path that does not go through fainted() would miss its bond.
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		const Battler &other = c.state.battlers[b];
		if (b != c.who && other.hp == 0 && (other.condition & kDestinyBond) != 0) {
			return fail(std::format("battle: Destiny Bond's holder knocked out by effect {} is not measured", m.effect));
		}
	}
	return {};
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

// Whether a Truant battler loafs this turn: the turn's parity differs from its entry turn's (battle.md,
// Truant). One on the field from the battle's start acts on even turns.
bool loafs(const BattleState &s, std::uint8_t who) {
	constexpr std::uint32_t kParity = 1;
	return s.battlers[who].ability == raw(Ability::Truant) && (s.turns & kParity) != ((s.arrived[who] + (s.cameInTurn[who] ? 1u : 0u)) & kParity);
}

// The before-move hooks, in the game's order (battle.md, Freeze; Flinching; Sleep; Confusion; Paralysis;
// Infatuation): false when
// the battler does not move. A battler that does not move uses no PP.
Result<bool> beforeMove(BattleState &s, std::uint8_t who, std::uint16_t id, const Data &data, Turn &turn) {
	const Move &m = data.moves[id];
	Battler &self = s.battlers[who];
	self.moveEffects &= ~kGrudging;
	self.condition &= ~kDestinyBond;  // the bond ends as its holder acts, before any check (battle-moves.md, Destiny Bond)
	const auto told = [&](Halt::Kind kind, std::uint16_t hp = 0, std::uint8_t other = kNoBattler) {
		turn.halts.push_back({.kind = kind, .battler = who, .before = turn.actions.size(), .move = id, .hp = hp, .other = other});
	};
	const bool confused = (self.condition & kConfusionTurns) != 0, biding = (self.condition & kBideTurns) != 0;
	if (biding && (confused || (self.status & (kSleepTurns | kFreezeBit)) != 0)) {
		return fail(std::format("battle: Bide's turns of battler {} confused, asleep or frozen are not measured", who));
	}
	// Truant: after the sleep and freeze checks, before the rest; a loaf takes the action with no draw and no PP
	// (battle.md, Abilities).
	if (self.ability == raw(Ability::Truant)) {
		constexpr std::uint32_t kLocks = kBideLock | kBideTurns | kRampageTurns | kUproarTurns | kRecharging;
		if (s.arrived[who] != 0 && !s.cameInTurn[who]) {
			return fail(std::format("battle: Truant on battler {}, sent in during the battle, is not measured", who));
		}
		if (loafs(s, who) && ((self.status & (kSleepTurns | kFreezeBit)) != 0 || (self.condition & kLocks) != 0 ||
		                      s.rolls[who] != 0)) {
			return fail(std::format("battle: Truant's loaf of battler {} asleep, frozen or in a move's lock is not "
			                        "measured", who));
		}
		if (loafs(s, who)) {
			turn.loafed[who] = true;
			told(Halt::Kind::Loafs);
			return false;
		}
	}
	// The recharge comes after the sleep and freeze checks and before the others, and spends the action with no draw;
	// asleep or frozen the mark would wait for the turn's end (battle-moves.md, Recharge).
	if ((self.condition & kRecharging) != 0) {
		if ((self.status & (kSleepTurns | kFreezeBit)) != 0) {
			return fail(std::format("battle: battler {} recharging while asleep or frozen is not measured", who));
		}
		self.condition &= ~kRecharging;
		turn.recharged[who] = true;
		told(Halt::Kind::Recharges);
		return false;
	}
	if (const Frost frost = frostOf(s.rng, self, m); frost != Frost::None) {  // before a flinch (battle.md, Freeze)
		told(frost == Frost::Stays ? Halt::Kind::Frozen : frost == Frost::Thaws ? Halt::Kind::Thaws : Halt::Kind::Melts);
		if (frost == Frost::Stays) {
			turn.frozen[who] = true;
			return false;
		}
	}
	// Burn, poison and paralysis play no part before the flinch, nor confusion; sleep does (battle.md, Flinching).
	const auto flinches = [&] {
		if (!turn.flinched[who]) {
			return false;
		}
		told(Halt::Kind::Flinches);
		self.condition &= ~(kBideLock | kBideTurns);  // a flinch ends Bide (battle-moves.md, Bide)
		// Steadfast: a Speed stage up after the flinch, with no draw (battle.md, Abilities)
		if (self.ability == raw(Ability::Steadfast) && self.stages[Speed] < kMaxStage) {
			++self.stages[Speed];
		}
		return true;
	};
	if ((self.status & kSleepTurns) == 0 && flinches()) {
		return false;
	}
	// Snore is used through sleep (battle-moves.md, Snore).
	if ((self.status & kSleepTurns) != 0 && keptAwake(s, self)) {
		self.status &= ~kSleepTurns;  // battle-moves-3.md, Uproar
		told(Halt::Kind::Roused);
	}
	if (const bool slept = (self.status & kSleepTurns) != 0, still = sleeps(self); slept) {
		told(still ? Halt::Kind::Sleeps : Halt::Kind::Wakes);
		if (still && m.effect != raw(Effect::Snore)) {
			turn.slept[who] = true;
			return false;
		}
	}
	if (flinches()) {
		return false;
	}
	// Disable's bar, then Taunt's: after a flinch and sleep, before confusion (battle.md: Disable; Taunt).
	if (s.disabled[who] != 0 && s.disabled[who] == id) {
		turn.barred[who] = true;
		told(Halt::Kind::Disabled);
		return false;
	}
	if (s.taunted[who] != 0 && m.power == 0) {
		turn.barred[who] = true;
		told(Halt::Kind::Taunted);
		return false;
	}
	if (healBarred(self, id)) {  // battle-moves-2.md, Heal Block: its place among the bars is a guess
		turn.barred[who] = true;
		told(Halt::Kind::HealBlocked);
		return false;
	}
	auto hurt = hurtsItself(s.rng, self, data.types);
	if (!hurt) {
		return std::unexpected(hurt.error());
	}
	turn.hurtItself[who] = *hurt;
	if (confused) {
		told((self.condition & kConfusionTurns) != 0 ? Halt::Kind::Dazed : Halt::Kind::ClearsUp);
	}
	if (*hurt) {
		told(Halt::Kind::HurtsItself, self.hp);
	}
	if (*hurt && self.hp == 0) {
		if (auto r = knockedOut(s, who, data, turn); !r) {
			return std::unexpected(r.error());
		}
		return false;
	}
	if (*hurt || cannotMove(s.rng, self)) {
		turn.fullyParalysed[who] = !*hurt;
		if (!*hurt) {
			told(Halt::Kind::Paralysed);
		}
		self.condition &= ~(kBideLock | kBideTurns);  // full paralysis ends Bide (battle-moves.md, Bide)
		return false;
	}
	// Infatuation's draw, after paralysis's: half the time the move is stopped (battle.md, Infatuation).
	if (const std::uint32_t loved = self.condition & kInfatuation; loved != 0) {
		told(Halt::Kind::InLove, 0, static_cast<std::uint8_t>(std::countr_zero(loved / kInfatuatedBy)));
		if ((s.rng.next() & kInfatuationGoes) == 0) {
			turn.infatuated[who] = true;
			told(Halt::Kind::HeldByLove);
			self.condition &= ~(kBideLock | kBideTurns);  // as full paralysis, it ends Bide
			return false;
		}
	}
	return true;
}

}  // namespace pt::sim::battle
