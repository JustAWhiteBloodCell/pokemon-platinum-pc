#include "apps/battle_opening.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// The passes begun `from` frames into a part of `frames`, 0 before.
std::int64_t passes(std::uint32_t frames, std::int64_t from) {
	return std::max<std::int64_t>(0, (std::int64_t{frames} - from + kPassFrames) / kPassFrames);
}

constexpr std::uint16_t kBlack = 0, kWhite = 0x7FFF;

// The slide: frames from its start.
constexpr std::int64_t kSlideFrom = 54, kSlidePasses = 34, kSlideStep = 8, kDriftStep = 4, kDriftMost = 132;
constexpr std::int64_t kColorsFrom = 58, kBoxFrom = 102, kColorStep = 2;
constexpr std::uint8_t kFoeDark = 8;
constexpr std::int64_t kFoeLitFrom = 124;
constexpr std::uint32_t kFirstRush = 1, kSecondRush = 44, kSlideStands = 122;
constexpr std::uint16_t kFirstRushSound = 0x84F, kSecondRushSound = 0x850;

// The rows of balls.
constexpr std::int64_t kRowFrom = 4, kRowStep = 18, kBallWait = 5, kBallEach = 3, kSpreadAfter = 24, kSpreadStep = 6;
constexpr std::int64_t kTurn = 8;  // a rolling ball's pictures
constexpr std::int64_t kLeaveFrom = 6, kLeaveStill = 4, kBarLeaves = 4, kBallLeaves = 12, kLeaveFades = 12, kRowGoneAt = 44;
constexpr std::uint16_t kBallSound = 0x712, kEmptySound = 0x713;
constexpr std::size_t kEmptyCell = 24, kFoeBar = 25, kPlayerBar = 26, kRowCells = 27;
struct RowPlace {
	std::int64_t barFrom, barTo, barY, ballFrom, ballTo, ballEach, spreadTo, spreadEach, ballY;
	std::int64_t way;  // the way it comes in: 1 to the right
	std::size_t bar;
};
constexpr std::array<RowPlace, 2> kRows{{{352, 224, 120, 276, 156, 15, 162, 16, 114, -1, kPlayerBar},
										 {-96, 32, 56, -20, 100, -15, 94, -16, 50, 1, kFoeBar}}};

// The trainers.
constexpr std::int64_t kTrainerStep = 5, kPictureSize = 80;
constexpr std::int64_t kFoeTrainerTop = 10, kFoeLeavesFrom = 3, kFoeGoneAt = 296;
// The middle of the one trainer's picture, and of each of two.
constexpr std::int64_t kFoeTrainerAt = 192;
constexpr std::array<std::int64_t, 2> kFoeTrainersAt{216, 176};
constexpr std::int64_t kBackLeft = 24, kBackTop = 64, kBackLeavesFrom = 5;
constexpr std::uint32_t kBackGoneAt = 45;
// Each picture of the throw and the frame it shows from.
constexpr std::array<std::uint32_t, 8> kThrowPictures{0, 11, 27, 33, 35, 39, 41, 43};

// The balls. The player's is held for a while, then flies from the hand over an arc and hangs at its top.
constexpr std::uint32_t kHeldFrom = 11, kHeldUntil = 19, kFliesFrom = 33, kPlayerBallGone = 96;
constexpr std::int64_t kHandLeft = -34, kHandTop = 12;
constexpr std::int64_t kFlight = 20, kTop = 10, kHangs = 4, kArc = 48;
constexpr std::array<std::int64_t, 2> kHand{39, 100}, kLanding{64, 142}, kFoeBallAt{192, 86};
// By battler, in a double battle.
constexpr std::array<BallPlace, 4> kPlacesOfFour{{{40, 144}, {216, 88, 36}, {80, 152}, {176, 80}}};
constexpr std::int64_t kBallWhitens = 2, kBallWhitest = 14;
constexpr std::uint32_t kFoeBallFrom = 3, kFoeBallOpens = 52, kFoeBallGone = 62;
constexpr std::int64_t kEighth = 0x2000, kFirstEighth = 3;  // the game draws the angle; these are one throw's
constexpr std::int64_t kFirstOfRound = 2;

// From a throw to the ball's opening, and the HP box's coming; from an opening to the Pokémon's full size.
constexpr std::array<std::uint32_t, 2> kThrowOpens{kPlayerBallOpensAt, kFoeBallOpensAt}, kThrowBox{98, 114}, kThrowBoxOfFour{99, 118};
constexpr std::uint32_t kSecondBoxAfter = 12;
constexpr std::int64_t kBoxOff = 160, kBoxStep = 24, kBoxMoves = 2;

