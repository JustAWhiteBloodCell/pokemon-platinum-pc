#include "apps/battle_screen_next.h"

#include "apps/battle_screen.h"
#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_arrivals.h"
#include "apps/battle_screen_stages.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

// From the line's last letter: the row begins to fade, a sixteenth a pass. From the ball's opening: the cry and the HP box come.
constexpr std::uint32_t kLettersToFade = 9, kOpenToBox = 29, kOpenToCry = 19;

// The player's switch. From the last letter of the line that calls back: the sound; from that: the ball's colour washes
// the fighter, a sixteenth a pass, the open ball stands before it, it shrinks into it, and its HP box leaves.
constexpr std::uint32_t kLettersToBack = 9, kWashFrom = 2, kOpenBallFrom = 10, kShrinksFrom = 38, kBoxGoesFrom = 78;
// A foe's ball stands before it, shut, till it opens, and once more after that.
constexpr std::uint32_t kFoeBallStandsFrom = 4, kFoeBallStandsTo = 72;
constexpr std::size_t kShrinkSteps = 8, kBoxEach = 24, kBoxSteps = 6;
// From the last letter of the line that sends out: its ball opens; from that: it grows and its HP box comes. The hand is
// further left than the trainer's of the opening.
constexpr std::uint32_t kOutToGrow = 5, kOutToBox = 11;
constexpr std::int64_t kHandLeft = 9;

struct Clock {
	std::uint32_t fades, thrown, opens, boxComes;
};

Clock clockOf(const NextFoe &next) {
	const std::uint32_t out = kNextRowToLine + next.letters, opens = out + kNextLettersToOpen;
	return {out + kLettersToFade, opens - kFoeBallOpensAt, opens, opens + kOpenToBox};
}

RowBall ballOf(const sim::battle::Battler &member) {
	return member.hp == 0 ? RowBall::Fainted : member.status != 0 ? RowBall::Status : RowBall::Well;
}

}  // namespace

std::array<RowBall, kRowBalls> nextRow(const sim::battle::BattleState &state) {
	std::array<RowBall, kRowBalls> out;
	out.fill(RowBall::Empty);
	// Who is neither out nor in reserve has fallen.
	std::fill_n(out.begin(), std::min<std::size_t>(state.enemyParty, kRowBalls), RowBall::Fainted);
	for (std::size_t k = 0; k < std::min<std::size_t>(state.reserves, state.reserve.size()); ++k) {
		if (state.reserveMember[k] < out.size()) {
			out[state.reserveMember[k]] = ballOf(state.reserve[k]);
		}
	}
	if (state.enemyMember < out.size()) {
		out[state.enemyMember] = ballOf(state.battlers[1]);
		std::swap(out[0], out[state.enemyMember]);
	}
	return out;
}

std::array<RowBall, kRowBalls> rowOfTwo(const std::array<const sim::battle::BattleState *, 2> &states,
										const std::array<bool, 2> &waits, const std::array<std::uint8_t, 2> &sizes) {
	std::array<RowBall, kRowBalls> out;
	out.fill(RowBall::Empty);
	const auto fighter = [&](std::size_t k) { return waits[k] ? RowBall::Fainted : ballOf(states[k]->battlers[2 * k + 1]); };
	if (!states[0]->multi && !states[0]->twoTrainers) {
		const sim::battle::BattleState &state = *states[0];
		const std::size_t size = std::min<std::size_t>(sizes[0], kRowBalls), kept = std::min<std::size_t>(state.reserves, state.reserve.size());
		for (std::size_t n = 0; n < size; ++n) {
			out[n] = n < 2 ? fighter(n) : n - 2 < kept ? ballOf(state.reserve[n - 2]) : RowBall::Fainted;
		}
		return out;
	}
	constexpr std::size_t kEach = kRowBalls / 2;
	for (std::size_t k = 0; k < 2; ++k) {
		const auto &bench = k == 0 ? states[k]->reserve : states[k]->secondReserve;
		const auto &places = k == 0 ? states[k]->reserveMember : states[k]->secondReserveMember;
		const std::size_t kept = std::min<std::size_t>(k == 0 ? states[k]->reserves : states[k]->secondReserves, bench.size());
		const std::size_t fighting = k == 0 ? states[k]->enemyMember : states[k]->secondMember;
		for (std::size_t n = 0; n < std::min<std::size_t>(sizes[k], kEach); ++n) {
			const std::size_t place = n == fighting ? 0 : n;  // the one that is out has changed places with the first
			const auto at = static_cast<std::size_t>(std::find(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(kept), place) - places.begin());
			out[kEach * k + n] = n == 0 ? fighter(k) : at < kept ? ballOf(bench[at]) : RowBall::Fainted;
		}
	}
	return out;
}

BattleOpening::Heard NextFoe::step() {
	BattleOpening::Heard out;
	if (!frames) {
		return out;
	}
	++*frames;
	const Clock at = clockOf(*this);
	if (*frames == 1) {
		out.sounds.push_back({kBallRowSound, 0, {}});
	}
	if (*frames == at.opens) {
		out.sounds.push_back({kBallOpenSound, kCryPanFoe, {}});
	}
	if (*frames == at.opens + kOpenToCry) {
		out.cries.push_back(battler);
	}
	return out;
}

