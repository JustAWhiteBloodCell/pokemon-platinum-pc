#include "apps/cut_in.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"

namespace pt::apps {
namespace {

using formats::g2d::Error;

// Archive members (field-moves.md, Cut-in).
constexpr std::size_t kBandTiles = 0, kBandScreen = 1, kBandColors = 2, kBoyColors = 3, kGirlColors = 4;
constexpr std::size_t kBoyFigure = 13, kGirlFigure = 16;  // tiles, then cells, then animations
constexpr std::size_t kCellsAfter = 1, kAnimationsAfter = 2;  // a set's cells and animations after its tiles
// The figure turns and throws (cells 6-9), a frame of its animation each step once the band is open.
constexpr std::size_t kFigureSequence = 6;
constexpr std::size_t kStreakArt = 10;  // tiles, then cells, then animations
// The streaks' table: 13 entries of x, y and speed (fx32), priority and sequence.
constexpr std::uint32_t kStreakOverlay = 6, kStreakTable = 0x0224936C, kStreakCount = 13, kStreakEntry = 20;
constexpr std::size_t kStreakXAt = 0, kStreakYAt = 4, kStreakSpeedAt = 8, kStreakSequenceAt = 16;
constexpr std::int32_t kFxOne = 4096;  // 1.0 in the game's fixed point
// The streaks' sequences: behind the figure and the Pokémon, and in front.
constexpr std::uint32_t kBackStreaks = 0, kFrontStreaks = 1;
// The streaks move on each step from this frame; each also has a copy this far to its right, and both wrap here.
constexpr std::uint16_t kFirstStreakStep = 7;
constexpr std::int32_t kStreakCopy = 256, kStreakWrap = 512;
// A streak shows while the rows this far above and below its centre are in the window.
constexpr std::int32_t kStreakHalf = 2, kFigureHalf = 8;

// The cut-in's steps run every kStepFrames frames from this frame on.
constexpr std::uint16_t kFirstStep = 5, kStepFrames = 2;
constexpr std::int32_t kCentre = 128, kPokemonStart = 296;

// The steps (field-moves.md, Cut-in). The window starts as a line and widens left at kRushSpeed; it opens from
// kOpenGrow rows a step, growing by as much each step up to kGrowMost, to rows kOpenTop-kOpenBottom. After kWaitSteps
// the Pokémon rushes in at kRushSpeed to kRushEnd, jumps to kEaseFrom and halves its speed each step until it is
// kEaseStop or slower, at the centre. After kHoldSteps it leaves, doubling its speed from kLeaveSpeed, until past
// kLeaveEnd; the window then closes from 1 row a step, growing by kCloseGrow, until its top reaches kClosedTop.
constexpr std::int32_t kLineX1 = 254, kLineX2 = 255, kLineY1 = 95, kLineY2 = 97;
constexpr std::int32_t kRushSpeed = -64, kOpenGrow = 2, kGrowMost = 32, kOpenTop = 56, kOpenBottom = 136;
constexpr std::int32_t kWaitSteps = 15, kRushEnd = 160, kEaseFrom = 192, kEaseStop = -1, kHoldSteps = 8;
constexpr std::int32_t kLeaveSpeed = -1, kLeaveEnd = -40, kCloseGrow = 4, kClosedTop = 88;

enum class Phase : std::uint8_t { Line, Open, Wait, Rush, Ease, Hold, Leave, Close, Gone };

// The steps' state as they run.
struct Run {
	CutInLook look;
	Phase phase = Phase::Line;
	std::int32_t speed = kRushSpeed, grow = 0, count = 0;
	std::uint16_t opened = 0;  // the frame the window finished opening
};

void lineStep(Run &r, std::uint16_t) {
	r.look.x1 += r.speed;
	if (r.look.x1 <= 0) {
		r.look.x1 = 0;
		r.grow = kOpenGrow;
		r.phase = Phase::Open;
	}
}

void openStep(Run &r, std::uint16_t at) {
	r.look.y1 -= r.grow;
	r.look.y2 += r.grow;
	r.grow = std::min(r.grow + kOpenGrow, kGrowMost);
	if (r.look.y1 <= kOpenTop) {
		r.look.y1 = kOpenTop;
		r.look.y2 = kOpenBottom;
		r.count = 0;
		r.opened = at;
		r.phase = Phase::Wait;
	}
}

void waitStep(Run &r, std::uint16_t) {
	if (++r.count >= kWaitSteps) {
		r.speed = kRushSpeed;
		r.phase = Phase::Rush;
	}
}

void rushStep(Run &r, std::uint16_t) {
	r.look.pokemonX += r.speed;
	if (r.look.pokemonX <= kRushEnd) {
		r.look.pokemonX = kEaseFrom;
		r.phase = Phase::Ease;
	}
}

void easeStep(Run &r, std::uint16_t) {
	r.speed /= 2;
	if (r.speed >= kEaseStop) {
		r.look.pokemonX = kCentre;
		r.count = 0;
		r.phase = Phase::Hold;
	} else {
		r.look.pokemonX += r.speed;
	}
}

void holdStep(Run &r, std::uint16_t) {
	if (++r.count >= kHoldSteps) {
		r.speed = kLeaveSpeed;
		r.phase = Phase::Leave;
	}
}

void leaveStep(Run &r, std::uint16_t) {
	r.speed = std::max(r.speed * 2, kRushSpeed);
	r.look.pokemonX += r.speed;
	if (r.look.pokemonX <= kLeaveEnd) {
		r.grow = 1;
		r.phase = Phase::Close;
	}
}

void closeStep(Run &r, std::uint16_t) {
	r.look.y1 += r.grow;
	r.look.y2 -= r.grow;
	r.grow = std::min(r.grow + kCloseGrow, kGrowMost);
	if (r.look.y1 >= kClosedTop) {
		r.look = {};
		r.phase = Phase::Gone;
	}
}

void goneStep(Run &, std::uint16_t) {}

// One handler per phase, in Phase's order.
constexpr std::array<void (*)(Run &, std::uint16_t), 9> kPhaseSteps{lineStep, openStep, waitStep, rushStep, easeStep,
																	  holdStep, leaveStep, closeStep, goneStep};
static_assert(kPhaseSteps.size() == static_cast<std::size_t>(Phase::Gone) + 1);

}  // namespace

CutInLook cutInLook(std::uint16_t elapsed) {
	CutInLook look;
	if (elapsed < kFirstStep) {
		return look;
	}
	Run run;
	run.look = {kLineX1, kLineX2, kLineY1, kLineY2, kPokemonStart, true, std::nullopt};
	for (std::uint16_t at = kFirstStep + kStepFrames; at <= elapsed && run.phase != Phase::Gone; at += kStepFrames) {
		// The sprites show by the window as it was before this step (field-moves.md, Cut-in).
		if (run.phase < Phase::Close) {
			run.look.streakY1 = run.look.y1;
			run.look.streakY2 = run.look.y2;
		}
		kPhaseSteps[static_cast<std::size_t>(run.phase)](run, at);
	}
	look = run.look;
	const std::uint16_t opened = run.opened;
	if (elapsed >= kFirstStreakStep) {
		look.streakSteps = static_cast<std::uint16_t>((elapsed - kFirstStreakStep) / kStepFrames + 1);
	}
	if (opened != 0 && look.sprites) {
		look.figureFrame = static_cast<std::uint16_t>((elapsed - opened) / kStepFrames);
	}
	return look;
}

rom::Result<CutInArt> readCutInArt(const rom::Image &image, const fs::Tree &tree, bool girl) {
	const std::size_t figure = girl ? kGirlFigure : kBoyFigure;
	const auto failed = [](const std::string &what) {
		return std::unexpected(Error{std::string(kCutInArchive) + ": " + what});
	};
	const auto read = [&]<typename T>(std::size_t n, auto reader) -> rom::Result<T> {
		auto bytes = tree.member(kCutInArchive, n);
		if (!bytes) {
			return std::unexpected(Error{bytes.error().message});
		}
		auto got = reader(*bytes);
		if (!got) {
			return std::unexpected(Error{"member " + std::to_string(n) + ": " + got.error().message});
		}
		return std::move(*got);
	};
	CutInArt art;
	auto bandTiles = read.template operator()<formats::g2d::Tiles>(kBandTiles, formats::g2d::readTiles);
	auto band = read.template operator()<formats::g2d::Screen>(kBandScreen, formats::g2d::readScreen);
	auto bandColors = read.template operator()<formats::g2d::Palettes>(kBandColors, formats::g2d::readPalettes);
	auto tiles = read.template operator()<formats::g2d::Tiles>(figure, formats::g2d::readTiles);
	auto cells = read.template operator()<formats::g2d::Cells>(figure + kCellsAfter, formats::g2d::readCells);
	auto animations = read.template operator()<formats::g2d::Animations>(figure + kAnimationsAfter, formats::g2d::readAnimations);
	auto colors = read.template operator()<formats::g2d::Palettes>(girl ? kGirlColors : kBoyColors, formats::g2d::readPalettes);
	auto streakColors = read.template operator()<formats::g2d::Palettes>(kBoyColors, formats::g2d::readPalettes);
	auto streakTiles = read.template operator()<formats::g2d::Tiles>(kStreakArt, formats::g2d::readTiles);
	auto streakCells = read.template operator()<formats::g2d::Cells>(kStreakArt + kCellsAfter, formats::g2d::readCells);
	auto streakAnimations =
		read.template operator()<formats::g2d::Animations>(kStreakArt + kAnimationsAfter, formats::g2d::readAnimations);
	if (!bandTiles || !band || !bandColors || !tiles || !cells || !animations || !colors || !streakTiles ||
		!streakCells || !streakAnimations || !streakColors) {
		const Error &e = !bandTiles ? bandTiles.error() : !band ? band.error() : !bandColors ? bandColors.error()
						 : !tiles ? tiles.error() : !cells ? cells.error() : !animations ? animations.error()
						 : !colors ? colors.error() : !streakTiles ? streakTiles.error()
						 : !streakCells ? streakCells.error() : !streakAnimations ? streakAnimations.error()
						 : streakColors.error();
		return failed(e.message);
	}
	if (bandColors->colors.size() < kRowColors || animations->sequences.size() <= kFigureSequence) {
		return failed("too few colours or sequences");
	}
	const auto overlay = std::ranges::find(image.overlays(), kStreakOverlay, &rom::Overlay::id);
	if (overlay == image.overlays().end() || overlay->compressed) {
		return std::unexpected(Error{"the cut-in's streaks: overlay " + std::to_string(kStreakOverlay) + " is missing or compressed"});
	}
	auto code = image.file(overlay->fileId);
	if (!code || kStreakTable < overlay->ramAddress ||
		!rom::fits(*code, kStreakTable - overlay->ramAddress, kStreakCount * kStreakEntry)) {
		return std::unexpected(Error{"the cut-in's streaks: overlay " + std::to_string(kStreakOverlay) + " does not hold their table"});
	}
	const auto word = [&](std::size_t at) { return rom::le32(*code, at); };
	for (std::uint32_t i = 0; i < kStreakCount; ++i) {
		const std::size_t at = kStreakTable - overlay->ramAddress + std::size_t{i} * kStreakEntry;
		const auto whole = [&](std::size_t o) { return static_cast<std::int32_t>(word(at + o)) / kFxOne; };
		const std::uint32_t sequence = word(at + kStreakSequenceAt);
		if (sequence >= streakAnimations->sequences.size()) {
			return std::unexpected(Error{"the cut-in's streaks: a sequence past member " +
										 std::to_string(kStreakArt + kAnimationsAfter) + "'s"});
		}
		art.streaks.push_back({whole(kStreakXAt), whole(kStreakYAt), whole(kStreakSpeedAt), sequence});
	}
	art.bandTiles = std::move(*bandTiles);
	art.band = std::move(*band);
	std::copy_n(bandColors->colors.begin(), kRowColors, art.bandColors.begin());
	art.figureTiles = std::move(*tiles);
	art.figureCells = std::move(*cells);
	art.figureAnimations = std::move(*animations);
	art.figureColors = std::move(*colors);
	art.streakTiles = std::move(*streakTiles);
	art.streakCells = std::move(*streakCells);
	art.streakAnimations = std::move(*streakAnimations);
	art.streakColors = std::move(*streakColors);
	return art;
}

namespace {

constexpr std::uint32_t kLoopMode = 2;  // a sequence that repeats its frames after its head (graphics-2d.md)

// The cell an animation shows `frame` frames in; it stops on its last frame unless it loops (graphics-2d.md).
std::size_t cellAt(const formats::g2d::Sequence &q, std::uint32_t frame) {
	std::uint32_t total = 0, head = 0;
	for (std::size_t i = 0; i < q.frames.size(); ++i) {
		const std::uint32_t d = std::max<std::uint32_t>(q.frames[i].duration, 1);
		total += d;
		head += i < q.loop ? d : 0;
	}
	if (total == 0) {
		return 0;
	}
	if (frame >= total) {
		frame = q.mode == kLoopMode && total > head ? head + (frame - head) % (total - head) : total - 1;
	}
	for (const formats::g2d::Frame &f : q.frames) {
		const std::uint32_t d = std::max<std::uint32_t>(f.duration, 1);
		if (frame < d) {
			return f.element.cell;
		}
		frame -= d;
	}
	return 0;
}

}  // namespace

render::Picture cutInPicture(const CutInArt &art, const CutInLook &look, const assets::PokemonSprite &pokemon) {
	constexpr std::uint32_t kW = kScreenWidth, kH = kScreenHeight;
	render::Picture band{{kW, kH}, std::vector<std::uint8_t>(std::size_t{kW} * kH * render::kRgbaBytes, 0)};
	if (look.x1 >= look.x2 || look.y1 >= look.y2) {
		return band;
	}
	// The window shows layer 3 and the sprites over the backdrop, which is black.
	for (std::uint32_t y = 0; y < kH; ++y) {
		for (std::uint32_t x = 0; x < kW; ++x) {
			band.rgba[(std::size_t{y} * kW + x) * render::kRgbaBytes + render::kAlpha] = render::kOpaque;
			const formats::g2d::ScreenEntry &e = art.band.at(x / kTileSize, y / kTileSize);
			const unsigned tx = x % kTileSize, ty = y % kTileSize;
			const std::uint8_t v = e.tile < art.bandTiles.count()
									   ? art.bandTiles.pixel(e.tile, e.flipX ? kTileSize - 1 - tx : tx, e.flipY ? kTileSize - 1 - ty : ty)
									   : 0;
			if (v != 0) {
				putPixel15(band, x, y, art.bandColors[v]);
			}
		}
	}
	const auto streaks = [&](std::uint32_t sequence) {
		for (const CutInArt::Streak &k : art.streaks) {
			if (k.sequence != sequence || k.y - kStreakHalf < look.streakY1 || k.y + kStreakHalf > look.streakY2) {
				continue;
			}
			const std::size_t cell = cellAt(art.streakAnimations.sequences[k.sequence], 0);
			for (const std::int32_t from : {k.x, k.x + kStreakCopy}) {
				const std::int32_t x = (from + k.speed * look.streakSteps) % kStreakWrap;
				drawCellAt(band, art.streakCells, cell, art.streakTiles, art.streakColors, x, k.y);
			}
		}
	};
	if (look.sprites) {
		streaks(kBackStreaks);
		if (kCutInY - kFigureHalf >= look.streakY1 && kCutInY + kFigureHalf <= look.streakY2) {
			const formats::g2d::Sequence &q = art.figureAnimations.sequences[kFigureSequence];
			drawCellAt(band, art.figureCells, cellAt(q, look.figureFrame.value_or(0)), art.figureTiles, art.figureColors,
					   kCentre, kCutInY);
		}
		const formats::Image &s = pokemon.picture;
		const std::int64_t left = std::int64_t{look.pokemonX} - s.width / 2, top = std::int64_t{kCutInY} - s.height / 2;
		pasteOpaque(band, s.rgba, s.width, s.height, left, top);
		streaks(kFrontStreaks);
	}
	for (std::uint32_t y = 0; y < kH; ++y) {
		for (std::uint32_t x = 0; x < kW; ++x) {
			const bool inside = std::cmp_greater_equal(x, look.x1) && std::cmp_less(x, look.x2) &&
								std::cmp_greater_equal(y, look.y1) && std::cmp_less(y, look.y2);
			if (!inside) {
				std::fill_n(band.rgba.data() + (std::size_t{y} * kW + x) * render::kRgbaBytes, render::kRgbaBytes, std::uint8_t{0});
			}
		}
	}
	return band;
}

rom::Result<CutInPlay> CutInPlay::create(const rom::Image &image, const fs::Tree &tree) {
	auto boy = readCutInArt(image, tree, false);
	auto girl = boy ? readCutInArt(image, tree, true) : std::unexpected(boy.error());
	if (!girl) {
		return std::unexpected(girl.error());
	}
	return CutInPlay(tree, {std::move(*boy), std::move(*girl)});
}

rom::Result<std::optional<PlayDrawing::Overlay>> CutInPlay::overlay(render::Renderer &renderer,
																	 const std::optional<script::CutIn> &cutIn, bool girl,
																	 bool female) {
	if (!cutIn) {
		return std::optional<PlayDrawing::Overlay>{};
	}
	if (spriteOf_ != std::pair{cutIn->species, female}) {
		auto sprite = assets::pokemonSprite(*tree_, {cutIn->species, false, female, false});
		if (!sprite) {
			return std::unexpected(Error{"the cut-in's Pokémon: " + sprite.error().message});
		}
		sprite_ = std::move(*sprite);
		spriteOf_ = std::pair{cutIn->species, female};
	}
	const Shown now{cutIn->species, female, cutIn->elapsed, girl};
	if (drawn_ != now || !texture_) {
		auto made = renderer.makeTexture(cutInPicture(arts_[girl ? 1 : 0], cutInLook(cutIn->elapsed), sprite_),
										 {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(Error{"the cut-in's picture: " + made.error().message});
		}
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
		drawn_ = now;
	}
	return PlayDrawing::Overlay{{0, 0}, {kScreenWidth, kScreenHeight}, texture_.get()};
}

void CutInPlay::pictureEnded() {
	gone_ = std::exchange(leaving_, {});
}

void CutInPlay::forget() {
	texture_.reset();
	drawn_.reset();
	leaving_.clear();
	gone_.clear();
}

}  // namespace pt::apps
