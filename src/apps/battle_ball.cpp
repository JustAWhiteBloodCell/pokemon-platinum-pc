#include "apps/battle_ball.h"

#include "apps/battle_opening.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "convert/g2d.h"
#include "render/types.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr std::uint16_t kMasterBall = 1, kPokeBall = 4;
std::uint16_t ballOf(std::uint16_t item) { return item >= kMasterBall && item <= kLastBall ? item : kPokeBall; }

constexpr std::string_view kObjects = "battle/graphic/pl_batt_obj.narc";
constexpr std::uint32_t kBallHalf = 16, kOpenHalf = 32;

// By item from 1. Every ball's four files follow the one before's; its colours are one after the other
// (battle-view.md, Opening).
constexpr std::array<PictureMembers, kLastBall> kBalls{{{288, 92, 287}, {291, 93, 290}, {294, 94, 293}, {285, 91, 284},
														{297, 95, 296}, {300, 96, 299}, {303, 97, 302}, {306, 98, 305},
														{309, 99, 308}, {312, 100, 311}, {315, 101, 314}, {318, 102, 317},
														{324, 104, 323}, {327, 105, 326}, {321, 103, 320}, {330, 106, 329}}};

constexpr std::int32_t kWholeTurn = 0x10000, kEighth = kWholeTurn / 8;
constexpr std::uint16_t kWhite = 0x7FFF, kBlack = 0;

// The round of a rolling ball's cells, a pass each.
constexpr std::array<std::uint8_t, 24> kRound{0, 0, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 6, 6, 7, 7};

constexpr std::int64_t kGrowStep = 32, kTintEach = 3;

// The throw's flight: from kFliesAt a step a pass to over the foe, where the ball stays until it falls.
constexpr std::int64_t kFliesAt = 7, kFlightSteps = 14, kFromX = -3, kFoeX = 192;
constexpr std::array<std::int64_t, kFlightSteps + 1> kFlightY{122, 104, 88, 73, 61, 51, 44, 38, 35, 34, 36, 39, 44, 49, 55};
constexpr std::int64_t kFirstEighth = -2, kFirstOfRound = 4;  // the game draws the angle; these are one throw's
constexpr std::uint32_t kStraightAt = 37, kStillAt = 44, kHalfOpenAt = 62, kOpensAt = 82;

// The foe goes into the ball, a step a pass.
constexpr std::uint32_t kFoeGoesAt = 91;

// The shut ball flashes, a step a pass up and down.
constexpr std::uint16_t kFlash = 0x37F;
constexpr std::uint32_t kFlashAt = 142;
constexpr std::array<std::uint8_t, 8> kFlashParts{3, 6, 9, 12, 12, 9, 6, 3};

// It falls and bounces: its middle's height and cell, a pass each.
struct Fall {
	std::uint8_t y;
	std::size_t cell = 0;
};
constexpr std::uint32_t kFallsAt = 166;
constexpr std::array<Fall, 32> kFalls{{{58}, {61}, {64}, {67}, {70}, {74}, {77}, {80}, {83}, {86}, {86}, {79, kHalfOpenCell},
									   {74}, {71}, {69}, {71}, {74}, {79}, {86, kHalfOpenCell}, {81, kHalfOpenCell}, {78},
									   {76}, {78}, {81}, {86, kHalfOpenCell}, {84}, {83}, {84}, {86}, {84, kHalfOpenCell},
									   {86, kHalfOpenCell}, {86}}};

// A shake: from kRockBefore frames before its sound, two passes to the left, one still, two to the right; so many
// dots, and as many degrees twice over.
constexpr std::uint32_t kRockBefore = 6;
constexpr std::array<std::int64_t, 5> kRock{-1, -1, 0, 1, 1};
constexpr std::array<std::int64_t, 3> kRockDots{2, 1, 1};
constexpr std::int64_t kDegreesPerDot = 2, kFullCircle = 360;

// After the click the ball darkens.
constexpr std::uint32_t kDimAt = 6, kDarkAt = 8;
constexpr std::uint8_t kDim = 7, kDark = 10;

// It breaks open, whitens a step a pass and is gone.
constexpr std::int64_t kWhitenStep = 2, kWhitest = 14;
constexpr std::uint32_t kBrokenGone = 23;

struct BallShown {
	std::size_t cell = 0;
	std::int64_t x = kFoeX, y = kFlightY.back();
	std::int32_t angle = 0;
	Tint tint{};
};

