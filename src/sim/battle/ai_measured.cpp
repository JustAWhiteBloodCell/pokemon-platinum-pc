// Trainer AI: the scoring's state and which moves and stat moves the scoring measures (battle.md, The
// enemy's choice).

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

// The abilities flag 0 reads against sleep and Thunder Wave, which the engine refuses (battle.md, Sleep).
constexpr std::array<Ability, 6> kStatusBlocks{Ability::Insomnia,   Ability::VitalSpirit, Ability::Limber,
                                                   Ability::VoltAbsorb, Ability::MotorDrive,  Ability::MagicGuard};

std::uint32_t hpPercent(const Battler &b) {
	return b.hp * kPercent / b.maxHp;
}

// Whether the AI's scoring of move `m` at `target` is measured (battle.md, The enemy's choice); refused by name if
// not.
// A battler's speed as the AI's compare reads it: doubled while Tailwind blows on its side (battle-moves.md,
// Tailwind).
std::uint32_t aiSpeed(const Battler &b, bool wind) {
	return wind ? orderSpeed(b) * kTailwindFactor : orderSpeed(b);
}

// The effects the AI is measured with only under flags 0, 1, 5 and 7 (battle.md: Lucky Chant; Lock-On; Brave Bird;
// Double Hit; Magnet Rise; Gyro Ball; battle-moves.md, Flail and Reversal).
constexpr std::array kChantFlagsOnly{Effect::LockOn,
                                     Effect::Haze,
                                     Effect::MagnetRise, Effect::VitalThrow, Effect::BeatUp};
// The effects the AI is measured with only under flags 0, 1 and 7: flag 2 changes their scores in ways not measured and
// flag 3 draws for them (battle.md: Minimize; Wake-Up Slap; Feint; battle-moves.md, Rest; Attract; Destiny Bond).
constexpr std::array kBasicFlagsOnly{Effect::Attract, Effect::DestinyBond,
                                     Effect::Roost, Effect::Acupressure,
                                     Effect::Splash, Effect::Charge, Effect::Encore,
                                     Effect::Thief,
                                     Effect::Assist,
                                     Effect::Return,
                                     Effect::KnockOff,
                                     Effect::Chatter,
                                     Effect::Tailwind};
// Mud Sport, AncientPower, Metal Claw, Low Kick and Follow Me are measured under flags 0, 1, 2, 3 and 7
// (battle-moves.md, Mud Sport; AncientPower; Metal Claw; Low Kick and Grass Knot; Follow Me).
constexpr std::uint32_t kSportFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) |
                                      aiFlag::mask(aiFlag::Bit::Expert) | aiFlag::mask(aiFlag::Bit::Setup) |
                                      aiFlag::mask(aiFlag::Bit::Strongest);
constexpr std::uint32_t kBasicFlags =
	aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) | aiFlag::mask(aiFlag::Bit::Strongest);
// Aqua Ring is measured under flags 0, 1, 3 and 7: flag 2's draw is not (battle-moves.md, Aqua Ring).
constexpr std::uint32_t kRingFlags = kBasicFlags | aiFlag::mask(aiFlag::Bit::Setup);
// The flags each of these effects is measured under (battle.md: Mud Sport; Follow Me; AncientPower; Metal Claw; Low
// Kick and Grass Knot; Aqua Ring).
// Gravity is measured under flags 0, 1, 2 and 7 (battle-moves.md, Gravity).
constexpr std::uint32_t kGravityFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) |
                                        aiFlag::mask(aiFlag::Bit::Expert) | aiFlag::mask(aiFlag::Bit::Strongest);
// Magnitude, Yawn, Psych Up, Fling and Recycle are measured under flags 0, 1, 2 and 7 (battle-moves.md,
// Magnitude; Yawn; Psych Up; Fling; Recycle).
constexpr std::uint32_t kMagnitudeFlags = kBasicFlags | aiFlag::mask(aiFlag::Bit::Expert);
// The one-hit knock-outs are measured under flags 0, 1, 2, 4, 5 and 7 (battle-moves.md, Horn Drill).
constexpr std::uint32_t kKnockOutFlags = aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert) |
                                         aiFlag::mask(aiFlag::Bit::Flag4);