void stageNextFoe(BattleStage &stage, const NextFoe &next, const OpeningArt &art, std::uint16_t ball) {
	PokemonShown &shown = stage.pokemon[next.battler & 3];
	auto &box = stage.hpBoxes[next.battler & 3];
	const BallPlace place = ballPlace(next.battler, next.ofFour);
	shown.hidden = true;
	box.reset();
	if (!next.frames) {
		return;
	}
	const std::uint32_t now = *next.frames;
	const Clock at = clockOf(next);
	const auto faded = now < at.fades ? std::uint32_t{0} : (now - at.fades) / static_cast<std::uint32_t>(kPassFrames) + 1;
	if (faded < kMixParts) {
		placeFoeRow(stage, art, next.row, now, static_cast<std::uint8_t>(kMixParts - faded), place.rowUp);
	}
	if (now >= at.thrown) {
		placeFoeBall(stage, art, now - at.thrown, place);
	}
	if (now >= at.opens) {
		shown = grownOut(art.colors, ball, now - at.opens);
	}
	if (now >= at.boxComes) {
		box = boxComing(now - at.boxComes);
	}
}

void NextFoe::hasten(std::uint32_t early) {
	if (frames && *frames <= kNextRowToLine + letters) {  // the line that prints is this one's
		letters -= std::min(letters, early);
	}
}

void OwnSwitch::hasten(std::uint32_t early) {
	std::uint32_t &letters = part == Part::GoesBack ? backLetters : outLetters;
	if (part != Part::None && frames <= letters) {
		letters -= std::min(letters, early);
	}
}

BattleOpening::Heard OwnSwitch::step() {
	BattleOpening::Heard out;
	if (part == Part::None) {
		return out;
	}
	++frames;
	if (frames == (part == Part::GoesBack ? backLetters + kLettersToBack : outLetters + kOutLettersToOpen)) {
		out.sounds.push_back({kBallOpenSound, battler % 2 == 0 ? kCryPanPlayer : kCryPanFoe, {}});
	}
	if (part == Part::ComesOut && frames == outLetters + kOutLettersToOpen + kOutToGrow + kGrownAt) {
		out.cries.push_back(battler);
	}
	return out;
}

void stageOwnSwitch(BattleStage &stage, const OwnSwitch &own, const OpeningArt &art, std::uint16_t ball) {
	if (own.part == OwnSwitch::Part::None) {
		return;
	}
	PokemonShown &shown = stage.pokemon[own.battler & 3];
	auto &box = stage.hpBoxes[own.battler & 3];
	if (own.part == OwnSwitch::Part::GoesBack) {
		const std::uint32_t begins = own.backLetters + kLettersToBack;
		const std::uint32_t since = own.frames - std::min(own.frames, begins);
		shown.tint = {art.colors[ball < art.colors.size() ? ball : sim::battle::kPokeBall],
					  static_cast<std::uint8_t>(std::min<std::size_t>(passesIn(since - std::min(since, kWashFrom)), kMixParts))};
		if (since >= kShrinksFrom) {
			const std::size_t steps = passesIn(since - kShrinksFrom) + 1;
			shown.size = steps < kShrinkSteps ? static_cast<std::uint32_t>(kFullPokemonSize - kFullPokemonSize / kShrinkSteps * steps) : 0;
			shown.hidden = shown.size == 0;
		}
		const bool open = since >= kOpenBallFrom && since < kShrinksFrom;
		if (open || (own.battler % 2 == 1 && since >= kFoeBallStandsFrom && since < kFoeBallStandsTo)) {
			placeStandingBall(stage, art, own.battler, own.ofFour, open);
		}
		if (since >= kBoxGoesFrom) {
			const std::size_t steps = passesIn(since - kBoxGoesFrom) + 1;
			box = steps < kBoxSteps ? std::optional(static_cast<std::int32_t>(kBoxEach * steps)) : std::nullopt;
		}
		return;
	}
	const std::uint32_t opens = own.outLetters + kOutLettersToOpen, now = own.frames;
	shown.hidden = true;
	box.reset();
	if (now + kPlayerBallOpensAt >= opens) {
		placePlayerBall(stage, art.ball[0], now + kPlayerBallOpensAt - opens, kHandLeft, ballPlace(own.battler, own.ofFour));
	}
	if (now >= opens + kOutToGrow) {
		shown = grownOut(art.colors, ball, now - opens - kOutToGrow);
	}
	if (now >= opens + kOutToBox) {
		box = boxComing(now - opens - kOutToBox);
	}
}

namespace {

struct LineBelow {
	std::uint32_t below;
	std::uint16_t line;
};

// The line of the first row `share` is under, else `other`.
template <std::size_t N>
std::uint16_t lineBelow(const std::array<LineBelow, N> &rows, std::uint32_t share, std::uint16_t other) {
	const auto *row = std::ranges::find_if(rows, [&](const LineBelow &r) { return share < r.below; });
	return row != rows.end() ? row->line : other;
}

}  // namespace