constexpr std::array<OpeningPart, 2> kThrows{OpeningPart::PlayerThrow, OpeningPart::FoeThrow},
	kGone{OpeningPart::PlayerRowGone, OpeningPart::FoeRowGone};

std::int8_t panOf(std::size_t side) { return side == 0 ? kCryPanPlayer : kCryPanFoe; }

// The pass on which ball `n` stops, counted as the row's.
std::int64_t stopsAt(const RowPlace &row, std::int64_t n) {
	const std::int64_t way = std::abs(row.ballTo + row.ballEach * n - row.ballFrom);
	return kBallWait + kBallEach * n + (way + kRowStep - 1) / kRowStep;
}

std::int64_t toward(std::int64_t from, std::int64_t to, std::int64_t step) {
	return from < to ? std::min(to, from + step) : std::max(to, from - step);
}

struct RowPicture {
	std::size_t cell = 0;
	std::int64_t x = 0;
};

// Ball `n` of a row `pass` passes after it began to come, none before it moves.
std::optional<RowPicture> comingBall(const RowPlace &row, RowBall ball, std::int64_t n, std::int64_t pass) {
	const std::int64_t moved = pass - kBallWait - kBallEach * n;
	if (moved < 1) {
		return std::nullopt;
	}
	const std::int64_t stop = row.ballTo + row.ballEach * n, last = row.spreadTo + row.spreadEach * n;
	std::int64_t x = toward(row.ballFrom, stop, kRowStep * moved), turned = row.way > 0 ? -1 - moved : 1 + moved;
	if (pass > kSpreadAfter) {
		x = toward(stop, last, kSpreadStep * (pass - kSpreadAfter));
		turned = x == last ? 0 : row.way * (pass - kSpreadAfter - 1);
	}
	const auto turn = static_cast<std::size_t>((turned % kTurn + kTurn) % kTurn);
	return RowPicture{ball == RowBall::Empty ? kEmptyCell : static_cast<std::size_t>(ball) * static_cast<std::size_t>(kTurn) + turn, x};
}

void place(BattleStage &stage, const formats::Image &picture, std::int64_t left, std::int64_t top,
		   std::uint8_t opacity = kMixParts, Tint tint = {}) {
	stage.pictures.push_back({picture, static_cast<std::int32_t>(left), static_cast<std::int32_t>(top), opacity, tint});
}

// A picture of the rows', its cell's middle at (x, y).
void placeRow(BattleStage &stage, const OpeningArt &art, std::size_t cell, std::int64_t x, std::int64_t y, std::uint8_t opacity) {
	if (cell < art.row.size()) {
		place(stage, art.row[cell], x - art.row[cell].width / 2, y - art.row[cell].height / 2, opacity);
	}
}

void placeRows(BattleStage &stage, const BattleOpening &opening, const OpeningArt &art) {
	const auto coming = opening.since(OpeningPart::Rows);
	if (!coming) {
		return;
	}
	for (std::size_t side = 0; side < kRows.size(); ++side) {
		const RowPlace &row = kRows[side];
		const std::int64_t pass = passes(*coming, kRowFrom);
		const auto going = opening.since(kGone[side]);
		if (pass < 1 || (going && *going >= kRowGoneAt)) {
			continue;
		}
		const std::int64_t left = going ? std::max<std::int64_t>(0, passes(*going, kLeaveFrom) - kLeaveStill) : 0;
		const auto opacity = static_cast<std::uint8_t>(kMixParts - (going ? std::min<std::int64_t>(passes(*going, kLeaveFades), kMixParts) : 0));
		placeRow(stage, art, row.bar, toward(row.barFrom, row.barTo, kRowStep * pass) + row.way * kBarLeaves * left, row.barY, opacity);
		for (std::size_t n = 0; n < kRowBalls; ++n) {
			const auto at = static_cast<std::int64_t>(n);
			if (auto ball = comingBall(row, opening.rows[side][n], at, pass)) {
				if (const std::int64_t rolled = left - kBallEach * at; rolled > 0) {
					ball->x += row.way * kBallLeaves * rolled;
					if (ball->cell < kEmptyCell) {
						const auto turn = static_cast<std::size_t>(((row.way * rolled) % kTurn + kTurn) % kTurn);
						ball->cell = ball->cell / static_cast<std::size_t>(kTurn) * static_cast<std::size_t>(kTurn) + turn;
					}
				}
				placeRow(stage, art, ball->cell, ball->x, row.ballY, opacity);
			}
		}
	}
}

