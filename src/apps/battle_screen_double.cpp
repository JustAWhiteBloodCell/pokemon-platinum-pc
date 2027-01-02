// The double battle's screen: its opening, its menus for two, its turns and its replacements.

#include "apps/battle_screen.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "sim/options.h"
#include "apps/menu_draw.h"
#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_arrivals.h"
#include "apps/battle_screen_aids.h"
#include "apps/battle_screen_begins.h"
#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_held.h"
#include "apps/battle_screen_statuses.h"

namespace pt::apps {

using namespace battle_parts;

namespace {

// A move's target field when it hits both foes (battle-doubles.md, Double battles).
constexpr std::uint16_t kBothFoes = 0x04;

Beat doubleLine(const DoubleScreen &screen, const BattleText &text, const Pacing &pacing, std::uint16_t bank,
				std::uint16_t entry, std::uint8_t battler, std::uint32_t after) {
	return line(text, pacing, bank, entry, battler, after, battlerName(screen.shown.battlers[battler & 3], text).size());
}

// The lines of a bench member's part of the experience: it has no bar. `risen` counts its levels over the turn.
void playBenchGain(DoubleScreen &screen, const sim::battle::Turn::MemberGain &g, std::uint8_t &risen, const BattleText &text,
				   const Pacing &pacing) {
	const Battler &member = screen.party[g.member];
	const auto side = static_cast<std::uint8_t>(kFirstMember + g.member);
	const std::size_t nameLength = battlerName(member, text).size();
	Beat gained = line(text, pacing, kBattleBank, kGained, side, pacing.hold, nameLength);
	gained.number = g.gain.experience;
	screen.beats.push_back(gained);
	for (std::uint8_t k = 0; k < g.gain.levels; ++k) {
		Beat grew = line(text, pacing, kBattleBank, kGrew, side, pacing.hold, nameLength);
		grew.number = static_cast<std::uint8_t>(member.level + ++risen);
		playLevel(screen.beats, grew, g.gain, k, pacing);
		playLearnt(screen.beats, g.gain, static_cast<std::uint8_t>(grew.number), side, nameLength, g.member, text, pacing);
	}
}

void lookAt(DoubleScreen &screen, const sim::battle::Data &data) {
	for (std::size_t b = 0; b < 4; ++b) {
		screen.female[b] = isFemale(screen.shown.battlers[b], data);
	}
	for (std::size_t k = 0; k < 2; ++k) {
		screen.looks[k] = fighterLooks(screen.shown.battlers[2 * k], data, false);
	}
}

// Does an Enter beat.
void enter(DoubleScreen &screen, const Beat &beat, const sim::battle::Data &data) {
	if (beat.number >= screen.entering.size()) {
		return;
	}
	const Battler &in = screen.entering[beat.number];
	screen.shown.battlers[beat.side & 3] = in;
	screen.away[beat.side & 3] = false, screen.dolls[beat.side & 3] = Doll::None;
	screen.drainHp[beat.side & 3] = std::uint32_t{in.hp} * 256;
	lookAt(screen, data);
}

class DoubleNewcomers {  // the members a turn's moves bring in (battle-view.md, Who comes in)
public:
	DoubleNewcomers(DoubleScreen &screen, const sim::battle::Turn &turn, const sim::battle::Data &data)
		: screen_(screen), before_(screen.shown) {
		screen_.entering.clear();
		for (std::size_t i = 0; i < turn.actions.size(); ++i) {
			const auto place = emptiedBy(data, turn.actions[i]);
			if (place && turn.actions[i].brought) {
				brought_[*place] = {.action = i, .battler = *place, .member = *turn.actions[i].brought, .dragged = dragsOut(data, turn.actions[i]),
									.wished = turn.gaveItself[*place].has_value()};
			}
		}
	}
	// The switches by choice, before any move, in the turn's order (battle-view.md, In a double battle).
	void switches(const sim::battle::Turn &turn, const BattleText &text, const Pacing &pacing) {
		screen_.switchedFoes = {};
		BattleState now = before_;
		for (const std::uint8_t b : turn.switchOrder) {
			const auto in = turn.switchedIn[b] ? waiting(before_, b, *turn.switchedIn[b]) : chosen(b);
			if (in && b % 2 == 0) {
				ownSideSwitches(b, *in, text, pacing);
			} else if (in) {
				trade(now, b, *turn.switchedIn[b]);
				foeSwitches(now, b, text, pacing);
			}
		}
	}
	// After action `i`: its newcomer takes its place in `shown`, for the lines after it, and in `hp`.
	void afterAction(std::size_t i, std::array<std::uint16_t, 4> &hp, const StageTeller &teller) {
		for (const auto &b : brought_) {
			const auto in = b && b->action == i ? joins(*b) : std::nullopt;
			if (!in) {
				continue;
			}
			if (b->wished) {  // Healing Wish's user falls before its next comes in
				tellWished(teller, b->battler, hp);
			}
			comesIn(b->battler, *in);
			hp[b->battler] = in->hp;
			if (b->wished) {
				tellWish(teller, b->battler, hp);
			}
			tellBrought(teller, b->battler, b->dragged, foesBySpeed(before_, b->battler), before_, hp);
		}
	}
	// The turn's beats are made: a newcomer has its moves, PP and stats as the turn left them, and `shown` is again who
	// is drawn as the beats begin.
	void finish(const std::optional<BattleState> &after) {
		for (const Beat &beat : screen_.beats) {
			if (after && beat.kind == Beat::Kind::Enter) {
				Battler &in = screen_.entering[beat.number];
				const Battler &now = after->battlers[beat.side & 3];
				if (sameOne(in, now)) {
					const std::uint16_t hp = in.hp;
					const std::uint8_t level = in.level;
					in = now;
					in.hp = hp;
					in.level = level;
				}
			}
		}
		screen_.shown = before_;
	}

private:
	// Who comes in as `b` says: of the player's party as the screen holds it, or of the bench.
	std::optional<Battler> joins(const auto &b) const {
		const bool own = (b.battler == 0 || (b.battler == 2 && !before_.multi)) && b.member < screen_.party.size();
		return own ? std::optional(screen_.party[b.member]) : benched(before_, static_cast<std::uint8_t>(b.battler % 2), b.member);
	}
	// The member the player picked for battler `b`.
	std::optional<Battler> chosen(std::uint8_t b) const {
		const auto &member = screen_.chosen[b / 2u].switchTo;
		return b % 2 == 0 && member && *member < screen_.party.size() ? std::optional(screen_.party[*member]) : std::nullopt;
	}
	// The member at `place` of battler `b`'s trainer's party, as it waits: the partner's, or one of two foes'.
	static std::optional<Battler> waiting(const BattleState &state, std::uint8_t b, std::uint8_t place) {
		const auto &places = b == 1 ? state.reserveMember : b == 2 ? state.partnerReserveMember : state.secondReserveMember;
		const auto &members = b == 1 ? state.reserve : b == 2 ? state.partnerReserve : state.secondReserve;
		const std::size_t count = b == 1 ? state.reserves : b == 2 ? state.partnerReserves : state.secondReserves;
		for (std::size_t i = 0; i < std::min(count, places.size()); ++i) {
			if (places[i] == place) {
				return members[i];
			}
		}
		return std::nullopt;
	}
	// Foe `b` changes places in `state` with its trainer's member at `place`, which waits.
	static void trade(BattleState &state, std::uint8_t b, std::uint8_t place) {
		auto &places = b == 1 ? state.reserveMember : state.secondReserveMember;
		auto &members = b == 1 ? state.reserve : state.secondReserve;
		std::uint8_t &out = b == 1 ? state.enemyMember : state.secondMember;
		const auto at = static_cast<std::size_t>(std::ranges::find(places, place) - places.begin());
		if (at < members.size()) {
			std::swap(state.battlers[b], members[at]);
			places[at] = std::exchange(out, place);
		}
	}
	// `line` calls battler `b` back; the next beat is `after` frames from its last letter.
	void goesBack(std::uint8_t b, Beat line, std::uint32_t after) {
		screen_.own[b].backLetters = line.out;
		screen_.own[b].battler = b;
		screen_.own[b].ofFour = true;
		line.frames = line.out = line.out + after;
		screen_.beats.push_back(ownPart(b, OwnSwitch::Part::GoesBack));
		screen_.beats.push_back(line);
	}
	void ownSideSwitches(std::uint8_t b, const Battler &in, const BattleText &text, const Pacing &pacing) {
		goesBack(b, line(text, pacing, kBattleBank, kCallsBackInDouble, b, 0, battlerName(screen_.shown.battlers[b], text).size()),
				 kBackToOutLine);
		comesIn(b, in);
		sendOwn(screen_, b, in, kOutLettersToTurn, text, pacing);
		screen_.beats.push_back(ownPart(b, OwnSwitch::Part::None));
		tellIn(b, text, pacing);
	}
	// `state` has the newcomer out.
	void foeSwitches(const BattleState &state, std::uint8_t b, const BattleText &text, const Pacing &pacing) {
		const auto &names = screen_.trainerNames[trainerOf(screen_, b)];
		const auto says = [&](std::uint16_t entry) {
			Beat said{.bank = kBattleBank, .entry = entry, .side = kFoeTrainer, .number = b};
			const std::size_t name = battlerName(screen_.shown.battlers[b], text).size();
			said.out = pacing.letter * lettersOf(text, kBattleBank, entry, {names[0].size(), names[1].size(), name, 0});
			return names[1].empty() ? wait(0) : said;  // a Frontier's trainer has no name in the bank
		};
		goesBack(b, says(kWithdrew), kBackToRow);
		const Battler &in = state.battlers[b];
		comesIn(b, in);
		screen_.beats.push_back(ownPart(b, OwnSwitch::Part::None));
		screen_.beats.push_back({.kind = Beat::Kind::NextFoe, .side = b, .number = Beat::kSwitchBegins});
		screen_.beats.push_back(wait(kNextRowToLine));
		Beat out = says(kSentOut);
		screen_.switchedFoes[b / 2u] = {.row = rowOfTwo({&state, &state}, {}, screen_.foeParty), .letters = out.out, .battler = b, .ofFour = true};
		out.frames = out.out = out.out + kNextLettersToOpen + kNextOpenToMenu + entranceWait(pacing, in.species, 1);
		screen_.beats.push_back(out);
		screen_.beats.push_back({.kind = Beat::Kind::NextFoe, .side = b, .number = Beat::kSwitchEnds});
		tellIn(b, text, pacing);
	}
	// What is said of battler `b`, just in: `shown` then has the HP the rocks left it.
	void tellIn(std::uint8_t b, const BattleText &text, const Pacing &pacing) {
		Battler &in = screen_.shown.battlers[b];
		tellComing(tellerOf(screen_, text, pacing), b, foesBySpeed(before_, b), before_, in.hp);
		in.hp = static_cast<std::uint16_t>(in.hp - lostToHazards(before_, b, in));
	}
	void comesIn(std::uint8_t battler, const Battler &in) {
		screen_.beats.push_back({.kind = Beat::Kind::Enter, .side = battler, .number = static_cast<std::uint32_t>(screen_.entering.size())});
		screen_.entering.push_back(in);
		screen_.shown.battlers[battler] = in;
	}
	struct Brought {
		std::size_t action = 0;
		std::uint8_t battler = 0, member = 0;
		bool dragged = false, wished = false;
	};
	DoubleScreen &screen_;
	BattleState before_;
	std::array<std::optional<Brought>, 4> brought_;
};

}  // namespace

namespace battle_parts {

std::size_t trainerOf(const DoubleScreen &screen, std::uint8_t battler) {
	const std::size_t k = battler / 2u & 1u;
	return screen.trainerNames[k][1].empty() ? 0 : k;
}

}  // namespace battle_parts

DoubleScreen openDouble(const BattleState &state, const sim::battle::Data &data) {
	DoubleScreen screen;
	screen.shown = state;
	for (std::size_t b = 0; b < 4; ++b) {
		screen.drainHp[b] = std::uint32_t{state.battlers[b].hp} * 256;
	}
	lookAt(screen, data);
	return screen;
}

void cryFoes(DoubleScreen &screen, const Pacing &pacing) {
	const auto due = [&](std::uint8_t b) { return cryWait(pacing, screen.shown.battlers[b].species, b) + (b == 3 ? kDoubleCryGap : 0); };
	const std::uint8_t first = due(3) < due(1) ? 3 : 1;
	std::uint32_t now = 0;
	std::vector<Beat> beats;
	for (const std::uint8_t b : {first, static_cast<std::uint8_t>(first ^ 2)}) {
		if (due(b) > now) {
			beats.push_back(wait(due(b) - now));
			now = due(b);
		}
		beats.push_back(cry(cryOf(screen.shown.battlers[b]), appearingCry(screen.shown.battlers[b]), b));
	}
	screen.beats.insert(screen.beats.begin(), beats.begin(), beats.end());
}

namespace {

// The frames a line of a double battle's opening stays once its letters are out: a page before another, two trainers'
// line about their Pokémon, one trainer's, two wild Pokémon's, a companion's; and the
// frames from a side's line to what follows, less the animation of the first and of the second of it (entranceWait; battle-view.md,
// Opening).
constexpr std::uint32_t kPageStays = 104, kEachSentStays = 120, kSentBothStays = 18, kPairStays = 141, kPartnerStays = 11;
constexpr std::uint32_t kFirstFoe = 70, kSecondFoe = 95, kFirstToMenu = 127, kSecondToMenu = 148;

// The frames from the start of the player's side's throw to the menu.
std::uint32_t throwsToMenu(const DoubleScreen &screen, const Pacing &pacing) {
	const auto entrance = [&](std::uint8_t b) { return entranceWait(pacing, screen.shown.battlers[b].species, b); };
	return std::max(kFirstToMenu + entrance(0), kSecondToMenu + entrance(2));
}

// The foes' balls as the battle opens: one trainer's from the first place on, two trainers' in three places each.
std::array<RowBall, kRowBalls> foesRow(const std::array<std::uint8_t, 2> &sizes, bool two) {
	std::array<RowBall, kRowBalls> out;
	out.fill(RowBall::Empty);
	const std::size_t each = two ? kRowBalls / 2 : kRowBalls;
	for (std::size_t k = 0; k < (two ? 2u : 1u); ++k) {
		std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(k * each), std::min<std::size_t>(sizes[k], each), RowBall::Well);
	}
	return out;
}

// Every page of `entry`, the last one shown `stays` frames; one that a key cannot cut short with `whole`.
std::uint32_t sayPages(DoubleScreen &screen, std::uint16_t entry, std::uint32_t stays, bool whole, const BattleText &text, const Pacing &pacing) {
	const formats::Message *message = messageOf(text, kBattleBank, entry);
	const std::uint16_t pages = message != nullptr ? pagesOf(*message) : std::uint16_t{0};
	const MessageBuffers names = doubleOpeningNames(screen, entry, text);
	std::uint32_t frames = 0;
	for (std::uint16_t page = 0; page < pages; ++page) {
		const std::uint32_t out = static_cast<std::uint32_t>(lettersOf(*message, page, names)) * pacing.letter;
		const std::uint32_t all = out + (page + 1 < pages ? kPageStays : stays);
		screen.beats.push_back({.bank = kBattleBank, .entry = entry, .side = kFoeTrainer, .frames = all, .out = whole ? all : out, .page = page});
		frames += all;
	}
	return frames;
}

// A line that no key ends, `least` frames long or more, however soon its letters are out.
void lastFor(Beat &said, std::uint32_t least) {
	said.least = least;
	said.frames = said.out = std::max(said.frames, least);
}

// Two wild Pokémon beside a companion (battle-view.md, Opening): both stand there from the start.
void playPairOpening(DoubleScreen &screen, const BattleText &text, const Pacing &pacing) {
	const auto entrance = [&](std::uint8_t b) { return entranceWait(pacing, screen.shown.battlers[b].species, b); };
	BattleOpening opening;
	opening.ofFour = true;
	opening.start(OpeningPart::Slide);
	screen.opening = opening;
	screen.beats = {wait(kStandsAt + std::max(entrance(1), entrance(3)))};
	sayPages(screen, kWildPair, kPairStays, false, text, pacing);
	sayPages(screen, kPartnerAndGo, kPartnerStays, true, text, pacing);
	screen.beats.insert(screen.beats.end(), {part(OpeningPart::PlayerThrow), wait(throwsToMenu(screen, pacing))});
}

}  // namespace