std::uint16_t callingLine(const sim::battle::BattleState &state) {
	constexpr std::array<LineBelow, 4> kLines{{{1, 984}, {25, 985}, {50, 988}, {75, 986}}};  // percent of its HP lost
	constexpr std::uint16_t kElse = 987;
	if (state.foeHpSeen == 0) {
		return kLines[0].line;
	}
	const std::int32_t seen = state.foeHpSeen, lost = (seen - state.battlers[1].hp) * 100 / seen;
	return lost < 0 ? kElse : lineBelow(kLines, static_cast<std::uint32_t>(lost), kElse);  // healed: as most of it lost
}

std::uint16_t sendingLine(const sim::battle::Battler &foe) {
	constexpr std::array<LineBelow, 4> kLines{{{100, 982}, {325, 983}, {550, 981}, {775, 980}}};  // thousandths left
	constexpr std::uint16_t kElse = 979;
	return foe.hp == 0 || foe.maxHp == 0 ? kElse : lineBelow(kLines, std::uint32_t{foe.hp} * 1000 / foe.maxHp, kElse);
}

namespace battle_parts {

Beat ownPart(std::uint8_t battler, OwnSwitch::Part which) {
	return {.kind = Beat::Kind::OwnSwitch, .side = battler, .number = std::to_underlying(which)};
}

void sendOwn(DoubleScreen &screen, std::uint8_t b, const Battler &in, std::uint32_t after, const BattleText &text, const Pacing &pacing) {
	Beat go = line(text, pacing, kBattleBank, kGo, b, 0, battlerName(in, text).size());
	OwnSwitch &own = screen.own[b & 3u];
	own.outLetters = go.out;
	own.battler = b;
	own.ofFour = true;
	go.frames = go.out = go.out + after + cryWait(pacing, in.species, b);
	screen.beats.push_back(ownPart(b, OwnSwitch::Part::ComesOut));
	screen.beats.push_back(go);
}

void playComers(DoubleScreen &screen, const BattleState &after, const BattleText &text, const Pacing &pacing) {
	std::ranges::sort(screen.comers);
	for (std::size_t i = 0; i < screen.comers.size(); ++i) {
		const std::uint8_t b = screen.comers[i];
		const bool foe = b % 2 == 1, last = i + 1 == screen.comers.size();
		const Battler &in = after.battlers[b];
		const std::size_t place = b / 2u, name = battlerName(in, text).size();
		screen.beats.push_back({.kind = Beat::Kind::Enter, .side = b, .number = static_cast<std::uint32_t>(screen.entering.size())});
		screen.entering.push_back(in);
		screen.entering.back().hp = static_cast<std::uint16_t>(in.hp + lostToHazards(after, b, in));
		if (!foe) {
			sendOwn(screen, b, in, last ? kOutLettersToTurn : kOutLettersToOpen + kOutOpenToNext, text, pacing);
			continue;
		}
		const std::uint32_t toNext = kNextLettersToOpen + (last ? kNextOpenToMenu : kNextOpenToNext) + entranceWait(pacing, in.species, b);
		const auto &names = screen.trainerNames[trainerOf(screen, b)];
		screen.beats.push_back({.kind = Beat::Kind::NextFoe, .side = b, .number = 1});
		screen.beats.push_back(wait(kNextRowToLine));
		if (names[1].empty()) {  // a Frontier's trainer has no name in the bank
			screen.beats.push_back(wait(toNext));
			continue;
		}
		Beat said{.bank = kBattleBank, .entry = kSentOut, .side = kFoeTrainer, .number = b};
		screen.nextFoes[place].letters = pacing.letter * lettersOf(text, kBattleBank, kSentOut, {names[0].size(), names[1].size(), name, 0});
		said.frames = said.out = screen.nextFoes[place].letters + toNext;
		screen.beats.push_back(said);
	}
	StageTeller teller = tellerOf(screen, text, pacing);
	teller.who = [&after](std::uint8_t b) -> const Battler & { return after.battlers[b & 3]; };
	for (const std::uint8_t b : screen.comers) {
		const Battler &in = after.battlers[b];
		tellComing(teller, b, foesBySpeed(after, b), after, static_cast<std::uint16_t>(in.hp + lostToHazards(after, b, in)));
	}
	screen.comers.clear();
}

}  // namespace battle_parts

void playDoubleReplace(DoubleScreen &screen, const sim::battle::BattleState &after, const BattleText &text, const Pacing &pacing) {
	screen.comers.push_back(screen.shown.replacing & 3);
	screen.sending.reset();
	const std::array<sim::battle::Battler, 4> drawn = screen.shown.battlers;
	screen.shown = after;
	screen.shown.battlers = drawn;
	battle_parts::playComers(screen, after, text, pacing);  // with both down the members show again after these
}

}  // namespace pt::apps