// Where the player's ball is `frames` after it left the hand, and how white.
struct Flight {
	std::int64_t x = 0, y = 0;
	std::uint8_t white = 0;
	std::int64_t eighths = 0;  // of a turn: twice as fast once it is past the arc
};
Flight flightOf(std::uint32_t frames, std::int64_t hand, const BallPlace &to) {
	const std::int64_t pass = std::int64_t{frames} / kPassFrames;
	const std::int64_t hung = std::clamp<std::int64_t>(pass - kTop, 0, kHangs);
	const std::int64_t count = pass - hung, step = std::min(count, kFlight);
	const double up = static_cast<double>(kArc) * std::sin(std::numbers::pi * static_cast<double>(step) / static_cast<double>(kFlight));
	const double y = static_cast<double>(kHand[1] * kFlight + (to.y - kHand[1]) * step) / static_cast<double>(kFlight) - up;
	return {hand + (to.x - hand) * step / kFlight, static_cast<std::int64_t>(y),
			static_cast<std::uint8_t>(std::clamp<std::int64_t>(kBallWhitens * (count - kFlight), 0, kBallWhitest)),
			kFirstEighth + pass + std::max<std::int64_t>(0, pass - kFlight - 1)};
}

void placePlayer(BattleStage &stage, const BattleOpening &opening, const OpeningArt &art) {
	const std::uint32_t frames = opening.since(OpeningPart::PlayerThrow).value_or(0);
	const std::int64_t left = kBackLeft + stage.slide - kTrainerStep * passes(frames, kBackLeavesFrom) * (opening.since(OpeningPart::PlayerThrow) ? 1 : 0);
	if (frames < kBackGoneAt && !art.back.empty()) {
		std::size_t picture = 0;
		while (picture + 1 < std::min(kThrowPictures.size(), art.back.size()) && frames >= kThrowPictures[picture + 1]) {
			++picture;
		}
		place(stage, art.back[picture], left, kBackTop);
	}
	if (frames >= kHeldFrom && frames < kHeldUntil) {
		placeBall(stage, art.ball[0], 0, left + kPictureSize / 2 + kHandLeft, kBackTop + kPictureSize / 2 + kHandTop);
	} else {
		placePlayerBall(stage, art.ball[0], frames, kHand[0], ballPlace(0, opening.ofFour));
		if (opening.ofFour) {
			placePlayerBall(stage, art.second.empty() ? art.ball[0] : art.second, frames, kHand[0], ballPlace(2, true), kSecondBallAfter);
		}
	}
}

void placeFoe(BattleStage &stage, const BattleOpening &opening, const OpeningArt &art, const std::array<formats::Image, 2> &trainers) {
	const auto thrown = opening.since(OpeningPart::FoeThrow);
	const std::int64_t left = thrown ? passes(*thrown, kFoeLeavesFrom) : 0;
	for (std::size_t k = opening.twoTrainers ? 2 : 1; k-- > 0;) {  // the first is over the second
		const std::int64_t x = (opening.twoTrainers ? kFoeTrainersAt[k] : kFoeTrainerAt) + kTrainerStep * left;
		if (x < kFoeGoneAt) {
			place(stage, trainers[k], x - kPictureSize / 2 - stage.slide, kFoeTrainerTop);
		}
	}
	if (!thrown) {
		return;
	}
	if (opening.ofFour) {
		// The second lies there as the first does, and opens later.
		const std::uint32_t second = *thrown < kFoeBallFrom ? *thrown : std::max(kFoeBallFrom, *thrown - std::min(*thrown, kSecondBallAfter));
		placeFoeBall(stage, art, second, ballPlace(3, true));
	}
	placeFoeBall(stage, art, *thrown, ballPlace(1, opening.ofFour));
}

}  // namespace

BallPlace ballPlace(std::uint8_t battler, bool ofFour) {
	if (ofFour) {
		return kPlacesOfFour[battler % kPlacesOfFour.size()];
	}
	return battler == 0 ? BallPlace{kLanding[0], kLanding[1]} : BallPlace{kFoeBallAt[0], kFoeBallAt[1]};
}