MessageBuffers battle_parts::doubleOpeningNames(const DoubleScreen &screen, std::uint16_t entry, const BattleText &text) {
	const auto &one = screen.trainerNames[0], &two = screen.trainerNames[1];
	const auto name = [&](std::size_t b) { return battlerName(screen.shown.battlers[b], text); };
	switch (entry) {
	case kSentBoth: return {one[0], one[1], name(1), name(3)};
	case kEachSent: return {one[0], one[1], name(1), two[0], two[1], name(3)};
	case kGoBoth: return {name(0), name(2)};
	case kWildPair: return {name(1), name(3)};
	case kPartnerAndGo: return {screen.partnerNames[0], screen.partnerNames[1], name(2), name(0)};
	default: return {one[0], one[1], two[0], two[1]};
	}
}

void playDoubleOpening(DoubleScreen &screen, const std::vector<Battler> &party, const BattleText &text, const Pacing &pacing) {
	if (screen.shown.kind == sim::battle::Kind::Wild) {
		playPairOpening(screen, text, pacing);
		tellOpeners(tellerOf(screen, text, pacing), screen.shown);
		return;
	}
	const bool two = screen.shown.twoTrainers, named = !screen.trainerNames[0][1].empty();
	BattleOpening opening;
	opening.trainer = opening.ofFour = true;
	opening.twoTrainers = two;
	opening.rows = {rowOf(party), foesRow(screen.foeParty, two)};
	opening.start(OpeningPart::Slide);
	screen.opening = opening;
	screen.beats = {wait(kRowsAt), part(OpeningPart::Rows), wait(kRowsToLine)};
	if (named) {
		sayPages(screen, two ? kBothChallenged : kChallenged, pacing.waited, false, text, pacing);
	} else {
		screen.beats.push_back(wait(kUnnamedStands));
	}
	screen.beats.insert(screen.beats.end(), {part(OpeningPart::FoeRowGone), part(OpeningPart::FoeThrow)});
	const std::uint32_t said = !named ? 0
							   : sayPages(screen, two ? kEachSent : kSentBoth, two ? kEachSentStays : kSentBothStays, true, text, pacing);
	const auto entrance = [&](std::uint8_t b) { return entranceWait(pacing, screen.shown.battlers[b].species, b); };
	if (const std::uint32_t stand = std::max(kFirstFoe + entrance(1), kSecondFoe + entrance(3)); said == 0) {
		screen.beats.push_back(wait(stand));
	} else {
		lastFor(screen.beats.back(), stand - std::min(stand, said - screen.beats.back().frames));
	}
	screen.beats.insert(screen.beats.end(), {part(OpeningPart::PlayerRowGone), part(OpeningPart::PlayerThrow)});
	const std::size_t go = screen.beats.size();
	sayPages(screen, kGoBoth, 0, true, text, pacing);
	const std::uint32_t menu = throwsToMenu(screen, pacing);
	if (screen.beats.size() > go) {
		screen.beats.back().frames = 0;
		lastFor(screen.beats.back(), menu);
	} else {
		screen.beats.push_back(wait(menu));
	}
	tellOpeners(tellerOf(screen, text, pacing), screen.shown);
}

