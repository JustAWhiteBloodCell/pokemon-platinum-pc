// The statuses a move brings, and why a move does nothing.

#include "apps/battle_screen_statuses.h"

#include <algorithm>
#include <array>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::Ability;
using sim::battle::Ailment;
using sim::battle::Given;
using sim::battle::Outcome;

// Bank 368, the first of each line's forms: brought by a move, by an ability (seven, pairForm; 0: none), and already there. Its
// animation: `count` times `sound`, `apart` frames from one to the next, and `toLine` from the first to the line.
struct Told {
	Ailment ailment;
	std::uint16_t line, byAbility, already;
	std::uint16_t sound;
	std::uint32_t count, apart, toLine;
};
constexpr std::array kTold{
	Told{Ailment::Sleep, 47, 50, 57, 2013, 1, 0, 126},
	Told{Ailment::Poison, 63, 66, 76, 1979, 3, 8, 90},
	Told{Ailment::BadPoison, 79, 66, 76, 1979, 3, 8, 90},
	Told{Ailment::Burn, 85, 88, 98, 2010, 1, 0, 60},
	Told{Ailment::Freeze, 101, 0, 0, 2052, 2, 18, 116},
	Told{Ailment::Paralysis, 120, 123, 133, 1970, 1, 0, 80},
	Told{Ailment::Confusion, 156, 0, 159, 2001, 4, 10, 106},
	Told{Ailment::Love, 162, 707, 0, 2025, 4, 18, 125},
};
constexpr std::uint16_t kFailed = 796, kAvoided = 24, kProtected = 15, kSafeguarded = 200, kMisted = 273;  // kFailed: one form
constexpr std::uint16_t kHealedBy = 635, kUseless = 638, kRested = 205, kFullHp = 187, kCrashed = 268, kHealthBack = 184, kSleepless = 323, kKeptUp = 326;
constexpr std::uint16_t kNotAffected = 27, kIneffective = 734, kMoveIneffective = 714, kKindled = 656, kAbilityRaised = 622;
struct KeptOff {
	Ability ability;
	std::uint16_t line;
	std::optional<Ailment> ailment{};  // what Leaf Guard keeps off with the same line
};
constexpr std::array kKeptOff{KeptOff{Ability::Insomnia, 329, Ailment::Sleep}, KeptOff{Ability::VitalSpirit, 329},
							  KeptOff{Ability::Limber, 644, Ailment::Paralysis}, KeptOff{Ability::Oblivious, 647},
							  KeptOff{Ability::Immunity, 650, Ailment::Poison}, KeptOff{Ability::Immunity, 650, Ailment::BadPoison},
							  KeptOff{Ability::OwnTempo, 653}, KeptOff{Ability::WaterVeil, 686, Ailment::Burn},
							  KeptOff{Ability::Sturdy, 625}};
constexpr std::uint32_t kRestToLine = 158;  // from Rest's own sleep's sound to its line

std::uint16_t formed(const StageTeller &teller, std::uint16_t first, std::uint8_t b) {
	return static_cast<std::uint16_t>(first + teller.form(b));
}

const Told *toldOf(Ailment ailment) {
	const auto row = std::ranges::find(kTold, ailment, &Told::ailment);
	return row != kTold.end() ? &*row : nullptr;
}

// Which status the target of a failed status move already has.
std::uint16_t alreadyLine(const StageTeller &teller, const sim::battle::Action &action) {
	const Told *row = action.has ? toldOf(*action.has) : nullptr;
	return row != nullptr && row->already != 0 ? formed(teller, row->already, action.target) : kFailed;
}

// The line of a status that `b`'s ability keeps off.
std::uint16_t keptLine(const StageTeller &teller, std::uint8_t b, std::optional<Ailment> ailment = {}) {
	const auto ability = static_cast<Ability>(teller.who(b).ability);
	const auto row = std::ranges::find_if(kKeptOff, [&](const KeptOff &k) {
		return k.ability == ability || (ability == Ability::LeafGuard && ailment && k.ailment == ailment);
	});
	return row != kKeptOff.end() ? row->line : kIneffective;
}