constexpr std::uint16_t kGuillotine = 12;
constexpr std::uint32_t kChantExpertFlags = aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert);
constexpr std::array<std::pair<Effect, std::uint32_t>, 102> kMeasuredFlags{{
	{Effect::DreamEater, kMagnitudeFlags},  // battle-moves-2.md, Dream Eater
	{Effect::HealBell, kMagnitudeFlags},  // battle-doubles.md, Heal Bell: no block under flags 0, 1, 2 and 7
	{Effect::UTurn, kChantExpertFlags},  // battle-moves.md, U-turn
	{Effect::Rest, kChantExpertFlags},   // battle-moves.md, Rest
	{Effect::Endure, kChantExpertFlags},  // battle-moves.md, Endure
	{Effect::Frustration, kChantExpertFlags},  // battle-moves.md, Frustration and Return: no flag 2 block
	// Wish: no block under flags 0, 1 and 2 (battle-moves.md, Wish).
	{Effect::Wish, aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) |
	                   aiFlag::mask(aiFlag::Bit::Expert)},
	// These five: battle-moves.md, Flag 2's simple blocks.
	{Effect::Teleport, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},
	{Effect::Imprison, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},
	{Effect::Poison, kMagnitudeFlags},
	{Effect::FakeOut, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},
	{Effect::Safeguard, kMagnitudeFlags},
	// battle-moves.md, Flag 2's raises; battle.md, Flag 3
	{Effect::Reflect, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Setup)},
	{Effect::LightScreen, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Setup)},
	{Effect::Taunt, kChantExpertFlags},  // battle-moves.md, Taunt: no flag 2 or 5 block
	{Effect::Embargo, kMagnitudeFlags},  // battle-moves.md, Embargo
	{Effect::Tickle, kMagnitudeFlags},  // battle-moves.md, Tickle: flag 2 as for a Defense drop
	{Effect::Uproar, kMagnitudeFlags},  // battle-moves.md, Uproar: no flag 2 block
	{Effect::Protect, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Protect and Detect
	{Effect::Revenge, kChantExpertFlags},  // battle-moves.md, Revenge and Avalanche
	{Effect::Payback, kMagnitudeFlags},  // battle-moves.md, Payback
	{Effect::Disable, kMagnitudeFlags},       // battle-moves.md, Disable
	{Effect::RecoilThird, kChantExpertFlags},  // battle-moves.md, Brave Bird
	{Effect::FutureSight, kChantExpertFlags},  // battle-moves.md, Future Sight: flag 2 has no block
	{Effect::Feint, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Feint
	{Effect::Mist, kChantExpertFlags},         // battle-moves.md, Mist: flags 1 and 2 have no block
	{Effect::Selfdestruct, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},   // battle-moves.md, Self-Destruct
	{Effect::MeanLook, kChantExpertFlags},     // battle-moves.md, Mean Look
	{Effect::FocusEnergy, kChantExpertFlags},  // battle-moves.md, Focus Energy, Poison Gas and Fake Out
	{Effect::GyroBall, kChantExpertFlags},     // battle-moves.md, Gyro Ball: flag 2's block is empty
	{Effect::Endeavor, kMagnitudeFlags},      // battle-moves.md, Endeavor
	{Effect::PainSplit, kMagnitudeFlags},     // battle-moves.md, Pain Split
	{Effect::Minimize, kMagnitudeFlags},      // battle-moves.md, Double Team: flag 2 as Double Team
	{Effect::Curse, kMagnitudeFlags},         // battle-moves.md, Curse
	{Effect::SpitUp, kMagnitudeFlags},        // battle-moves.md, Stockpile, Spit Up and Swallow
	{Effect::Stockpile, kMagnitudeFlags},     // the same: no flag 2 block
	{Effect::Swallow, kMagnitudeFlags},       // the same: flag 2 as Recover
	{Effect::Spite, kMagnitudeFlags},         // battle-moves.md, Spite: no flag 2 block
	{Effect::Dig, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},     // battle-moves.md, Dig
	{Effect::Bounce, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // the same
	{Effect::Dive, aiFlag::kChantFlags},  // battle-moves-2.md, Dive: flag 2's block not read
	{Effect::Toxic, kMagnitudeFlags},      // battle-moves.md, Toxic
	{Effect::LeechSeed, kMagnitudeFlags},  // battle-moves.md, Leech Seed
	{Effect::LowerOwnDefences, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // Close Combat
	{Effect::HammerArm, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Hammer Arm
	{Effect::PowerSwap, kMagnitudeFlags},  // battle-moves.md, Power Swap and Guard Swap
	{Effect::GuardSwap, kMagnitudeFlags},
	{Effect::BellyDrum, kMagnitudeFlags},  // battle-moves.md, Belly Drum
	{Effect::OneHitKnockOut, kKnockOutFlags},  // battle-moves.md, Horn Drill
	{Effect::NaturalGift, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Natural Gift
	{Effect::Pursuit, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Pursuit
	{Effect::Swagger, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Swagger
	{Effect::Recharge, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Hyper Beam
	{Effect::NeverMiss, aiFlag::kChantFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Swift
	{Effect::Refresh, kMagnitudeFlags},  // battle-moves.md, Refresh
	{Effect::Recover, kMagnitudeFlags},  // battle-moves.md, Recover
	{Effect::MorningSun, kMagnitudeFlags},  // battle-moves.md, Morning Sun
	{Effect::Fling, kMagnitudeFlags},    // battle-moves.md, Fling
	{Effect::Recycle, kMagnitudeFlags},  // battle-moves.md, Recycle
	{Effect::Yawn, kMagnitudeFlags},     // battle-moves.md, Yawn
	{Effect::PsychUp, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Psych Up
	{Effect::MudSport, kSportFlags | aiFlag::mask(aiFlag::Bit::Status)},  // and flag 5's general draw
	{Effect::WaterSport, kSportFlags},
	{Effect::Metronome, kSportFlags},
	{Effect::FollowMe, kSportFlags},
	{Effect::RaiseAllChance, kSportFlags},
	{Effect::RaiseAttackChance, kSportFlags},
	{Effect::RaiseDefenceChance, kSportFlags},
	{Effect::Rampage, kSportFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Petal Dance
	{Effect::RolePlay, kSportFlags},  // battle-moves.md, Role Play
	{Effect::WeightPower, kSportFlags | aiFlag::mask(aiFlag::Bit::Status)},
	// Aqua Ring: flag 2 draws for it (battle-moves.md, Aqua Ring); Jump Kick: flag 2 has no block (battle-moves.md,
	// Jump Kick and Hi Jump Kick).
	{Effect::AquaRing, kRingFlags | aiFlag::mask(aiFlag::Bit::Expert)},
	{Effect::CrashOnMiss, kChantExpertFlags},
	// Ingrain and Double Hit: no flag 2 block (battle-moves.md, Ingrain; Double Hit).
	{Effect::Ingrain, kRingFlags | aiFlag::mask(aiFlag::Bit::Expert)},
	{Effect::DoubleHit, kChantExpertFlags},
	{Effect::Assurance, kMagnitudeFlags},  // battle-moves.md, Assurance
	{Effect::BugBite, kMagnitudeFlags},    // battle-moves.md, Bug Bite and Pluck
	{Effect::Rollout, kChantExpertFlags},  // battle-moves.md, Rollout: no block under flags 2 and 5
	{Effect::Gravity, kGravityFlags},
	{Effect::WakeUpSlap, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Wake-Up Slap
	{Effect::HelpingHand, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Helping Hand
	{Effect::FalseSwipe, kChantExpertFlags},  // battle-moves.md, False Swipe: flag 2's general terms
	{Effect::LuckyChant, kChantExpertFlags},  // battle.md, Lucky Chant: flag 2's block
	{Effect::MiracleEye, kChantExpertFlags},  // battle-moves-2.md, Miracle Eye
	{Effect::WorrySeed, kChantExpertFlags},   // battle-moves-2.md, Worry Seed
	{Effect::Foresight, kChantExpertFlags},   // battle-moves-2.md, Foresight: flag 2's block
	{Effect::FuryCutter, kMagnitudeFlags},    // battle-moves-2.md, Fury Cutter: no block under flag 2
	{Effect::Flail, kChantExpertFlags},       // battle-moves.md, Flail and Reversal: flag 2's block
	{Effect::Copycat, kBasicFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Copycat: flag 5's draw
	{Effect::MetalBurst, kMagnitudeFlags},  // battle-moves-2.md, Metal Burst
	{Effect::Conversion2, kMagnitudeFlags},  // battle-moves-2.md, Conversion 2: no block
	{Effect::Magnitude, kMagnitudeFlags | aiFlag::mask(aiFlag::Bit::Status)},
	{Effect::Mimic, kSportFlags},
	{Effect::Sandstorm, kSportFlags | aiFlag::mask(aiFlag::Bit::Status)},  // battle-moves.md, Sandstorm
	{Effect::SunnyDay, kSportFlags},  // battle-moves.md, Sunny Day
	{Effect::RainDance, kSportFlags},  // battle-moves.md, Rain Dance and Hail
	{Effect::Hail, kSportFlags},
	{Effect::StealthRock, kSportFlags},  // battle-moves.md, Stealth Rock
	{Effect::ToxicSpikes, kSportFlags},  // battle-moves.md, Toxic Spikes
	// battle-moves.md, Roar and Whirlwind: flag 5's is the status moves' own
	{Effect::Roar, kRingFlags | aiFlag::mask(aiFlag::Bit::Expert) | aiFlag::mask(aiFlag::Bit::Status)},
	// Sucker Punch under flags 0 and 7: flags 1 and 2 have draws of their own for it (battle-moves.md, Sucker
	// Punch).
	// battle-moves.md, Baton Pass: flag 2 draws for it; flag 5 has a test of its own
	{Effect::BatonPass, kRingFlags | aiFlag::mask(aiFlag::Bit::Expert)},  // battle-moves.md, Baton Pass
	{Effect::SuckerPunch, kChantExpertFlags},
}};
// The status moves flag 0 may read Safeguard for, not measured at a side under it (battle-moves.md,
// Safeguard).
constexpr std::array kGuardUnmeasured{Effect::PutToSleep, Effect::Paralyse, Effect::Poison, Effect::Toxic,
                                      Effect::Yawn};
// The status moves the AI is measured with (battle.md, The enemy's choice).
constexpr std::array kStatusMeasured{Effect::HealBell, Effect::Attract, Effect::DestinyBond, Effect::Confuse, Effect::Swagger, Effect::PutToSleep, Effect::Paralyse,
                                     Effect::Bide, Effect::SuperFang, Effect::Wish, Effect::LuckyChant, Effect::LockOn, Effect::Teleport,
                                     Effect::Embargo, Effect::Foresight, Effect::MeanLook, Effect::Haze,
                                     Effect::Imprison, Effect::MiracleEye, Effect::Conversion2,
                                     Effect::MagnetRise, Effect::FocusEnergy, Effect::Poison,
                                     Effect::MudSport, Effect::WaterSport, Effect::AquaRing, Effect::FollowMe,
                                     Effect::Ingrain, Effect::Yawn, Effect::PsychUp, Effect::Fling, Effect::PerishSong,
                                     Effect::PowerSwap, Effect::GuardSwap, Effect::BellyDrum,
                                     Effect::Torment, Effect::Recycle, Effect::Memento,
                                     Effect::Metronome, Effect::Reflect, Effect::LightScreen,
                                     Effect::MorningSun, Effect::Recover, Effect::Roost, Effect::Refresh,
                                     Effect::Rest, Effect::Mist,
                                     Effect::Acupressure, Effect::Gravity, Effect::Mimic, Effect::Toxic,
                                     Effect::WillOWisp, Effect::Safeguard, Effect::Protect, Effect::Taunt,
                                     Effect::Curse, Effect::Spite, Effect::Splash, Effect::Charge,
                                     Effect::Endeavor, Effect::PainSplit,
                                     Effect::Encore, Effect::Endure, Effect::LeechSeed,
                                     Effect::Copycat, Effect::Stockpile, Effect::Swallow, Effect::Disable,
                                     Effect::Assist, Effect::MirrorMove,
                                     Effect::WorrySeed, Effect::RolePlay, Effect::HelpingHand,
                                     Effect::Tailwind,
                                     Effect::Sandstorm, Effect::StealthRock, Effect::SunnyDay,
                                     Effect::ToxicSpikes,
                                     Effect::RainDance, Effect::Hail, Effect::Roar,
                                     Effect::BatonPass};

Result<void> measured(const Battler &self, const Battler &target, std::uint16_t id, const Move &m, std::uint32_t flags,
                      const Data &data, const Lasting &lasting) {
	const bool targetGuarded = lasting.targetGuarded;
	if (self.ability == Ability::Scrappy && ghostly(target)) {
		return fail("battle: the trainer AI with Scrappy at a Ghost is not measured");
	}
	if (((self.condition | target.condition) & kSubstitute) != 0) {
		return fail("battle: the trainer AI beside a substitute is not measured");
	}
	// Flag 1 at a target four times weak to the move's type (battle.md: Sandstorm; Sunny Day).
	const bool typedStatus = weatherSetBy(m.effect) != Weather::None || m.effect == Effect::StealthRock ||
	                         m.effect == Effect::AquaRing;
	if (typedStatus && aiFlag::has(flags, aiFlag::Bit::Attack) &&
	    typeScore(m.type, target.types, data.types, kNeutralScore) == kFourTimesScore) {
		return fail("battle: trainer AI flag 1 with a typed status move at a target four times weak to its "
		            "type is not measured");
	}
	// The weather moves' flags have terms for the AI's own abilities that work in the weather; flag 0 skips
	// its tests for some (battle-moves.md, Sunny Day; Rain Dance and Hail).
	// Flag 0 alone with Rain Dance by a Swift Swim holder is measured (battle-moves.md, Rain Dance and Hail).
	const bool rainSkip = m.effect == Effect::RainDance && self.ability == Ability::SwiftSwim &&
	                      (flags & ~aiFlag::mask(aiFlag::Bit::Basic)) == 0;
	// Flower Gift's with Sunny Day and Snow Cloak's with Hail under flags 0 to 2 (battle-moves-2.md, Flower Gift; Snow
	// Cloak).
	const bool ownSkip = ((m.effect == Effect::SunnyDay && self.ability == Ability::FlowerGift) ||
	                      (m.effect == Effect::Hail && self.ability == Ability::SnowCloak)) &&
	                     (flags & ~kMagnitudeFlags) == 0;
	if (const Weather w = weatherSetBy(m.effect);
	    w != Weather::None && weatherAbility(w, self.ability) && !rainSkip && !ownSkip) {
		return fail(std::format("battle: the trainer AI's move of effect {} with ability {} is not measured",
		                        m.effect, self.ability));
	}
	const std::uint16_t e = m.effect;
	// Flag 0 reads Safeguard for confusion and Will-O-Wisp; for the other status moves it is not measured (battle.md,
	// Safeguard).
	if (targetGuarded && std::ranges::find(kGuardUnmeasured, static_cast<Effect>(e)) != kGuardUnmeasured.end()) {
		return fail(std::format("battle: the trainer AI with effect {} at a side under Safeguard is not measured", e));
	}
	const bool unmeasuredStatus = !aiDamaging(m) && !statChange(m) &&
	                              std::ranges::find(kStatusMeasured, static_cast<Effect>(e)) == kStatusMeasured.end();
	if (unmeasuredStatus) {
		return fail(std::format("battle: the trainer AI with a move of effect {} is not measured", e));
	}
	if (m.type == Type::Electric && aiDamaging(m) &&
	    (target.ability == Ability::VoltAbsorb || target.ability == Ability::MotorDrive)) {
		return fail(std::format("battle: the trainer AI with an Electric move at ability {} is not measured",
		                        target.ability));
	}
	// Flag 0's -10 at a Wonder Guard target the move is not super effective at (battle-moves.md, Magnitude;
	// Endeavor).
	if ((e == Effect::Magnitude || e == Effect::Endeavor || e == Effect::HiddenPower || e == Effect::Return ||
	     e == Effect::Frustration) &&
	    target.ability == Ability::WonderGuard) {
		return fail(std::format("battle: the trainer AI with effect {} at Wonder Guard is not measured", e));
	}
	// Filter and Solid Rock lower a super-effective hit's damage; whether the AI's estimate counts them is
	// not measured (battle.md, Abilities).
	if (aiDamaging(m) && (target.ability == Ability::Filter || target.ability == Ability::SolidRock)) {
		return fail("battle: the trainer AI's damaging move at Filter or Solid Rock is not measured");
	}
	// Flag 3 neither scores nor draws for an effect outside its list (battle.md, Flag 3).
	if (!setupListed(e)) {
		flags &= ~aiFlag::mask(aiFlag::Bit::Setup);
	}
	// Nor flag 4 for an effect outside its list (battle.md, Flag 4).
	if (!riskyListed(e)) {
		flags &= ~aiFlag::mask(aiFlag::Bit::Flag4);
	}
	if (std::ranges::any_of(kChantFlagsOnly, [&](Effect only) { return e == only; }) &&
	    (flags & ~aiFlag::kChantFlags) != 0) {
		return fail(std::format("battle: the trainer AI with a move of effect {} under flags past 0, 1, 5 and 7 is not "
		                        "measured",
		                        e));
	}
	if (std::ranges::find(kBasicFlagsOnly, static_cast<Effect>(e)) != kBasicFlagsOnly.end() &&
	    (flags & ~kBasicFlags) != 0) {
		return fail(std::format("battle: the trainer AI with a move of effect {} under flags past 0, 1 and 7 is not "
		                        "measured",
		                        e));
	}
	if (const auto limit = std::ranges::find(kMeasuredFlags, static_cast<Effect>(e), &std::pair<Effect, std::uint32_t>::first);
	    limit != kMeasuredFlags.end() && (flags & ~limit->second) != 0) {
		return fail(std::format("battle: the trainer AI with a move of effect {} under flags {:#x} is not measured", e,
		                        flags));
	}
	if ((e == Effect::Poison || e == Effect::Toxic) &&
	    (target.ability == Ability::Immunity || target.ability == Ability::MagicGuard ||
	     target.ability == Ability::PoisonHeal || target.ability == Ability::LeafGuard ||
	     target.ability == Ability::Hydration)) {
		return fail(std::format("battle: the trainer AI with a poison move at ability {} is not measured",
		                        target.ability));
	}
	// Will-O-Wisp: flag 0's -10 at Water Veil or Magic Guard, and flag 1's draw at a target 4 times weak to Fire
	// (battle-moves.md, Will-O-Wisp).
	if (e == Effect::WillOWisp &&
	    (target.ability == Ability::WaterVeil || target.ability == Ability::MagicGuard ||
	     (aiFlag::has(flags, aiFlag::Bit::Attack) &&
	      typeScore(m.type, target.types, data.types, kNeutralScore) == kFourTimesScore))) {
		return fail(std::format("battle: the trainer AI with Will-O-Wisp at ability {} or a target 4 times weak to "
		                        "Fire is not measured", target.ability));
	}
	// Flag 2 reads infatuation, of either, for some effects (battle.md, Infatuation): not measured.
	const bool infatuation = ((self.condition | target.condition) & kInfatuation) != 0;
	if (aiFlag::has(flags, aiFlag::Bit::Expert) && infatuation) {
		return fail("battle: the trainer AI under flag 2 beside infatuation is not measured");
	}
	// Leech Seed: flag 0's -10 at Magic Guard (battle-moves.md, Leech Seed).
	if (e == Effect::LeechSeed && target.ability == Ability::MagicGuard) {
		return fail("battle: the trainer AI with Leech Seed at Magic Guard is not measured");
	}
	// Curse: flag 0's tests with Simple, and its -10 at Magic Guard for a Ghost (battle-moves.md, Curse).
	if (e == Effect::Curse && (self.ability == Ability::Simple || target.ability == Ability::MagicGuard)) {
		return fail("battle: the trainer AI with Curse beside Simple or Magic Guard is not measured");
	}
	// Flag 1's draw for Reversal at a target 4 times weak to it, and for Detect (battle-moves.md, Flail and
	// Reversal; Protect and Detect).
	if ((e == Effect::Flail || e == Effect::Protect) && aiFlag::has(flags, aiFlag::Bit::Attack) &&
	    typeScore(m.type, target.types, data.types, kNeutralScore) == kFourTimesScore) {
		return fail("battle: the trainer AI with Reversal or Detect at a target 4 times weak to it is not measured");
	}
	// The estimate's power for Eruption and Water Spout, and flag 2's block for them, are not walked
	// (battle-moves.md, Eruption and Water Spout).
	if (e == Effect::Spout) {
		return fail("battle: the trainer AI with Eruption or Water Spout is not measured");
	}
	// Flag 0 tests the immunity for Horn Drill and Fissure only: Guillotine's at a type it cannot touch is not
	// measured (battle-moves.md, Horn Drill).
	if (e == Effect::OneHitKnockOut && id == kGuillotine && untouched(m, target, data.types)) {
		return fail("battle: the trainer AI with Guillotine at a type it cannot touch is not measured");
	}
	if (e == Effect::DreamEater && untouched(m, target, data.types)) {
		return fail("battle: the trainer AI with Dream Eater at a type it cannot touch is not measured");
	}
	constexpr std::uint32_t kPsywaveFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Expert);
	if (e == Effect::Psywave && ((flags & ~kPsywaveFlags) != 0 || self.ability == Ability::MoldBreaker)) {
		return fail("battle: the trainer AI with Psywave under flags past 0 and 2, or with Mold Breaker, is not "
		            "measured");
	}
	if (e == Effect::LevelDamage && id != MoveId::SeismicToss && id != MoveId::NightShade) {
		return fail(std::format("battle: the trainer AI with move {} of effect 87 is not measured", id));
	}
	if (e == Effect::SonicBoom && id != MoveId::SonicBoom) {
		return fail(std::format("battle: the trainer AI with move {} of effect 130 is not measured", id));
	}
	// The game's AI turns from Destiny Bond while its bond holds, by a rule not yet read (battle-moves.md, Destiny Bond).
	if (e == Effect::DestinyBond && (self.condition & kDestinyBond) != 0) {
		return fail("battle: the trainer AI with Destiny Bond while bonded is not measured");
	}
	if (e == Effect::MultiHit && self.ability == Ability::SkillLink) {
		return fail("battle: the trainer AI with Skill Link and a multi-hit move is not measured");
	}
	if (((e == Effect::MultiHit || e == Effect::DoubleHit) && untouched(m, target, data.types)) ||
	    ((e == Effect::MultiHit || e == Effect::DoubleHit || fixedAmount(m)) &&
	     target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with a multi-hit or level-damage move at a target it cannot touch, or at "
		            "Wonder Guard, is not measured");
	}
	// Counter and Mirror Coat: flag 0's immunity and Wonder Guard tests (battle-moves.md, Counter and Mirror
	// Coat)
	const bool answers = e == raw(Effect::Counter) || e == raw(Effect::MirrorCoat) || e == raw(Effect::MetalBurst);
	if (answers && (untouched(m, target, data.types) || target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with Counter or Mirror Coat at a type it cannot touch, or at "
		            "Wonder Guard, is not measured");
	}
	// Metal Burst: flag 0's speed compare draws at a tie, and it reads hold effect 107 (battle-moves-2.md, Metal
	// Burst).
	constexpr std::uint8_t kSlowHold = 107;
	const auto slow = [&](const Battler &b) { return b.item < data.holds.size() && data.holds[b.item][0] == kSlowHold; };
	if (e == Effect::MetalBurst && (orderSpeed(self) == orderSpeed(target) || slow(self) || slow(target))) {
		return fail("battle: the trainer AI with Metal Burst at equal speeds or beside hold effect 107 is not measured");
	}
	// Super Fang has Bide's flag 0 block and a flag 2 block; its other flags are not read (battle-moves.md, Super
	// Fang).
	constexpr std::uint32_t kFangFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Expert);
	if (e == Effect::SuperFang && ((flags & ~kFangFlags) != 0 ||
	                               untouched(m, target, data.types) || target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with Super Fang under flags past 0 and 2, or at a type it cannot touch or "
		            "Wonder Guard, is not measured");
	}
	// Punishment: Super Fang's flag 0 block, no estimate under flag 1, a flag 2 block of its own, and flag 5's draw as
	// for a status move (battle-moves.md, Punishment).
	constexpr std::uint32_t kPunishFlags = aiFlag::kBideFlags | aiFlag::mask(aiFlag::Bit::Status);
	if (e == Effect::Punishment && ((flags & ~kPunishFlags) != 0 || untouched(m, target, data.types) ||
	                                target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with Punishment under flags past 0, 1, 2, 5 and 7, or at a type it cannot "
		            "touch or Wonder Guard, is not measured");
	}
	if (e == Effect::Bide && ((flags & ~aiFlag::kBideFlags) != 0 || target.types[0] == Type::Ghost ||
	                          target.types[1] == Type::Ghost || target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with Bide under flags past 0, 1, 2 and 7, or at a Ghost type or Wonder "
		            "Guard, is not measured");
	}
	if ((e == Effect::PutToSleep || e == Effect::Paralyse || e == Effect::Yawn) &&
	    (std::ranges::any_of(kStatusBlocks, [&](Ability a) { return target.ability == a; }) ||
	     (e == Effect::Paralyse && (effectFlags(m.type, target.types, data.types) & noneFlag) != 0))) {
		return fail(std::format("battle: the trainer AI with effect {} on ability {} or an immune type is not measured",
		                        e, target.ability));
	}
	if ((e == Effect::Confuse || e == Effect::Swagger) &&
	    (aiFlag::has(flags, aiFlag::Bit::Flag8) || aiFlag::has(flags, aiFlag::Bit::SetupList))) {
		return fail("battle: the trainer AI with a confusing move under flag 8 or 10 is not measured");
	}
	return measuredStatMove(self, target, m, flags, lasting.winds);
}

// The stat-move refusals of measured(): what the AI's scoring of a stat change does not yet cover.
Result<void> measuredStatMove(const Battler &self, const Battler &target, const Move &m, std::uint32_t flags,
                              std::array<bool, 2> winds) {
	const std::uint16_t e = m.effect;
	const bool expert = aiFlag::has(flags, aiFlag::Bit::Expert);
	const auto change = statChange(m);
	if (!change) {
		return {};
	}
	// Defense Curl has no flag 2 block (battle-moves.md, Flag 2's simple blocks); the raises of battle-moves.md, Flag
	// 2's raises, have theirs.
	constexpr std::array kExpertRaises{Effect::DefenseCurl, Effect::RaiseAttack, Effect::SharplyRaiseAttack,
	                                   Effect::RaiseSpAttack, Effect::RaiseDefence, Effect::SharplyRaiseDefence,
	                                   Effect::SharplyRaiseSpeed, Effect::RaiseEvasion, Effect::Minimize,
	                                   Effect::DragonDance, Effect::CalmMind, Effect::SharplyRaiseSpDefence,
	                                   Effect::CosmicPower};
	if (change->self && expert && !std::ranges::any_of(kExpertRaises, [&](Effect x) { return e == x; })) {
		return fail(std::format("battle: trainer AI flag 2 with a move of effect {} is not measured", e));  // O90
	}
	if (!change->self && expert && change->stage == Speed && aiSpeed(self, winds[0]) == aiSpeed(target, winds[1])) {
		return fail("battle: trainer AI flag 2 with a speed drop at equal speeds is not measured");
	}
	const bool aim = change->stage == Accuracy || change->stage == Evasion;
	if (!statLowering(m) && aim && (self.ability == Ability::NoGuard || target.ability == Ability::NoGuard)) {
		return fail(std::format("battle: the trainer AI with ability {} or {} and a stat move is not measured",
		                        self.ability, target.ability));
	}
	return {};
}

bool hazeChangesNothing(const Scoring &c) {
	for (std::size_t stage = Attack; stage <= Evasion; ++stage) {
		if (c.self.stages[stage] < kNeutralStage || c.target.stages[stage] > kNeutralStage) {
			return false;
		}
	}
	return true;
}

}  // namespace pt::sim::battle
