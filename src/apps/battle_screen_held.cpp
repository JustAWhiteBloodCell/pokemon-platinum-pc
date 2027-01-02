// What a held item says as it acts (docs/design/battle-view.md, Held items).

#include "apps/battle_screen_held.h"
#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_statuses.h"

#include <algorithm>
#include <array>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::HeldNote;
using Kind = HeldNote::Kind;

// An item's line, in bank 368, the first of its forms. `until`: from the line before it ending to the line, or to the bar
// where it `drains` first. `sound`, at kChangeAt, is that of a stat that changes or a status that begins.
struct Told {
	Kind kind;
	std::uint16_t line;  // 0: none
	std::uint32_t until;
	bool drains = false;
	std::uint16_t sound = 0;
	std::uint32_t before = 0;  // from what came before to the animation
};
constexpr std::uint32_t kToLine = 184, kToMove = 190, kToBar = 186, kChangeAt = 189, kStatusAt = 215, kBarToLine = 6;
constexpr std::uint32_t kChangeToLine = 86, kPoisonsToLine = 91, kBurnsToLine = 61, kPoisonSounds = 3, kPoisonApart = 8;
constexpr std::uint16_t kRises = 2059;
constexpr std::array kTold{
	Told{Kind::GoesFirst, 0, kToMove, false, 0, 8},
	Told{Kind::HangsOn, 912, kToLine, false, 0, 12},
	Told{Kind::Weakens, 1131, kToLine, false, 0, 54},
	Told{Kind::Heals, 908, kToBar, true},
	Told{Kind::Feeds, 899, kToBar, true},
	Told{Kind::Hurts, 1132, kToBar, true},
	Told{Kind::Costs, 0, 0, true},  // with no animation
	Told{Kind::Poisons, 1168, kStatusAt, false, 1979},
	Told{Kind::Burns, 1171, kStatusAt, false, 2010},
	Told{Kind::Raises, 756, kChangeAt, false, kRises},
	Told{Kind::Restores, 905, kToLine},
	Told{Kind::Pumps, 597, kToLine},
	Told{Kind::Refills, 902, kToLine},
	Told{Kind::Hastens, 1254, kToLine, false, 0, 32},
	Told{Kind::Charges, 1251, kToLine},
	Told{Kind::Aims, 1157, kToLine},
	Told{Kind::Frees, 893, kToLine},
	Told{Kind::Stings, 1160, kToBar, true},
	Told{Kind::Endears, 1150, kToLine},
};
constexpr std::uint16_t kDisliked = 594;  // after a berry's own line
constexpr std::uint16_t kSharply = 3;  // from a line of Raises to that of two stages

}  // namespace

bool asItStrikes(Kind kind) { return kind == Kind::Weakens || kind == Kind::HangsOn; }

std::function<void(bool over)> struckItems(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t at,
										   std::span<std::uint16_t> hp) {
	return [&teller, &turn, at, hp](bool over) {
		for (const sim::battle::Halt &halt : turn.halts) {
			if (halt.before == at && halt.kind == sim::battle::Halt::Kind::Item && halt.held.kind == (over ? Kind::HangsOn : Kind::Weakens)) {
				tellHeld(teller, halt.held, hp);
			}
		}
	};
}

void tellTaken(const StageTeller &teller, const sim::battle::Action &action, bool knocked) {
	constexpr std::uint16_t kKnockedOff = 552, kStoleAndAte = 1141, kMadeIneffective = 714;
	const std::uint8_t self = action.battler, target = action.target;
	const auto entry = [&](std::uint16_t first, std::uint8_t of) { return static_cast<std::uint16_t>(first + teller.form(of)); };
	const std::uint16_t pair = pairForm(teller.form(self), teller.form(target));
	if (action.taken->kept) {
		say(teller, {.entry = entry(kMadeIneffective, target), .side = target, .move = action.move, .ability = teller.who(target).ability});
	} else if (knocked) {
		say(teller, {.entry = static_cast<std::uint16_t>(kKnockedOff + pair), .side = self, .item = action.taken->item, .other = target});
	} else {
		say(teller, {.entry = entry(kStoleAndAte, self), .side = self, .item = action.taken->item});
	}
}