void absorbed(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp) {
	const std::uint8_t b = action.target, ability = teller.who(b).ability;
	if (!action.stages.empty() && action.stages.front().kind == sim::battle::StageNote::Kind::Moved) {  // Motor Drive
		say(teller, {.entry = formed(teller, kAbilityRaised, b), .side = b, .ability = ability, .stat = action.stages.front().stage});
		return;
	}
	if (action.absorbed == 0 || b >= hp.size()) {
		say(teller, {.entry = formed(teller, kUseless, b), .side = b, .move = action.move, .ability = ability});
		return;
	}
	hp[b] = static_cast<std::uint16_t>(hp[b] + action.absorbed);
	teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = hp[b]});
	say(teller, {.entry = formed(teller, kHealedBy, b), .side = b, .ability = ability});
}

}  // namespace

void tellFailure(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp) {
	const std::uint8_t self = action.battler, target = action.target;
	const auto byAbility = [&](std::uint16_t entry) {
		say(teller, {.entry = formed(teller, entry, target), .side = target, .move = action.move, .ability = teller.who(target).ability});
	};
	switch (action.outcome) {
	case Outcome::Lands:
	case Outcome::Misses: say(teller, {.entry = formed(teller, kMissed, self), .side = self}); break;
	case Outcome::Avoided: say(teller, {.entry = formed(teller, kAvoided, target), .side = target}); break;
	case Outcome::Fails: say(teller, {.entry = kFailed, .side = self}); break;
	case Outcome::Sleepless: say(teller, {.entry = formed(teller, kSleepless, target), .side = target}); break;
	case Outcome::KeptUp: say(teller, {.entry = formed(teller, kKeptUp, target), .side = target}); break;
	case Outcome::Protected: say(teller, {.entry = formed(teller, kProtected, target), .side = target}); break;
	case Outcome::Safeguarded: say(teller, {.entry = formed(teller, kSafeguarded, target), .side = target}); break;
	case Outcome::Misted: say(teller, {.entry = formed(teller, kMisted, target), .side = target}); break;
	case Outcome::Already: say(teller, {.entry = alreadyLine(teller, action), .side = target}); break;
	case Outcome::Full: say(teller, {.entry = formed(teller, kFullHp, self), .side = self}); break;
	case Outcome::Absorbed: absorbed(teller, action, hp); break;
	case Outcome::Unaffected: say(teller, {.entry = formed(teller, kNotAffected, target), .side = target}); break;
	case Outcome::Kept: byAbility(keptLine(teller, target, action.has)); break;
	case Outcome::Ineffective: byAbility(kIneffective); break;
	case Outcome::MoveIneffective: byAbility(kMoveIneffective); break;
	case Outcome::Kindles: byAbility(kKindled); break;
	}
	if (action.recoiled != 0 && self < hp.size()) {
		say(teller, {.entry = formed(teller, kCrashed, self), .side = self});
		hp[self] = static_cast<std::uint16_t>(hp[self] - std::min(hp[self], action.recoiled));
		teller.beats.push_back({.kind = Beat::Kind::Drain, .side = self, .hp = hp[self]});
	}
}

void tellGiven(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp) {
	for (const Given &given : action.given) {
		const Told *row = toldOf(given.ailment);
		if (row == nullptr || given.battler >= hp.size()) {
			continue;
		}
		const std::uint8_t b = given.battler;
		const bool rests = given.ailment == Ailment::Sleep && b == action.battler && given.by == sim::battle::kNoBattler;
		if (teller.scene()) {
			const std::uint32_t toLine = rests ? kRestToLine : row->toLine;
			for (std::uint32_t i = 0; i < row->count; ++i) {
				teller.beats.push_back(sound(row->sound, panOf(b)));
				teller.beats.push_back(wait(i + 1 < row->count ? row->apart : toLine - i * row->apart));
			}
		}
		if (rests) {
			say(teller, {.entry = formed(teller, kRested, b), .side = b});
			hp[b] = teller.who(b).maxHp;
			teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = hp[b]});
			say(teller, {.entry = formed(teller, kHealthBack, b), .side = b});
		} else if (given.by != sim::battle::kNoBattler && row->byAbility != 0) {
			const std::uint16_t form = pairForm(teller.form(given.by), teller.form(b));
			say(teller, {.entry = static_cast<std::uint16_t>(row->byAbility + form), .side = given.by,
						 .ability = teller.who(given.by).ability, .other = b});
		} else {
			say(teller, {.entry = formed(teller, row->line, b), .side = b});
		}
	}
	if (action.calm) {
		say(teller, {.entry = formed(teller, keptLine(teller, action.target), action.target), .side = action.target,
					 .ability = teller.who(action.target).ability});
	}
}

}  // namespace pt::apps::battle_parts