// Before the ball shuts; none before it flies.
std::optional<BallShown> flying(std::uint32_t frames) {
	const std::int64_t since = std::int64_t{frames} - kFliesAt;
	if (since < 0) {
		return std::nullopt;
	}
	BallShown out;
	if (frames < kStillAt) {
		const std::int64_t step = std::min(since / kPassFrames, kFlightSteps);
		out.x = kFromX + ((kFoeX - kFromX) * step + kFlightSteps / 2) / kFlightSteps;
		out.y = kFlightY[static_cast<std::size_t>(step)];
		out.cell = rollingCell(kFirstOfRound + step);
		out.angle = frames < kStraightAt ? static_cast<std::int32_t>(kFirstEighth + step) * kEighth : 0;
	} else if (frames >= kHalfOpenAt) {
		out.cell = frames < kOpensAt ? kHalfOpenCell : kOpenCell;
	}
	return out;
}

// Once it is shut, `frames` as the table's; none once it has broken open and gone.
std::optional<BallShown> shut(const BallThrow &thrown, std::uint32_t frames) {
	BallShown out;
	if (frames >= kFlashAt && passesIn(frames - kFlashAt) < kFlashParts.size()) {
		out.tint = {kFlash, kFlashParts[passesIn(frames - kFlashAt)]};
	}
	if (frames >= kFallsAt) {
		const Fall &at = kFalls[std::min<std::size_t>(passesIn(frames - kFallsAt), kFalls.size() - 1)];
		out.y = at.y;
		out.cell = at.cell;
	}
	const std::uint32_t click = kFirstShakeAt + kShakeEvery * (kRockDots.size() - 1) + kClickAfterShake;
	if (thrown.caught && frames >= click + kDimAt) {
		out.tint = {kBlack, frames < click + kDarkAt ? kDim : kDark};
		return out;
	}
	const std::uint32_t breaks = kBreakAt[std::min<std::size_t>(thrown.shakes, kBreakAt.size() - 1)];
	if (!thrown.caught && frames >= breaks) {
		const std::uint32_t since = frames - breaks;
		if (since >= kBrokenGone) {
			return std::nullopt;
		}
		out.cell = kOpenCell;
		out.tint = {kWhite, static_cast<std::uint8_t>(std::min(kWhitenStep * ((std::int64_t{since} - 1) / kPassFrames), kWhitest))};
		return out;
	}
	for (std::size_t shake = 0; shake < std::min<std::size_t>(thrown.shakes, kRockDots.size()); ++shake) {
		const std::uint32_t from = kFirstShakeAt - kRockBefore + kShakeEvery * static_cast<std::uint32_t>(shake);
		if (frames >= from && passesIn(frames - from) < kRock.size()) {
			const std::int64_t dots = kRock[passesIn(frames - from)] * kRockDots[shake];
			out.x += dots;
			out.angle = static_cast<std::int32_t>(dots * kDegreesPerDot * kWholeTurn / kFullCircle);
		}
	}
	return out;
}

}  // namespace

Result<std::vector<formats::Image>> readCellPictures(const fs::Tree &tree, std::string_view archive, PictureMembers at,
													 std::size_t count, std::uint32_t half) {
	const auto file = [&](std::string_view from, std::size_t member, auto read) -> decltype(read(rom::Bytes{})) {
		auto bytes = tree.member(from, member);
		auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
		return out ? std::move(out) : std::unexpected(Error{std::string(from) + " member " + std::to_string(member) + ": " + out.error().message});
	};
	auto tiles = file(archive, at.tiles, formats::g2d::readTiles);
	auto colors = file(at.colorsArchive.empty() ? archive : at.colorsArchive, at.colors, formats::g2d::readPalettes);
	auto cells = file(archive, at.cells, formats::g2d::readCells);
	if (!tiles || !colors || !cells) {
		return std::unexpected(!tiles ? tiles.error() : !colors ? colors.error() : cells.error());
	}
	std::vector<formats::Image> out;
	for (std::size_t k = 0; k < count; ++k) {
		auto picture = convert::cellImage(*cells, k, *tiles, *colors, {.half = half});
		if (!picture) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(at.cells) + ": " + picture.error().message});
		}
		out.push_back(std::move(*picture));
	}
	return out;
}

Result<std::vector<formats::Image>> readBallPictures(const fs::Tree &tree, std::uint16_t item) {
	const PictureMembers at = kBalls[ballOf(item) - 1u];
	auto out = readCellPictures(tree, kObjects, at, kOpenCell, kBallHalf);
	if (!out) {
		return out;
	}
	auto all = readCellPictures(tree, kObjects, at, kBallCells, kOpenHalf);
	if (!all) {
		return all;
	}
	out->push_back(std::move(all->back()));
	return out;
}