void placePlayerBall(BattleStage &stage, const std::vector<formats::Image> &pictures, std::uint32_t frames, std::int64_t hand,
					 const BallPlace &to, std::uint32_t later) {
	if (frames >= kFliesFrom && frames < kPlayerBallGone + later) {
		const Flight ball = flightOf(frames - kFliesFrom, hand, to);
		const std::int64_t pass = std::int64_t{frames - kFliesFrom} / kPassFrames;
		placeBall(stage, pictures, rollingCell(kFirstOfRound + pass), ball.x, ball.y, {kWhite, ball.white},
				  static_cast<std::int32_t>(ball.eighths * kEighth));
	}
}

void placeStandingBall(BattleStage &stage, const OpeningArt &art, std::uint8_t battler, bool ofFour, bool open) {
	const BallPlace at = ballPlace(battler, ofFour);
	placeBall(stage, art.ball[battler % 2u], open ? kHalfOpenCell : 0, at.x, at.y);
}

void placeFoeBall(BattleStage &stage, const OpeningArt &art, std::uint32_t frames, const BallPlace &at) {
	if (frames >= kFoeBallFrom && frames < kFoeBallGone) {
		placeBall(stage, art.ball[1], frames >= kFoeBallOpens ? kHalfOpenCell : 0, at.x, at.y);
	}
}

void placeFoeRow(BattleStage &stage, const OpeningArt &art, const std::array<RowBall, kRowBalls> &row,
				 std::uint32_t frames, std::uint8_t opacity, std::int64_t up) {
	const RowPlace &at = kRows[1];
	const std::int64_t moved = kRowStep * passes(frames, kRowFrom);
	if (moved == 0) {
		return;
	}
	placeRow(stage, art, at.bar, toward(at.barFrom, at.barTo, moved), at.barY - up, opacity);
	for (std::size_t n = kRowBalls; n-- > 0;) {  // the first is over the others
		const std::size_t cell = row[n] == RowBall::Empty ? kEmptyCell : static_cast<std::size_t>(row[n]) * static_cast<std::size_t>(kTurn);
		placeRow(stage, art, cell, toward(at.ballFrom, at.spreadTo + at.spreadEach * static_cast<std::int64_t>(n), moved), at.ballY - up, opacity);
	}
}

std::optional<std::int32_t> boxComing(std::uint32_t frames) {
	if (frames < kBoxMoves * kPassFrames) {
		return std::nullopt;
	}
	return static_cast<std::int32_t>(std::max<std::int64_t>(0, kBoxOff - kBoxStep * (std::int64_t{frames} / kPassFrames)));
}

std::array<RowBall, kRowBalls> rowOf(const std::vector<sim::battle::Battler> &party) {
	std::array<RowBall, kRowBalls> out;
	out.fill(RowBall::Empty);
	std::size_t n = 0;
	for (const sim::battle::Battler &member : party) {
		if (!member.egg && n < out.size()) {
			out[n++] = member.hp == 0 ? RowBall::Fainted : member.status != 0 ? RowBall::Status : RowBall::Well;
		}
	}
	return out;
}

BattleOpening::Heard BattleOpening::step() {
	for (auto &part : frames) {
		part = part ? std::optional(*part + 1) : part;
	}
	for (std::size_t b = 0; b < outs.size(); ++b) {
		outs[b] = outs[b] ? std::optional(*outs[b] + 1) : outs[b];
		boxes[b] = boxes[b] ? std::optional(*boxes[b] + 1) : boxes[b];
	}
	Heard out;
	const auto at = [&](OpeningPart part, std::uint32_t frame) { return since(part) == frame; };
	const auto sound = [&](std::uint16_t id, std::int8_t pan = 0) { out.sounds.push_back({id, pan, {}}); };
	if (at(OpeningPart::Slide, kFirstRush)) {
		sound(kFirstRushSound);
	}
	if (at(OpeningPart::Slide, kSecondRush)) {
		sound(kSecondRushSound);
	}
	if (!trainer && at(OpeningPart::Slide, kSlideStands)) {
		boxes[1] = 0;
		out.cries.push_back(1);
		if (ofFour) {
			boxes[3] = 0;
			out.cries.push_back(3);
		}
	}
	if (at(OpeningPart::Rows, 1)) {
		sound(kBallRowSound);
	}
	for (std::size_t side = 0; side < 2; ++side) {
		for (std::size_t n = 0; n < kRowBalls; ++n) {
			// The foe's are heard a pass later.
			const std::int64_t stop = stopsAt(kRows[side], static_cast<std::int64_t>(n)) + static_cast<std::int64_t>(side);
			if (at(OpeningPart::Rows, static_cast<std::uint32_t>(stop * kPassFrames))) {
				// The foe's balls too are heard by the player's row (battle-view.md, Opening).
				sound(rows[0][n] == RowBall::Empty ? kEmptySound : kBallSound);
			}
		}
	}
	for (std::size_t b = 0; b < (ofFour ? 4u : 2u); ++b) {
		const std::size_t side = b % 2;
		const std::uint32_t later = b < 2 ? 0 : 1;
		if (at(kThrows[side], kThrowOpens[side] + later * kSecondBallAfter)) {
			outs[b] = 0;
			sound(kBallOpenSound, panOf(side));
		}
		if (at(kThrows[side], (ofFour ? kThrowBoxOfFour : kThrowBox)[side] + later * kSecondBoxAfter)) {
			boxes[b] = 0;
		}
		if (outs[b] == kGrownAt) {
			out.cries.push_back(static_cast<std::uint8_t>(b));
		}
	}
	return out;
}

