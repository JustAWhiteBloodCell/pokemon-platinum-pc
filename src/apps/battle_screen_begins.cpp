// What a move begins, such as weather, a screen or a hold, and what it costs or gives its user.

#include "apps/battle_screen_begins.h"
#include "apps/battle_screen_held.h"
#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_statuses.h"

#include <algorithm>
#include <array>
#include <utility>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::Effect;

// Whom a line is about, which picks among its forms: nobody (one form), the user's or the other side (the player's, then the
// foes'), the user or the target (three), the user about the target or the target about the user (seven, pairForm).
enum class About : std::uint8_t { Nobody, OwnSide, OtherSide, User, Target, UserAndTarget, TargetAndUser };

// What buffer 1 holds beside the battlers: what the action has for it (Action::told), or the move itself, in buffer 0. Cut:
// a move, and in buffer 2 the PP it lost.
enum class Names : std::uint8_t { Nothing, Itself, Move, Ability, Count, Cut };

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
	Begun{Effect::Spikes, 427, About::OtherSide},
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
	Begun{Effect::Grudge, 565},
	Begun{Effect::Snatch, 577},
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
	Begun{Effect::Spite, 398, About::Target, Names::Cut},
	Begun{Effect::FutureSight, 472},
	Begun{Effect::Torment, 494, About::Target},
	Begun{Effect::Taunt, 500, About::Target},
	Begun{Effect::Embargo, 1135, About::Target},
	Begun{Effect::HealBlock, 1051, About::Target},
	Begun{Effect::GastroAcid, 1012, About::Target},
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

constexpr std::uint16_t kRecoils = 279, kDrained = 82, kKeptFromHealing = 1054, kHealBlock = 377, kOozed = 720, kGotFree = 459, kBlewAway = 466, kOneHit = 775, kChimes = 821, kAroma = 592, kHealBell = 215;
constexpr std::uint16_t kSwapped = 510, kObtained = 513;  // Trick's: that the items changed places, and who holds what now
constexpr std::uint16_t kUproars = 308, kDestined = 478, kStoring = 332, kUnleashed = 335, kMagnitude = 448;
// Future Sight's landing: its line, then from the letters being out its two sounds and the hit.
constexpr std::uint16_t kTookForeseen = 475, kForeseenFirst = 1948, kForeseenSecond = 1903;
constexpr std::uint32_t kForeseenSounds = 69, kForeseenBetween = 22, kForeseenToHit = 67;
constexpr std::uint16_t kSnatched = 580, kEmptied = 568, kRecoloured = 641;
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
	case Names::Cut:
		said.move = action.told;
		said.number = action.cut;
		break;
	case Names::Ability: said.ability = static_cast<std::uint8_t>(action.told); break;
	case Names::Count: said.number = action.told; break;
	}
	say(teller, said);
}

void bar(const StageTeller &teller, std::span<std::uint16_t> hp, std::uint8_t b, std::uint16_t to) {
	hp[b] = to;
	teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = to});
}

void blow(const StageTeller &teller, std::uint8_t b, const sim::battle::Blow &blow, std::uint32_t factor, std::span<std::uint16_t> hp,
		  const std::function<void(bool over)> &items) {
	teller.beats.push_back(hitSound(factor, b));
	if (items) {
		items(false);
	}
	bar(teller, hp, b, static_cast<std::uint16_t>(hp[b] - std::min(hp[b], blow.damage)));
	teller.beats.push_back(wait(teller.pacing.afterDrain));
	if (blow.critical) {
		say(teller, {.entry = kCritical, .side = b});
	}
}

// The substitute of battler `b` took the hit: its line, and as it fades its animation and another, both of which wait for
// the player.
constexpr std::uint16_t kDecoyHit = 354, kDecoyGone = 357, kFades = 1984, kReturns = 1983;
constexpr std::uint32_t kFadesToReturns = 72, kReturnsToLine = 36;
void tellDecoy(const StageTeller &teller, std::uint8_t b, sim::battle::Action::Decoy decoy, std::uint32_t factor) {
	const auto waiting = [&](std::uint16_t entry) {
		say(teller, {.entry = static_cast<std::uint16_t>(entry + teller.form(b)), .side = b});
		teller.beats.back().frames = teller.beats.back().out + teller.pacing.waited;
	};
	teller.beats.push_back(hitSound(factor, b));
	teller.beats.push_back(wait(teller.pacing.afterDrain));
	waiting(kDecoyHit);
	if (decoy != sim::battle::Action::Decoy::Gone) {
		return;
	}
	if (teller.scene()) {
		teller.beats.push_back(sound(kFades, panOf(b)));
		teller.beats.push_back(wait(kFadesToReturns));
		teller.beats.push_back(sound(kReturns, panOf(b)));
		teller.beats.push_back(wait(kReturnsToLine));
	}
	waiting(kDecoyGone);
}

