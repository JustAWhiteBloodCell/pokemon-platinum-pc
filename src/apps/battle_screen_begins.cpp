// What a move begins, such as weather, a screen or a hold, and what it costs or gives its user.

#include "apps/battle_screen_begins.h"
#include "apps/battle_screen_halts.h"

#include <algorithm>
#include <array>
#include <utility>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::Effect;

// Whom a line is about, which picks among its forms: nobody (one form), the user's or the other side (the player's, then the
// foes'), the user or the target (three), the user about the target or the target about the user (seven, pairForm).
enum class About : std::uint8_t { Nobody, OwnSide, OtherSide, User, Target, UserAndTarget, TargetAndUser };

// What buffer 1 holds beside the battlers: what the action has for it (Action::told), or the move itself, in buffer 0.
enum class Names : std::uint8_t { Nothing, Itself, Move, Ability, Count };

// Bank 368, the first of each line's forms.
struct Begun {
	Effect effect;
	std::uint16_t line;
	About about = About::User;
	Names names = Names::Nothing;
	std::uint16_t inDouble = 0;  // the first form in a double battle, where it has its own
};
constexpr std::array kBegun{
	Begun{Effect::RainDance, 799, About::Nobody},
	Begun{Effect::Sandstorm, 804, About::Nobody},
	Begun{Effect::SunnyDay, 807, About::Nobody},
	Begun{Effect::Hail, 810, About::Nobody},
	Begun{Effect::Gravity, 997, About::Nobody},
	Begun{Effect::LightScreen, 190, About::OwnSide, Names::Itself, 192},
	Begun{Effect::Reflect, 194, About::OwnSide, Names::Itself, 196},
	Begun{Effect::Safeguard, 198, About::OwnSide},
	Begun{Effect::Mist, 271, About::OwnSide},
	Begun{Effect::Tailwind, 1230, About::OwnSide},
	Begun{Effect::LuckyChant, 1241, About::OwnSide},
	Begun{Effect::ToxicSpikes, 1063, About::OtherSide},
	Begun{Effect::StealthRock, 1077, About::OtherSide},
	Begun{Effect::Splash, 795, About::Nobody},
	Begun{Effect::Haze, 817, About::Nobody},
	Begun{Effect::PerishSong, 822, About::Nobody},
	Begun{Effect::MudSport, 587, About::Nobody},
	Begun{Effect::WaterSport, 588, About::Nobody},
	Begun{Effect::PainSplit, 820, About::Nobody},
	Begun{Effect::Protect, 282},
	Begun{Effect::Endure, 442},
	Begun{Effect::MagicCoat, 571},
	Begun{Effect::FocusEnergy, 276},
	Begun{Effect::Substitute, 348},
	Begun{Effect::BellyDrum, 449},
	Begun{Effect::DestinyBond, 388},
	Begun{Effect::Ingrain, 536},
	Begun{Effect::AquaRing, 1027},
	Begun{Effect::MagnetRise, 1033},
	Begun{Effect::Charge, 487},
	Begun{Effect::Stockpile, 317, About::User, Names::Count},
	Begun{Effect::PowerSwap, 1015},
	Begun{Effect::GuardSwap, 1018},
	Begun{Effect::Mimic, 836, About::User, Names::Move},
	Begun{Effect::Sketch, 385, About::User, Names::Move},
	Begun{Effect::Recover, 184},
	Begun{Effect::MorningSun, 184},
	Begun{Effect::Roost, 184},
	Begun{Effect::Swallow, 184},
	Begun{Effect::LeechSeed, 290, About::Target},
	Begun{Effect::Disable, 366, About::Target, Names::Move},
	Begun{Effect::Encore, 372, About::Target},
	Begun{Effect::Torment, 494, About::Target},
	Begun{Effect::Taunt, 500, About::Target},
	Begun{Effect::Embargo, 1135, About::Target},
	Begun{Effect::MeanLook, 408, About::Target},
	Begun{Effect::WorrySeed, 1021, About::Target, Names::Ability},
	Begun{Effect::MiracleEye, 432, About::UserAndTarget},
	Begun{Effect::PsychUp, 452, About::UserAndTarget},
	Begun{Effect::Curse, 417, About::UserAndTarget},
	Begun{Effect::Yawn, 545, About::UserAndTarget},
	Begun{Effect::Foresight, 432, About::UserAndTarget},
	Begun{Effect::LockOn, 378, About::UserAndTarget},
};

// The line of a hold as it begins, by its move, about its target.
struct Hold {
	std::uint16_t move, line;
	About about = About::Target;
};
constexpr std::array kHolds{
	Hold{35, 248, About::TargetAndUser},   // Wrap
	Hold{20, 235, About::TargetAndUser},   // Bind
	Hold{128, 255, About::TargetAndUser},  // Clamp
	Hold{83, 242},                         // Fire Spin
	Hold{250, 242},                        // Whirlpool
	Hold{328, 245},                        // Sand Tomb
	Hold{463, 1247},                       // Magma Storm
};

constexpr std::uint16_t kRecoils = 279, kDrained = 82, kOneHit = 775, kChimes = 821, kAroma = 592, kHealBell = 215;
constexpr std::uint16_t kStrikes = 46;   // buffer 0 holds how many
constexpr std::uint32_t kPlain = 100;  // percent