void showDrain(DoubleScreen &screen, const DrainClock &clock) {
	if (clock.mode == HpDrain::Fast && screen.menu == BattleMenu::None && !screen.beats.empty() &&
		screen.beats.front().kind == Beat::Kind::Drain && screen.drainStart) {
		const Beat beat = screen.beats.front();
		screen.drainHp[beat.side & 3] = fastHp(screen.drainStart, screen.drainFrom, screen.drainHp[beat.side & 3], beat, clock);
	}
}

std::optional<std::array<sim::battle::Choice, 2>> stepDoubleScreen(DoubleScreen &screen, input::Actions pressed,
																			const sim::battle::Data &data, const Pacing &pacing,
																			const DrainClock &clock, const input::Pointer &pointer) {
	screen.sounds.clear();
	screen.cries.clear();
	screen.panned.clear();
	screen.stopped.clear();
	if (screen.done || screen.menu == BattleMenu::Pockets) {
		return std::nullopt;
	}
	if (screen.menu != BattleMenu::None) {
		const Battler &self = screen.shown.battlers[screen.asking];
		// As stepBattleScreen: a move key picks the move, the mouse points and clicks (controls.md, The PC interface).
		const std::optional<std::uint8_t> slot = moveKey(pressed);
		const bool asked = !screen.itemUse && (screen.menu == BattleMenu::Commands || screen.menu == BattleMenu::Moves);
		if (asked && slot && !screen.bars.held && !screen.bars.none && self.moves[*slot] != 0 && (self.pp[*slot] > 0 || screen.bars.of[*slot])) {
			screen.menu = BattleMenu::Moves;
			screen.move = *slot;
			pressed = confirmOnly();
		} else if (screen.menu == BattleMenu::Commands) {
			pressed = pointAt(kCommandGrid, screen.command, pressed, pointer);
		} else if (screen.menu == BattleMenu::Moves) {
			pressed = pointAt(kMoveGrid, screen.move, pressed, pointer);
		} else if (screen.menu == BattleMenu::Targets) {
			pressed = pointAt(kTargetGrid, screen.target, pressed, pointer);
		}
		if (pressed.any()) {
			screen.notice = screen.noEffect = false;
		}
		if (screen.menu == BattleMenu::Moves && screen.itemUse) {
			return stepDoubleItem(screen, pressed);
		}
		const bool confirm = input::has(pressed, Action::Confirm), cancel = input::has(pressed, Action::Cancel);
		if (screen.menu == BattleMenu::Members) {
			return stepDoubleMembers(screen, pressed);
		}
		if (screen.menu == BattleMenu::Targets) {
			if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
				screen.target ^= 1;
			}
			if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
				screen.target ^= 2;
			}
			const std::uint8_t at = kDoubleTargets[screen.target & 3];
			if (confirm && at % 2 == 1 && screen.shown.battlers[at].hp > 0) {
				return choose(screen, {screen.move, at});
			}
			if (cancel) {
				screen.menu = BattleMenu::Moves;
			}
			return std::nullopt;
		}
		std::uint8_t &cursor = screen.menu == BattleMenu::Commands ? screen.command : screen.move;
		if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
			cursor ^= 2;
		}
		if (input::has(pressed, Action::Left) || input::has(pressed, Action::Right)) {
			cursor ^= 1;
		}
		if (screen.menu == BattleMenu::Commands) {
			// The second battler's fourth command is Cancel in place of Run, as B: back to the first's commands.
			const bool back = screen.asking == 2 && screen.shown.battlers[0].hp > 0;
			const auto atOnce = confirm && screen.command == 0 ? playedAtOnce(screen, pacing) : std::nullopt;
			if (atOnce) {
				return choose(screen, {*atOnce, screen.bars.none ? static_cast<std::uint8_t>(screen.asking ^ 1) : screen.bars.heldTarget});
			}
			if (confirm && screen.command == 0) {
				screen.menu = BattleMenu::Moves;
			} else if (back && (cancel || (confirm && screen.command == 3))) {
				screen.asking = 0;
				screen.command = 0;
				screen.beats.clear();  // what the first's choice said
			} else if (confirm && screen.command == 2) {
				screen.menu = BattleMenu::Members;
				screen.member = screen.out[screen.asking / 2u & 1u];
				screen.switching = true;
			} else if (confirm && screen.command == 3) {
				const bool wild = screen.shown.kind == sim::battle::Kind::Wild;
				const auto barred = wild ? barredFromRunning(screen.shown, screen.bars, pacing) : std::nullopt;
				if (wild && !barred) {
					return choose(screen, {.run = true});
				}
				screen.menu = BattleMenu::None;
				if (barred) {
					screen.beats.push_back(*barred);
					return std::nullopt;
				}
				screen.beats.push_back({Beat::Kind::Line, kBattleBank, kNoRunning, 0, 0, pacing.hold * 2});
			} else if (confirm) {
				screen.menu = BattleMenu::Pockets;
			}
			return std::nullopt;
		}
		if (confirm) {
			const std::uint16_t move = self.moves[screen.move & 3];
			if (refused(screen, self, screen.move, pacing) || move == 0 || self.pp[screen.move & 3] == 0 || !sim::battle::played(move, data)) {
				return std::nullopt;
			}
			if (move < data.moves.size() && data.moves[move].target == kBothFoes) {
				return choose(screen, {screen.move, static_cast<std::uint8_t>(screen.asking ^ 1)});
			}
			screen.menu = BattleMenu::Targets;
			// On the left foe, or the right one when the left has fainted.
			screen.target = screen.shown.battlers[3].hp > 0 ? 0 : 1;
		} else if (cancel) {
			screen.menu = BattleMenu::Commands;
		}
		return std::nullopt;
	}
	stepLateCries(screen);
	if (screen.thrown) {
		++screen.thrown->frames;
	}
	for (const BattleOpening::Heard &now : {screen.opening ? screen.opening->step() : BattleOpening::Heard{},
											screen.nextFoes[0].step(), screen.nextFoes[1].step(), screen.own[0].step(), screen.own[1].step(),
											screen.own[2].step(), screen.own[3].step()}) {
		for (const PannedSound &sounded : now.sounds) {
			hear(screen.sounds, screen.panned, sound(sounded.sequence, sounded.pan));
		}
		for (const std::uint8_t b : now.cries) {
			appears(screen, screen.shown.battlers[b & 3], b, pacing);
		}
	}
	// Sounds, cries and who comes in take no frame of their own: they happen with the beat after them.
	while (!screen.beats.empty()) {
		const Beat &instant = screen.beats.front();
		const std::size_t place = instant.side / 2u & 1u;
		if (instant.kind == Beat::Kind::Enter) {
			enter(screen, instant, data);
		} else if (instant.kind == Beat::Kind::Opening) {
			if (screen.opening) {
				screen.opening->start(static_cast<OpeningPart>(instant.number));
			}
		} else if (instant.kind == Beat::Kind::NextFoe) {
			if (instant.number == Beat::kSwitchBegins || instant.number == Beat::kSwitchEnds) {
				std::swap(screen.nextFoes[place], screen.switchedFoes[place]);  // one that falls later in the turn waits there
			}
			if (instant.number != Beat::kSwitchEnds) {
				screen.nextFoes[place].empty = true;
				screen.nextFoes[place].frames = 0;
			}
		} else if (instant.kind == Beat::Kind::OwnSwitch) {
			screen.own[instant.side & 3u].start(static_cast<OwnSwitch::Part>(instant.number));
		} else if (instant.kind == Beat::Kind::Throw) {
			screen.thrown = BallThrow{static_cast<std::uint16_t>(instant.number), instant.side, instant.entry != 0, 0};
		} else if (instant.kind != Beat::Kind::Foe && !heard(screen, instant)) {  // the throw's stage hides the foe
			break;
		}
		screen.beats.pop_front();
	}
	if (screen.beats.empty()) {
		screen.line.reset();
		screen.opening.reset();
		if (screen.thrown && !screen.thrown->caught) {
			screen.thrown.reset();
		}
		if (screen.comers.empty()) {  // else they wait for the members' answer
			screen.nextFoes = {};
			screen.own = {};
		}
		if (screen.shown.over || screen.ending) {
			screen.done = true;
		} else if (screen.shown.replacing < 4) {
			if (!screen.sending) {
				screen.menu = BattleMenu::Members;
				screen.member = screen.out[screen.shown.replacing / 2u & 1u];
			}
		} else if (!reopened(screen) && !ask(screen, 0)) {
			screen.done = true;
		}
		return std::nullopt;
	}
	Beat &beat = screen.beats.front();
	if (beat.kind == Beat::Kind::Learn) {
		return std::nullopt;
	}
	bool finished = false;
	if (beat.kind == Beat::Kind::SendIn) {
		if (screen.coming) {
			screen.shown = *std::exchange(screen.coming, std::nullopt);
			for (std::size_t b = 0; b < 4; ++b) {
				screen.drainHp[b] = std::uint32_t{screen.shown.battlers[b].hp} * 256;
			}
			lookAt(screen, data);
		}
		finished = true;
	} else if (beat.kind == Beat::Kind::Drain) {
		const std::uint8_t b = beat.side & 3;
		finished = drainFrame(screen.drainHp[b], screen.drainStart, screen.drainFrom, screen.beatFrame, beat,
							  screen.shown.battlers[b].maxHp, pacing, clock);
		if (finished) {
			screen.shown.battlers[b].hp = beat.hp;
		}
	} else if (beat.kind == Beat::Kind::Trainer) {
		finished = slideTrainer(screen, beat, pacing);
	} else if (beat.kind == Beat::Kind::Level) {
		++screen.shown.battlers[beat.side & 3].level;
		finished = true;
	} else {
		if (beat.kind == Beat::Kind::Line) {
			screen.line = beat;
			screen.letterFrames = static_cast<std::uint8_t>(pacing.letter);
		}
		const bool cut = (beat.kind == Beat::Kind::Line || beat.kind == Beat::Kind::Stats) && screen.beatFrame >= beat.out &&
						 (input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel));
		finished = ++screen.beatFrame >= beat.frames || cut;
	}
	if (finished) {
		screen.beats.pop_front();
		screen.beatFrame = 0;
	}
	return std::nullopt;
}

