#include "apps/battle_screen_next.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

// From the line's last letter: the row begins to fade, a sixteenth a pass. From the ball's opening: the cry and the HP box come.
constexpr std::uint32_t kLettersToFade = 9, kOpenToBox = 29, kOpenToCry = 19;

// The player's switch. From the last letter of the line that calls back: the sound; from that: the ball's colour washes
// the fighter, a sixteenth a pass, the open ball stands before it, it shrinks into it, and its HP box leaves.
constexpr std::uint32_t kLettersToBack = 9, kWashFrom = 2, kOpenBallFrom = 10, kShrinksFrom = 38, kBoxGoesFrom = 78;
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
		for (std::size_t n = 0; n < std::min<std::size_t>(sizes[k], kEach); ++n) {
			const auto at = static_cast<std::size_t>(std::find(places.begin(), places.begin() + static_cast<std::ptrdiff_t>(kept), n) - places.begin());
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

BattleOpening::Heard OwnSwitch::step() {
	BattleOpening::Heard out;
	if (part == Part::None) {
		return out;
	}
	++frames;
	if (frames == (part == Part::GoesBack ? backLetters + kLettersToBack : outLetters + kOutLettersToOpen)) {
		out.sounds.push_back({kBallOpenSound, kCryPanPlayer, {}});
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
		if (since >= kOpenBallFrom && since < kShrinksFrom) {
			placeOpenBall(stage, art);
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

}  // namespace pt::apps
