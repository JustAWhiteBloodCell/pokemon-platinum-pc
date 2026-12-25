#include "apps/battle_screen_next.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

// From the line's last letter: the row begins to fade, a sixteenth a pass. From the ball's opening: the HP box comes.
constexpr std::uint32_t kLettersToFade = 9, kOpenToBox = 29;

// The player's switch. From the last letter of the line that calls back: the sound; from that: the ball's colour washes
// the fighter, a sixteenth a pass, the open ball stands before it, it shrinks into it, and its HP box leaves.
constexpr std::uint32_t kLettersToBack = 9, kWashFrom = 2, kOpenBallFrom = 10, kShrinksFrom = 38, kBoxGoesFrom = 78;
constexpr std::size_t kShrinkSteps = 8, kBoxEach = 24, kBoxSteps = 6;
// From the last letter of the line that sends out: its ball opens; from that: it grows and its HP box comes. The hand is
// further left than the trainer's of the opening.
constexpr std::uint32_t kLettersToOut = 76, kOutToGrow = 5, kOutToBox = 11;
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
	if (*frames == at.opens + kGrownAt) {
		out.cries.push_back(1);
	}
	return out;
}

void stageNextFoe(BattleStage &stage, const NextFoe &next, const OpeningArt &art, std::uint16_t ball) {
	stage.pokemon[1].hidden = true;
	stage.hpBoxes[1].reset();
	if (!next.frames) {
		return;
	}
	const std::uint32_t now = *next.frames;
	const Clock at = clockOf(next);
	const auto faded = now < at.fades ? std::uint32_t{0} : (now - at.fades) / static_cast<std::uint32_t>(kPassFrames) + 1;
	if (faded < kMixParts) {
		placeFoeRow(stage, art, next.row, now, static_cast<std::uint8_t>(kMixParts - faded));
	}
	if (now >= at.thrown) {
		placeFoeBall(stage, art, now - at.thrown);
	}
	if (now >= at.opens) {
		stage.pokemon[1] = grownOut(art.colors, ball, now - at.opens);
	}
	if (now >= at.boxComes) {
		stage.hpBoxes[1] = boxComing(now - at.boxComes);
	}
}

BattleOpening::Heard OwnSwitch::step() {
	BattleOpening::Heard out;
	if (part == Part::None) {
		return out;
	}
	++frames;
	if (frames == (part == Part::GoesBack ? backLetters + kLettersToBack : outLetters + kLettersToOut)) {
		out.sounds.push_back({kBallOpenSound, kCryPanPlayer, {}});
	}
	if (part == Part::ComesOut && frames == outLetters + kLettersToOut + kOutToGrow + kGrownAt) {
		out.cries.push_back(0);
	}
	return out;
}

void stageOwnSwitch(BattleStage &stage, const OwnSwitch &own, const OpeningArt &art, std::uint16_t ball) {
	if (own.part == OwnSwitch::Part::None) {
		return;
	}
	PokemonShown &shown = stage.pokemon[0];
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
			stage.hpBoxes[0] = steps < kBoxSteps ? std::optional(static_cast<std::int32_t>(kBoxEach * steps)) : std::nullopt;
		}
		return;
	}
	const std::uint32_t opens = own.outLetters + kLettersToOut, now = own.frames;
	shown.hidden = true;
	stage.hpBoxes[0].reset();
	if (now + kPlayerBallOpensAt >= opens) {
		placePlayerBall(stage, art, now + kPlayerBallOpensAt - opens, kHandLeft);
	}
	if (now >= opens + kOutToGrow) {
		shown = grownOut(art.colors, ball, now - opens - kOutToGrow);
	}
	if (now >= opens + kOutToBox) {
		stage.hpBoxes[0] = boxComing(now - opens - kOutToBox);
	}
}

std::uint16_t sendingLine(const sim::battle::Battler &foe) {
	struct Row {
		std::uint32_t below;  // thousandths of the foe's HP left
		std::uint16_t line;
	};
	constexpr std::array<Row, 4> kLines{{{100, 982}, {325, 983}, {550, 981}, {775, 980}}};
	constexpr std::uint16_t kElse = 979;
	if (foe.hp == 0 || foe.maxHp == 0) {
		return kElse;
	}
	const std::uint32_t left = std::uint32_t{foe.hp} * 1000 / foe.maxHp;
	const auto *row = std::ranges::find_if(kLines, [&](const Row &r) { return left < r.below; });
	return row != kLines.end() ? row->line : kElse;
}

}  // namespace pt::apps