// The line of an ability that cost the mover HP: its holder, then the mover, seven forms.
struct Cost {
	sim::battle::Ability ability;
	std::uint16_t line;
};
constexpr std::array kCosts{Cost{sim::battle::Ability::RoughSkin, 672}, Cost{sim::battle::Ability::Aftermath, 1099}};

}  // namespace

bool tellTouchLosses(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t at, std::span<std::uint16_t> hp) {
	bool fell = false;
	for (const sim::battle::TouchLoss &loss : turn.touchLosses) {
		const auto *cost = std::ranges::find(kCosts, static_cast<sim::battle::Ability>(loss.ability), &Cost::ability);
		if (loss.action != at || loss.battler >= hp.size() || cost == kCosts.end()) {
			continue;
		}
		bar(teller, hp, loss.battler, loss.hp);
		say(teller, {.entry = static_cast<std::uint16_t>(cost->line + pairForm(teller.form(loss.by), teller.form(loss.battler))),
					 .side = loss.by, .ability = loss.ability, .other = loss.battler});
		fell = loss.hp == 0;
	}
	return fell;
}

void tellHit(const StageTeller &teller, const sim::battle::Action &action, std::uint32_t factor, std::span<std::uint16_t> hp,
			 const std::function<void()> &animate, const std::function<void(bool over)> &items) {
	const std::uint8_t b = action.target;
	if (b >= hp.size()) {
		return;
	}
	if (action.decoy != sim::battle::Action::Decoy::None) {
		tellDecoy(teller, b, action.decoy, factor);
	}
	if (action.damage > 0 && action.blows.empty()) {
		blow(teller, b, {.damage = action.damage, .critical = action.critical}, factor, hp, items);
	}
	for (std::size_t i = 0; i < action.blows.size(); ++i) {
		if (i > 0) {
			animate();
		}
		if (action.blows[i].decoy != sim::battle::Decoy::None) {
			tellDecoy(teller, b, action.blows[i].decoy, factor);
		} else {
			blow(teller, b, action.blows[i], factor, hp, i == 0 ? items : std::function<void(bool over)>{});
		}
	}
	if (items) {
		items(true);
	}
	if (factor == 0) {
		say(teller, {.entry = static_cast<std::uint16_t>(kNoEffect + teller.form(b)), .side = b});
	} else if ((action.damage > 0 || !action.blows.empty() || action.decoy != sim::battle::Action::Decoy::None) && factor != kPlain) {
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
	const std::uint16_t drains = data.moves[action.move].effect;
	if (action.recoloured) {
		const auto type = static_cast<std::uint8_t>(*action.recoloured + 1u);
		say(teller, {.entry = static_cast<std::uint16_t>(kRecoloured + teller.form(action.target)), .side = action.target, .ability = raw(sim::battle::Ability::ColorChange), .type = type});
	}
	if (action.damage != 0 && action.drained == 0 && action.recoiled == 0 && (drains == Effect::Drain || drains == Effect::DreamEater) &&
		(teller.who(self).moveEffects & sim::battle::kHealBlocked) != 0) {
		say(teller, {.entry = static_cast<std::uint16_t>(kKeptFromHealing + teller.form(self)), .side = self, .move = kHealBlock});
	}
	if (action.damage != 0 && action.recoiled != 0) {
		tellAbout(teller, action, action.oozed ? kOozed : kRecoils, action.oozed ? About::Nobody : About::User);
	}
	for (const auto &[move, by] : action.blown) {
		const bool held = by != sim::battle::kNoBattler;
		const std::uint16_t form = held ? pairForm(teller.form(self), teller.form(by)) : teller.form(self);
		say(teller, {.entry = static_cast<std::uint16_t>((held ? kGotFree : kBlewAway) + form), .side = self,
					 .move = move, .other = by});
	}
	if (action.taken) {
		tellTaken(teller, action, drains == Effect::KnockOff);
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
	if (action.uproars) {
		tellAbout(teller, action, kUproars, About::User);
	}
	if (static_cast<sim::battle::MoveId>(action.move) == sim::battle::MoveId::DoomDesire) {
		say(teller, {.entry = static_cast<std::uint16_t>(kDestined + teller.form(self)), .side = self, .move = action.move});
		return;
	}
	if (action.swapped) {
		tellAbout(teller, action, kSwapped, About::User);
		const std::array holders{self, action.target};
		for (std::size_t k = 0; k < holders.size(); ++k) {
			if (const std::uint16_t item = (*action.swapped)[k]; item != 0) {
				say(teller, {.entry = static_cast<std::uint16_t>(kObtained + teller.form(holders[k])), .side = holders[k], .item = item});
			}
		}
		return;
	}
	const auto *begun = std::ranges::find(kBegun, effect, &Begun::effect);
	// Curse by one that is no Ghost only moves its stages.
	if (begun != kBegun.end() && (begun->effect != Effect::Curse || action.recoiled != 0)) {
		const std::uint16_t first = teller.ofFour && begun->inDouble != 0 ? begun->inDouble : begun->line;
		tellAbout(teller, action, first, begun->about, begun->names);
	}
}

Beat usedLine(const sim::battle::Action &action, std::uint16_t form) {
	using Bides = sim::battle::Action::Bides;
	if (action.bides == Bides::No) {
		return {.bank = kMoveUseMessages, .entry = static_cast<std::uint16_t>(3 * action.move + form)};
	}
	return {.bank = kBattleBank, .entry = static_cast<std::uint16_t>((action.bides == Bides::Stores ? kStoring : kUnleashed) + form)};
}

static bool snatched(const sim::battle::Action &action) { return action.snatchedFrom != sim::battle::kNoBattler; }

std::uint8_t beginner(const sim::battle::Action &action) { return snatched(action) ? action.snatchedFrom : action.battler; }

bool numbered(const sim::battle::Action &action, const sim::battle::Data &data) {
	return snatched(action) || (action.move < data.moves.size() && data.moves[action.move].effect == raw(Effect::Magnitude) && action.told != 0);
}

void tellNumber(const StageTeller &teller, const sim::battle::Action &action) {
	if (snatched(action)) {
		const std::uint8_t by = action.battler, from = action.snatchedFrom;
		say(teller, {.entry = static_cast<std::uint16_t>(kSnatched + pairForm(teller.form(by), teller.form(from))), .side = by, .other = from});
		return;
	}
	say(teller, {.entry = kMagnitude, .side = action.battler, .number = action.told, .moveFirst = true});
}

void tellForeseen(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp) {
	const std::uint8_t b = action.target;
	if (b >= hp.size()) {
		return;
	}
	say(teller, {.entry = static_cast<std::uint16_t>(kTookForeseen + teller.form(b)), .side = b, .move = action.move});
	if (!landed(action)) {
		tellFailure(teller, action, hp);
		return;
	}
	if (teller.scene() && !teller.beats.empty()) {
		teller.beats.back().frames = teller.beats.back().out + kForeseenSounds;
		teller.beats.push_back(sound(kForeseenFirst, panOf(b)));
		teller.beats.push_back(wait(kForeseenBetween));
		teller.beats.push_back(sound(kForeseenSecond, panOf(b)));
		teller.beats.push_back(wait(kForeseenToHit));
	}
	tellHit(teller, action, kPlain, hp, [] {});
	if (hp[b] == 0) {
		tellFall(teller, b);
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

void tellFalls(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp, bool down, bool cost) {
	const std::uint8_t self = action.battler;
	const bool first = action.recoiled != 0 && !action.oozed && self < hp.size() && hp[self] == 0;
	if (first) {
		tellSpent(teller, action, hp);
	}
	if (down) {
		tellFall(teller, action.target);
	}
	if (action.emptied != 0) {
		say(teller, {.entry = static_cast<std::uint16_t>(kEmptied + teller.form(self)), .side = self, .move = action.emptied});
	}
	if (cost) {
		tellFall(teller, self);
	}
	if (!first) {
		tellSpent(teller, action, hp);
	}
}

}  // namespace pt::apps::battle_parts