Result<OpeningArt> readOpeningArt(const fs::Tree &tree, const BallColors &colors, bool girl, std::array<std::uint16_t, 2> balls) {
	constexpr std::string_view kBacks = "poketool/trgra/trbgra.narc", kObjects = "battle/graphic/pl_batt_obj.narc";
	constexpr std::size_t kBackMembers = 5;  // a trainer's: tiles, colours, cells, animations, and a sheet not used
	constexpr PictureMembers kRow{340, 110, 341};
	constexpr std::uint32_t kRowHalf = 128;
	const std::size_t first = girl ? kBackMembers : 0;
	auto back = readCellPictures(tree, kBacks, {first, first + 1, first + 2}, kThrowPictures.size(), std::uint32_t{kPictureSize / 2});
	if (!back) {
		return std::unexpected(back.error());
	}
	OpeningArt out;
	out.colors = colors;
	out.back = std::move(*back);
	for (std::size_t side = 0; side < balls.size(); ++side) {
		auto ball = readBallPictures(tree, balls[side]);
		if (!ball) {
			return std::unexpected(ball.error());
		}
		out.ball[side] = std::move(*ball);
	}
	auto row = readCellPictures(tree, kObjects, kRow, kRowCells, kRowHalf);
	if (!row) {
		return std::unexpected(row.error());
	}
	out.row = std::move(*row);
	return out;
}

BattleStage openingStage(const BattleOpening &opening, const OpeningArt &art, const std::array<formats::Image, 2> &foeTrainers,
						 const std::array<std::uint16_t, 4> &balls) {
	BattleStage stage;
	if (const auto slid = opening.since(OpeningPart::Slide)) {
		const std::int64_t left = kSlidePasses - std::min(passes(*slid, kSlideFrom), kSlidePasses);
		stage.slide = static_cast<std::int32_t>(kSlideStep * left);
		stage.drift = static_cast<std::int32_t>(std::min(kDriftStep * left, kDriftMost));
		stage.white = static_cast<std::uint8_t>(std::max<std::int64_t>(0, kMixParts - kColorStep * passes(*slid, kColorsFrom)));
		stage.box = static_cast<std::uint8_t>(std::min<std::int64_t>(kMixParts, kColorStep * passes(*slid, kBoxFrom)));
		if (!opening.trainer) {
			const auto dark = static_cast<std::uint8_t>(std::max<std::int64_t>(0, kFoeDark - passes(*slid, kFoeLitFrom)));
			stage.pokemon[1].tint = stage.pokemon[3].tint = {kBlack, dark};
		}
	}
	for (std::size_t b = 0; b < (opening.ofFour ? 4u : 2u); ++b) {
		stage.hpBoxes[b] = opening.boxes[b] ? boxComing(*opening.boxes[b]) : std::nullopt;
		if (b % 2 == 1 && !opening.trainer) {
			continue;
		}
		stage.pokemon[b] = opening.outs[b] ? grownOut(art.colors, balls[b], *opening.outs[b]) : PokemonShown{.hidden = true};
	}
	if (opening.trainer) {
		placeFoe(stage, opening, art, foeTrainers);
	}
	placePlayer(stage, opening, art);
	placeRows(stage, opening, art);
	return stage;
}

}  // namespace pt::apps