void playDoubleTurn(DoubleScreen &screen, const sim::battle::Turn &turn, const std::optional<BattleState> &after,
					const sim::battle::Data &data, const BattleText &text, const Pacing &pacing, const MoveSounds *sounds,
					bool won) {
	screen.shown.arrivals = after ? after->arrivals : decltype(after->arrivals){};
	DoubleNewcomers newcomers(screen, turn, data);
	screen.comers.clear();
	newcomers.switches(turn, text, pacing);
	if (turn.thrown) {
		screen.thrownAt = screen.shown.battlers[1].hp > 0 ? 1 : 3;
		playThrow(screen, *turn.thrown, text, pacing, screen.thrownAt);
	}
	std::array<std::uint16_t, 4> hp{};
	for (std::size_t b = 0; b < 4; ++b) {
		hp[b] = screen.shown.battlers[b].hp;
	}
	const auto form = [kind = screen.shown.kind](std::uint8_t b) { return doubleForm(kind, b); };
	std::array<bool, 4> eaten{};
	const auto eat = [&](std::uint8_t b) {
		const Battler &x = screen.shown.battlers[b];
		const auto to = eaten[b] ? std::nullopt : berryHeal(x, after, b, hp[b], turn.berried[b]);
		if (to) {
			playBerry(screen.beats, text, pacing, b, form(b), battlerName(x, text).size(), x.item, *to);
			hp[b] = *to;
			eaten[b] = true;
		}
	};
	std::optional<std::uint8_t> lastUser;
	const StageTeller teller = tellerOf(screen, text, pacing);
	tellAids(teller, turn, true, hp);
	tellAids(teller, turn, false, hp);
	bool waits = false;  // the move's animation, for a stage that moves
	for (std::size_t i = 0; i < turn.actions.size(); ++i) {
		const sim::battle::Action &action = turn.actions[i];
		if (action.foreseen) {
			break;  // the last, told at the turn's end
		}
		tellBefore(teller, turn, i, hp, data, sounds);
		const std::uint8_t self = action.battler & 3, other = action.target & 3;
		const TwoTurnShown *twoTurn = twoTurnShown(data, action.move);
		const MoveSoundList &heard = soundsFor(sounds, pacing, data, action);
		if (leaves(data, action)) {
			playLeaving(teller, action, *twoTurn,
						doubleLine(screen, text, pacing, kBattleBank, static_cast<std::uint16_t>(twoTurn->line + form(self)),
								   self, pacing.hold),
						heard, picturesFor(sounds, pacing, data, action));
			lastUser = self;
			eat(self);
			continue;
		}
		const auto animate = [&] {
			playUsed(screen.beats, wait(usedHold(pacing, data, action.move)), heard, crierOf(screen.shown.battlers[self], pacing), self,
					 picturesFor(sounds, pacing, data, action));
		};
		const auto factorOf = [&](const sim::battle::Action &a) {
			const formats::move::Move *move = a.move < data.moves.size() ? &data.moves[a.move] : nullptr;
			return move != nullptr && move->power > 0 ? effectiveness(move->type, screen.shown.battlers[a.target & 3], data) : 100;
		};
		const std::uint32_t factor = factorOf(action);
		// A move that hits both foes is one Action a target, under one message.
		if (lastUser != self) {
			// One that does nothing to any target has no animation (battle-view.md, Playing).
			const bool lands = std::ranges::any_of(turn.actions, [&](const sim::battle::Action &a) {
				return a.battler == action.battler && !a.foreseen && landed(a) && factorOf(a) != 0;
			});
			// As in a single battle, one that first finds a stage at its limit or kept is not animated yet.
			waits = tellsFirst(std::span(turn.actions).subspan(i));
			const bool number = numbered(action, data);
			const Beat says = usedLine(action, form(self));
			const bool shows = lands && !waits && !number;
			const Beat used = doubleLine(screen, text, pacing, says.bank, says.entry, self, shows ? usedHold(pacing, data, action.move) : pacing.statusNoScene);
			playUsed(screen.beats, used, shows ? heard : MoveSoundList{}, crierOf(screen.shown.battlers[self], pacing), self,
					 shows ? picturesFor(sounds, pacing, data, action) : std::nullopt);
			playDrivenOff(screen.beats, data, action);
			if (twoTurn != nullptr) {
				playBack(screen.beats, lands && !heard.empty(), self);
			}
			if (number) {
				tellNumber(teller, action);
				if (lands) {
					animate();
				}
			}
			lastUser = self;
		}
		if (!landed(action)) {
			tellFailure(teller, action, hp);
			tellSpent(teller, action, hp);
			eat(self);
			continue;
		}
		tellHit(teller, action, factor, hp, animate, struckItems(teller, turn, i, hp));
		tellRoused(teller, action, other);
		tellBegun(teller, action, data, hp);
		tellHalts(teller, turn, i, hp, true);
		tellStages(teller, action, waits, animate);
		tellGiven(teller, action, hp);
		const bool costFall = tellTouchLosses(teller, turn, i, hp);
		eat(self);
		eat(other);
		tellFalls(teller, action, hp, action.damage > 0 && hp[other] == 0, costFall);
		newcomers.afterAction(i, hp, teller);
	}
	tellHalts(teller, turn, turn.actions.size(), hp);
	for (std::uint8_t b = 0; b < 4; ++b) {
		if (!eatsAtEnd(turn, b)) {
			eat(b);
		}
	}
	playEnds({.beats = screen.beats, .hp = hp,
			  .who = [&](std::uint8_t b) -> const Battler & { return screen.shown.battlers[b]; }, .form = form,
			  .eat = eat, .gains = [](const sim::battle::Turn::EndStep &) {},
			  .foreseen = [&](const sim::battle::Turn::EndStep &step) { tellForeseen(teller, turn.actions.at(step.count), hp); }},
			 turn.ends, text, pacing);
	std::array<std::uint8_t, 4> level{};
	for (std::size_t b = 0; b < 4; ++b) {
		level[b] = screen.shown.battlers[b].level;
	}
	std::vector<std::uint8_t> risen(screen.party.size());  // levels the bench's members have had
	for (const sim::battle::Turn::MemberGain &g : turn.gains) {
		if (g.gain.experience == 0) {
			continue;
		}
		if (g.battler == sim::battle::kNoBattler) {
			if (g.member < risen.size()) {
				playBenchGain(screen, g, risen[g.member], text, pacing);
			}
			continue;
		}
		const std::uint8_t b = g.battler & 3;
		Beat gained = doubleLine(screen, text, pacing, kBattleBank, kGained, b, pacing.hold);
		gained.number = g.gain.experience;
		screen.beats.push_back(gained);
		for (std::uint8_t k = 0; k < g.gain.levels; ++k) {
			screen.beats.push_back({Beat::Kind::Level, 0, 0, b, 0, 0});
			Beat grew = doubleLine(screen, text, pacing, kBattleBank, kGrew, b, pacing.hold);
			grew.number = ++level[b];
			playLevel(screen.beats, grew, g.gain, k, pacing);
			playLearnt(screen.beats, g.gain, level[b], b, battlerName(screen.shown.battlers[b], text).size(),
					   g.member, text, pacing);
		}
	}
	if (turn.ran && !tellSlipped(tellerOf(screen, text, pacing), screen.bars)) {
		screen.beats.push_back(doubleLine(screen, text, pacing, kBattleBank, kGotAway, 0, pacing.hold));
	}
	if (won && screen.shown.kind == sim::battle::Kind::Trainer) {
		screen.beats.push_back({Beat::Kind::Victory});  // after the experience (play-audio.md, The battles' music)
	}
	const std::array<Battler, 4> last = screen.shown.battlers;
	newcomers.finish(after);
	if (after) {
		// PP, stats and moves as the turn left them; HP and levels are drawn as the beats reach them.
		const BattleState before = screen.shown;
		bool settles = false;
		std::array<bool, 4> falls{};  // and another comes in, once every place has its member
		screen.shown = *after;
		BattleState coming = *after;
		for (std::uint8_t b = 0; b < 4; ++b) {
			const Battler &was = before.battlers[b], &now = after->battlers[b];
			falls[b] = after->kind == sim::battle::Kind::Trainer && hp[b] == 0 && now.hp > 0 && !sameOne(last[b], now);
			if (!sameOne(was, now)) {
				screen.shown.battlers[b] = was;  // another has its place from its beat on
			}
			screen.shown.battlers[b].hp = was.hp;
			screen.shown.battlers[b].level = was.level;
			if (falls[b]) {
				coming.battlers[b] = last[b];
				coming.battlers[b].hp = 0;
				screen.comers.push_back(b);
			} else {
				settles = settles || hp[b] != now.hp || !sameOne(last[b], now);
			}
		}
		if (settles) {
			// Who came in, and HP that no beat brought to the battle's (battle-view.md, Who comes in).
			screen.coming = std::move(coming);
			screen.beats.push_back({.kind = Beat::Kind::SendIn});
		}
		for (const std::uint8_t b : {std::uint8_t{1}, std::uint8_t{3}}) {
			// A foe behind this one is still down as this one's row shows.
			const std::array<bool, 2> down{false, b == 1 && falls[3]};
			screen.nextFoes[b / 2u] = {.row = rowOfTwo({&*after, down[1] ? &before : &*after}, down, screen.foeParty),
									   .battler = b, .ofFour = true};
		}
		settleAway(screen.beats, screen.away, *after, data);
		lookAt(screen, data);
		if (after->replacing >= sim::battle::kDoubleCount) {
			playComers(screen, *after, text, pacing);
		}
	}
	screen.ending = screen.ending || !after;
	playDolls(screen.beats, screen.dolls, after);
}

}  // namespace pt::apps