formats::Image turnedPicture(const formats::Image &picture, std::int32_t angle) {
	if (angle % kWholeTurn == 0) {
		return picture;
	}
	// The DS's way: the dot shown at (x, y) from the middle is the picture's at the turned place, in 256ths.
	constexpr double kOne = 256.0;
	const double turn = 2.0 * std::numbers::pi * angle / kWholeTurn;
	const auto cos = static_cast<std::int64_t>(std::lround(std::cos(turn) * kOne));
	const auto sin = static_cast<std::int64_t>(std::lround(std::sin(turn) * kOne));
	const std::int64_t width = picture.width, height = picture.height;
	formats::Image out{picture.width, picture.height, std::vector<std::uint8_t>(picture.rgba.size())};
	for (std::int64_t y = 0; y < height; ++y) {
		for (std::int64_t x = 0; x < width; ++x) {
			const std::int64_t dx = x - width / 2, dy = y - height / 2;
			const std::int64_t fromX = ((cos * dx + sin * dy) >> 8) + width / 2, fromY = ((cos * dy - sin * dx) >> 8) + height / 2;
			if (fromX >= 0 && fromY >= 0 && fromX < width && fromY < height) {
				const auto from = static_cast<std::ptrdiff_t>((fromY * width + fromX) * std::int64_t{render::kRgbaBytes});
				const auto to = static_cast<std::ptrdiff_t>((y * width + x) * std::int64_t{render::kRgbaBytes});
				std::copy_n(picture.rgba.begin() + from, render::kRgbaBytes, out.rgba.begin() + to);
			}
		}
	}
	return out;
}

std::size_t rollingCell(std::int64_t pass) {
	const auto round = static_cast<std::int64_t>(kRound.size());
	return kRound[static_cast<std::size_t>((pass % round + round) % round)];
}

void placeBall(BattleStage &stage, const std::vector<formats::Image> &pictures, std::size_t cell, std::int64_t x,
			   std::int64_t y, Tint tint, std::int32_t angle) {
	if (cell >= pictures.size()) {
		return;
	}
	const formats::Image &picture = pictures[cell];
	stage.pictures.push_back({turnedPicture(picture, angle), static_cast<std::int32_t>(x - picture.width / 2),
							  static_cast<std::int32_t>(y - picture.height / 2), kMixParts, tint});
}

Result<BallColors> readBallColors(rom::Bytes table) {
	BallColors out{};
	if (!rom::fits(table, 0, sizeof(out))) {
		return std::unexpected(Error{"the balls' colours: the table is cut short"});
	}
	for (std::size_t item = 0; item < out.size(); ++item) {
		out[item] = rom::le16(table, sizeof(std::uint16_t) * item);
	}
	return out;
}

Result<BallColors> readBallColors(const rom::Image &image) {
	auto table = rom::codeAt(image, kBallColors, sizeof(BallColors));
	return table ? readBallColors(*table) : std::unexpected(Error{"the balls' colours: " + table.error().message});
}

PokemonShown grownOut(const BallColors &colors, std::uint16_t item, std::uint32_t frames) {
	const std::int64_t faded = std::max<std::int64_t>(0, std::int64_t{frames} - kGrownAt) / kTintEach;
	return {.size = static_cast<std::uint32_t>(std::min<std::int64_t>(kFullPokemonSize, kGrowStep * (std::int64_t{frames} / kPassFrames))),
			.tint = {colors[ballOf(item)], static_cast<std::uint8_t>(std::max<std::int64_t>(0, kMixParts - faded))}};
}

std::uint32_t BallThrow::earlier() const { return ball == kMasterBall ? kMasterEarlier : 0; }

BattleStage throwStage(const BallThrow &thrown, const std::vector<formats::Image> &pictures, const BallColors &colors,
					   std::optional<std::uint8_t> ofFour) {
	BattleStage stage;
	// The same flight, moved by as much as that foe's place is from a single battle's.
	const BallPlace alone = ballPlace(1, false), there = ofFour ? ballPlace(*ofFour, true) : alone;
	const std::uint32_t late = thrown.frames + thrown.earlier();
	const auto ball = late < kShutAt ? flying(thrown.frames) : shut(thrown, late);
	if (ball) {
		placeBall(stage, pictures, ball->cell, ball->x + there.x - alone.x, ball->y + there.y - alone.y, ball->tint, ball->angle);
	}
	PokemonShown &foe = stage.pokemon[ofFour ? *ofFour & 3u : 1u];
	const std::uint32_t out = kBreakAt[std::min<std::size_t>(thrown.shakes, kBreakAt.size() - 1)] + kOutAfterBreak;
	if (thrown.frames >= kFoeGoesAt && (thrown.caught || late < out)) {
		const std::int64_t left = kFullPokemonSize - kGrowStep * ((std::int64_t{thrown.frames} - kFoeGoesAt) / kPassFrames + 1);
		foe.size = static_cast<std::uint32_t>(std::max<std::int64_t>(0, left));
		foe.aboutMiddle = true;
		foe.hidden = foe.size == 0;
	} else if (thrown.frames >= kFoeGoesAt) {
		foe = grownOut(colors, thrown.ball, late - out);
	}
	return stage;
}

}  // namespace pt::apps
