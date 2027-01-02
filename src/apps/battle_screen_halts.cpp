// Why a battler does not move, and what its status does as its move comes.

#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_held.h"

#include <algorithm>
#include <array>
#include <utility>

namespace pt::apps::battle_parts {

namespace {

using sim::battle::Halt;
using Kind = Halt::Kind;

// A cause's line, in bank 368, the first of its forms; and its animation: `count` times `sound`, `apart` frames from one to
// the next, the first kHeardAt frames after the letters are out. `after`: from the letters being out to what comes next.
struct Told {
	Kind kind;
	std::uint16_t line;
	std::uint32_t after;
	std::uint16_t sound = 0;  // 0: no animation
	std::uint32_t count = 0, apart = 0;
	std::uint32_t still = 0;  // `after` with the battle scene off, for one with an animation
	bool moveNamed = false;
	bool waits = false;  // the line ends in the wait for the player
};
constexpr std::uint32_t kHeardAt = 50;
constexpr std::uint16_t kHurtItself = 797;  // one form
constexpr std::uint16_t kSoothed = 740;
constexpr std::uint16_t kHealBlockBars = 1057, kHealBlock = 377;
constexpr std::uint32_t kHurtToHit = 35;
constexpr std::array kTold{
	Told{Kind::Frozen, 111, 179, 2052, 2, 18, 48},
	Told{Kind::Thaws, 114, 45},
	Told{.kind = Kind::Melts, .line = 117, .after = 50, .moveNamed = true},
	Told{Kind::Loafs, 832, 50},
	Told{Kind::Recharges, 360, 48},
	Told{Kind::Flinches, 181, 53},
	Told{Kind::Sleeps, 299, 189, 2013, 1, 0, 48},
	Told{Kind::Wakes, 302, 44},
	Told{Kind::Roused, 305, 44},
	Told{.kind = Kind::Disabled, .line = 609, .after = 0, .moveNamed = true, .waits = true},
	Told{.kind = Kind::Taunted, .line = 613, .after = 0, .moveNamed = true, .waits = true},
	Told{Kind::Dazed, 150, 156, 2001, 4, 10, 36},
	Told{Kind::ClearsUp, 153, 42},
	Told{Kind::Paralysed, 130, 140, 1970, 1, 0, 48},
	Told{Kind::InLove, 165, 175, 2025, 4, 18, 36},
	Told{Kind::HeldByLove, 172, 48},
};

Beat saidOf(const StageTeller &teller, std::uint16_t entry, std::uint8_t b, std::uint32_t after, const Halt &halt = {}) {
	Beat named{.move = halt.move, .other = halt.other};
	const bool love = halt.other != sim::battle::kNoBattler;
	const std::size_t second = love ? battlerName(teller.who(halt.other), teller.text).size()
							   : halt.move != 0 ? secondBuffer(named, teller.text).size() : 0;
	Beat out = line(teller.text, teller.pacing, kBattleBank, entry, b, after, battlerName(teller.who(b), teller.text).size(), second);
	out.move = named.move;
	out.other = named.other;
	return out;
}

void hurtsItself(const StageTeller &teller, const Halt &halt, std::span<std::uint16_t> hp) {
	teller.beats.push_back(saidOf(teller, kHurtItself, halt.battler, kHurtToHit));
	teller.beats.push_back(sound(kHitSound, panOf(halt.battler)));
	teller.beats.push_back({.kind = Beat::Kind::Drain, .side = halt.battler, .hp = halt.hp});
	teller.beats.push_back(wait(teller.pacing.afterDrain));
	hp[halt.battler] = halt.hp;
	if (halt.hp == 0) {
		tellFall(teller, halt.battler);
	}
}

// A held berry that ends a status: the line by what went, or one for a status and confusion at once.
struct Cured {
	std::uint32_t bits;
	std::uint16_t line;
};
constexpr std::array kCured{
	Cured{sim::battle::kParalysed, 875}, Cured{sim::battle::kPoisoned | sim::battle::kBadlyPoisoned, 878}, Cured{sim::battle::kBurned, 881},
	Cured{sim::battle::kFreezeBit, 884}, Cured{sim::battle::kSleepBits, 887},
};
constexpr std::uint16_t kCalmed = 890, kNormalized = 896;
constexpr std::uint32_t kEatenToLine = 184;

void eats(const StageTeller &teller, const Halt &halt) {
	const auto row = std::ranges::find_if(kCured, [&](const Cured &c) { return (halt.cured & c.bits) != 0; });
	const std::uint16_t first = row == kCured.end() ? kCalmed : halt.calmed ? kNormalized : row->line;
	playEating(teller.beats, teller.pacing, kEatenToLine);
	const std::size_t before = teller.beats.size();
	say(teller, {.entry = static_cast<std::uint16_t>(first + teller.form(halt.battler)), .side = halt.battler, .item = halt.item});
	if (teller.beats.size() > before) {
		teller.beats.back().frames = teller.beats.back().out + kBerryHold;
	}
}

void tell(const StageTeller &teller, const Halt &halt) {
	const auto told = std::ranges::find(kTold, halt.kind, &Told::kind);
	if (told == kTold.end()) {
		return;
	}
	const std::uint8_t b = halt.battler;
	const std::uint16_t form = halt.other != sim::battle::kNoBattler ? pairForm(teller.form(b), teller.form(halt.other)) : teller.form(b);
	const bool heard = told->sound != 0 && teller.scene();
	Halt named = halt;
	named.move = told->moveNamed ? halt.move : std::uint16_t{0};
	const std::uint32_t after = heard			  ? kHeardAt
								: told->waits	  ? teller.pacing.waited
								: told->sound != 0 ? told->still
												   : told->after;
	teller.beats.push_back(saidOf(teller, static_cast<std::uint16_t>(told->line + form), b, after, named));
	if (!heard) {
		return;
	}
	for (std::uint32_t i = 0; i < told->count; ++i) {
		if (i > 0) {
			teller.beats.push_back(wait(told->apart));
		}
		teller.beats.push_back(sound(told->sound, panOf(b)));
	}
	teller.beats.push_back(wait(told->after - kHeardAt - (told->count - 1) * told->apart));
}

// The line names Heal Block before the move it bars.
void healBlocked(const StageTeller &teller, const Halt &halt) {
	const std::size_t before = teller.beats.size();
	say(teller, {.entry = static_cast<std::uint16_t>(kHealBlockBars + teller.form(halt.battler)), .side = halt.battler,
				 .move = kHealBlock, .otherMove = halt.move});
	if (teller.beats.size() > before) {
		teller.beats.back().frames = teller.beats.back().out + teller.pacing.waited;
	}
}

}  // namespace

namespace {

template <typename Screen>
bool refusedOn(Screen &screen, std::uint8_t side, const Battler &self, std::uint8_t slot, const Pacing &pacing) {
	using sim::battle::MoveBar;
	const std::uint16_t move = self.moves[slot & 3];
	const auto bar = screen.bars.of[slot & 3];
	if (!bar || move == 0) {
		return false;
	}
	// By MoveBar: the line in the player's form.
	constexpr std::array<std::uint16_t, 7> kLines{609, 612, 613, 616, kHealBlockBars, 911, 823};
	const bool blocked = *bar == MoveBar::HealBlocked, chosen = *bar == MoveBar::Choice;
	screen.beats.push_back({.entry = kLines[std::to_underlying(*bar)], .side = side, .frames = pacing.hold * 2,
							.move = blocked ? kHealBlock : chosen ? screen.bars.only : move, .otherMove = blocked ? move : std::uint16_t{0}, .moveFirst = chosen});
	screen.beats.back().item = chosen ? self.item : std::uint16_t{0};
	screen.beats.back().bank = kBattleBank;
	screen.menu = BattleMenu::None;
	return screen.reopens = true;
}

template <typename Screen>
bool reopenedOn(Screen &screen) {
	const bool again = std::exchange(screen.reopens, false);
	screen.menu = again ? BattleMenu::Moves : screen.menu;
	return again;
}

template <typename Screen>
std::optional<std::uint8_t> atOnceOn(Screen &screen, std::uint8_t side, const Pacing &pacing) {
	constexpr std::uint16_t kNoneLeft = 608;
	if (!screen.bars.none) {
		return screen.bars.held;
	}
	screen.beats.push_back({.bank = kBattleBank, .entry = kNoneLeft, .side = side, .frames = pacing.hold * 2});
	return std::uint8_t{0};  // the turn makes it Struggle
}

}  // namespace

bool refused(BattleScreen &screen, const Battler &self, std::uint8_t slot, const Pacing &pacing) {
	return refusedOn(screen, 0, self, slot, pacing);
}

bool refused(DoubleScreen &screen, const Battler &self, std::uint8_t slot, const Pacing &pacing) {
	return refusedOn(screen, screen.asking, self, slot, pacing);
}

bool reopened(BattleScreen &screen) { return reopenedOn(screen); }
bool reopened(DoubleScreen &screen) { return reopenedOn(screen); }

std::optional<std::uint8_t> playedAtOnce(BattleScreen &screen, const Pacing &pacing) { return atOnceOn(screen, 0, pacing); }
std::optional<std::uint8_t> playedAtOnce(DoubleScreen &screen, const Pacing &pacing) { return atOnceOn(screen, screen.asking, pacing); }

void tellHalts(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t at, std::span<std::uint16_t> hp, bool bitten) {
	for (const Halt &halt : turn.halts) {
		if (halt.before != at || halt.bitten != bitten || halt.battler >= hp.size()) {
			continue;
		}
		if (halt.kind == Kind::HurtsItself) {
			hurtsItself(teller, halt, hp);
		} else if (halt.kind == Kind::HealBlocked) {
			healBlocked(teller, halt);
		} else if (halt.kind == Kind::Item) {
			if (!asItStrikes(halt.held.kind)) {
				tellHeld(teller, halt.held, hp);
			}
		} else if (halt.kind == Kind::Eats) {
			eats(teller, halt);
		} else if (halt.kind == Kind::Soothed) {
			say(teller, {.entry = static_cast<std::uint16_t>(kSoothed + teller.form(halt.battler)), .side = halt.battler,
						 .ability = teller.who(halt.battler).ability,
						 .cured = halt.cured != 0 ? halt.cured : halt.calmed ? kCuredConfusion : kCuredLove});
		} else {
			tell(teller, halt);
		}
	}
}

void tellRoused(const StageTeller &teller, const sim::battle::Action &action, std::uint8_t b) {
	if (action.thawed || action.woken) {
		tell(teller, {.kind = action.thawed ? Kind::Thaws : Kind::Wakes, .battler = b});
	}
}

void tellFall(const StageTeller &teller, std::uint8_t b) {
	teller.beats.push_back(cry(cryOf(teller.who(b)), kCryFaint, b));
	teller.beats.push_back({Beat::Kind::Wait, 0, 0, 0, 0, teller.pacing.faint});
	teller.beats.push_back(saidOf(teller, static_cast<std::uint16_t>(kFainted + teller.form(b)), b, teller.pacing.hold));
}

}  // namespace pt::apps::battle_parts