bool tellSlipped(const StageTeller &teller, const sim::battle::MoveBars &bars) {
	constexpr std::uint16_t kFledByItem = 782, kFledByAbility = 783;
	const sim::battle::Battler &self = teller.who(0);
	if (self.ability == sim::battle::Ability::RunAway) {
		say(teller, {.entry = kFledByAbility, .ability = self.ability});
		return true;
	}
	if (bars.frees == sim::battle::HoldEffect::SmokeBall) {
		say(teller, {.entry = kFledByItem, .item = self.item});
		return true;
	}
	return false;
}

void tellHeld(const StageTeller &teller, const HeldNote &note, std::span<std::uint16_t> hp) {
	const auto told = std::ranges::find(kTold, note.kind, &Told::kind);
	const std::uint8_t b = note.battler;
	if (told == kTold.end() || b >= hp.size()) {
		return;
	}
	const bool hidden = note.kind == Kind::Charges && note.what != 0;  // no animation at one that is away
	if (told->until != 0 && teller.scene() && !hidden) {
		if (told->before != 0) {
			teller.beats.push_back(wait(told->before));
		}
		playEating(teller.beats, teller.pacing, told->until);
	}
	if (told->drains && hp[b] != note.hp) {
		hp[b] = note.hp;
		teller.beats.push_back({.kind = Beat::Kind::Drain, .side = b, .hp = note.hp});
		teller.beats.push_back(wait(kBarToLine));
	}
	if (told->sound != 0 && teller.scene()) {
		const bool poisons = note.kind == Kind::Poisons;
		const std::uint32_t toLine = poisons ? kPoisonsToLine : note.kind == Kind::Burns ? kBurnsToLine : kChangeToLine;
		for (std::uint32_t i = 1; poisons && i < kPoisonSounds; ++i) {
			teller.beats.push_back(sound(told->sound, panOf(b)));
			teller.beats.push_back(wait(kPoisonApart));
		}
		teller.beats.push_back(sound(told->sound, panOf(b)));
		teller.beats.push_back(wait(poisons ? toLine - (kPoisonSounds - 1) * kPoisonApart : toLine));
	}
	if (told->line != 0) {
		const bool weakens = note.kind == Kind::Weakens, raises = note.kind == Kind::Raises;
		const bool two = note.other != sim::battle::kNoBattler;
		const auto form = static_cast<std::uint16_t>(weakens ? 0 : two ? pairForm(teller.form(b), teller.form(note.other)) :
													 teller.form(b) + (raises && note.amount > 1 ? kSharply : 0));
		Beat said{.entry = static_cast<std::uint16_t>(told->line + form), .side = b, .item = note.item, .other = note.other, .moveFirst = weakens || note.kind == Kind::Endears};
		if (raises) {
			said.stat = static_cast<std::uint8_t>(note.what);
		} else if (weakens) {
			said.move = note.what;
		} else if (note.kind == Kind::Refills) {
			said.otherMove = note.what;
		}
		say(teller, said);
	}
	if (note.kind == Kind::Feeds && note.what != 0) {
		say(teller, {.entry = static_cast<std::uint16_t>(kDisliked + teller.form(b)), .side = b, .item = note.item,
					 .flavour = static_cast<std::uint8_t>(note.what)});
	}
	if (note.kind == Kind::Feeds && note.amount != 0) {
		sim::battle::Action confused{.battler = b, .target = b};
		confused.given.push_back({.ailment = sim::battle::Ailment::Confusion, .battler = b});
		tellGiven(teller, confused, hp);
	}
	if (told->drains && note.hp == 0) {
		tellFall(teller, b);
	}
}

}  // namespace pt::apps::battle_parts