std::uint16_t formAbout(const StageTeller &teller, About about, const sim::battle::Action &action) {
	const std::uint16_t user = teller.form(action.battler), target = teller.form(action.target);
	switch (about) {
	case About::Nobody: return 0;
	case About::OwnSide: return action.battler % 2u;
	case About::OtherSide: return action.battler % 2u == 0 ? 1 : 0;
	case About::User: return user;
	case About::Target: return target;
	case About::UserAndTarget: return pairForm(user, target);
	case About::TargetAndUser: return pairForm(target, user);
	}
	return 0;
}

void tellAbout(const StageTeller &teller, const sim::battle::Action &action, std::uint16_t first, About about,
			   Names names = Names::Nothing) {
	const bool ofTarget = about == About::Target || about == About::TargetAndUser;
	const bool ofBoth = about == About::UserAndTarget || about == About::TargetAndUser;
	Beat said{.entry = static_cast<std::uint16_t>(first + formAbout(teller, about, action)),
			  .side = ofTarget ? action.target : action.battler};
	if (ofBoth) {
		said.other = ofTarget ? action.battler : action.target;
	}
	switch (names) {
	case Names::Nothing: break;
	case Names::Itself:
		said.move = action.move;
		said.moveFirst = true;
		break;
	case Names::Move: said.move = action.told; break;
	case Names::Ability: said.ability = static_cast<std::uint8_t>(action.told); break;
	case Names::Count: said.number = action.told; break;
	}
	say(teller, said);
}

void bar(const StageTeller &teller, std::span<std::uint16_t> hp, std::uint8_t b, std::uint16_t to) {
	hp[b] = to;
	teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = to});
}

void blow(const StageTeller &teller, std::uint8_t b, const sim::battle::Blow &blow, std::uint32_t factor, std::span<std::uint16_t> hp) {
	teller.beats.push_back(hitSound(factor, b));
	bar(teller, hp, b, static_cast<std::uint16_t>(hp[b] - std::min(hp[b], blow.damage)));
	teller.beats.push_back(wait(teller.pacing.afterDrain));
	if (blow.critical) {
		say(teller, {.entry = kCritical, .side = b});
	}
}

}  // namespace

void tellHit(const StageTeller &teller, const sim::battle::Action &action, std::uint32_t factor, std::span<std::uint16_t> hp,
			 const std::function<void()> &animate) {
	const std::uint8_t b = action.target;
	if (b >= hp.size()) {
		return;
	}
	if (action.damage > 0 && action.blows.empty()) {
		blow(teller, b, {.damage = action.damage, .critical = action.critical}, factor, hp);
	}
	for (std::size_t i = 0; i < action.blows.size(); ++i) {
		if (i > 0) {
			animate();
		}
		blow(teller, b, action.blows[i], factor, hp);
	}
	if (factor == 0) {
		say(teller, {.entry = static_cast<std::uint16_t>(kNoEffect + teller.form(b)), .side = b});
	} else if (action.damage > 0 && factor != kPlain) {
		say(teller, {.entry = factor > kPlain ? kSuper : kNotVery, .side = b});
	}
	if (!action.blows.empty()) {
		say(teller, {.entry = kStrikes, .side = b, .number = static_cast<std::uint32_t>(action.blows.size()), .moveFirst = true});
	}
}

void tellBegun(const StageTeller &teller, const sim::battle::Action &action, const sim::battle::Data &data,
			   std::span<std::uint16_t> hp) {
	const std::uint8_t self = action.battler;
	if (self >= hp.size() || action.target >= hp.size() || action.move >= data.moves.size()) {
		return;
	}
	if (action.drained != 0) {
		bar(teller, hp, self, static_cast<std::uint16_t>(hp[self] + action.drained));
	}
	if (action.recoiled != 0) {
		bar(teller, hp, self, static_cast<std::uint16_t>(hp[self] - std::min(hp[self], action.recoiled)));
	}
	if (action.damage != 0 && action.drained != 0) {
		tellAbout(teller, action, kDrained, About::Target);
	}
	if (action.damage != 0 && action.recoiled != 0) {
		tellAbout(teller, action, kRecoils, About::User);
	}
	if (action.holds) {
		if (const auto *hold = std::ranges::find(kHolds, action.move, &Hold::move); hold != kHolds.end()) {
			tellAbout(teller, action, hold->line, hold->about);
		}
	}
	const auto effect = static_cast<Effect>(data.moves[action.move].effect);
	if (effect == Effect::OneHitKnockOut) {
		tellAbout(teller, action, kOneHit, About::Nobody);
	} else if (effect == Effect::HealBell) {
		tellAbout(teller, action, action.move == kHealBell ? kChimes : kAroma, About::Nobody);
	}
	const auto *begun = std::ranges::find(kBegun, effect, &Begun::effect);
	// Curse by one that is no Ghost only moves its stages.
	if (begun != kBegun.end() && (begun->effect != Effect::Curse || action.recoiled != 0)) {
		const std::uint16_t first = teller.ofFour && begun->inDouble != 0 ? begun->inDouble : begun->line;
		tellAbout(teller, action, first, begun->about, begun->names);
	}
}

void tellSpent(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp) {
	const std::uint8_t self = action.battler;
	if (self >= hp.size() || (!action.spent && (action.recoiled == 0 || hp[self] != 0))) {
		return;
	}
	if (hp[self] != 0) {
		bar(teller, hp, self, 0);
	}
	tellFall(teller, self);
}

}  // namespace pt::apps::battle_parts
