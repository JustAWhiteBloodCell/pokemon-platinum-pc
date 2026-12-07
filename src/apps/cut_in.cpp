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
// The figure turns and throws (cells 6-9), a frame of its animation each step once the band is open.
constexpr std::size_t kFigureSequence = 6;
constexpr std::size_t kStreakArt = 10;  // tiles, then cells, then animations
// The streaks' table: 13 entries of x, y and speed (fx32), priority and sequence.
constexpr std::uint32_t kStreakOverlay = 6, kStreakTable = 0x0224936C, kStreakCount = 13, kStreakEntry = 20;
// The streaks move on each step from this frame; each also has a copy this far to its right, and both wrap here.
constexpr std::uint16_t kFirstStreakStep = 7;
constexpr std::int32_t kStreakCopy = 256, kStreakWrap = 512;
// A streak shows while the rows this far above and below its centre are in the window.
constexpr std::int32_t kStreakHalf = 2, kFigureHalf = 8;

// The cut-in's steps run every second frame from this frame on.
constexpr std::uint16_t kFirstStep = 5;
constexpr std::int32_t kCentre = 128, kPokemonStart = 296;

enum class Phase : std::uint8_t { Line, Open, Wait, Rush, Ease, Hold, Leave, Close, Gone };

}  // namespace

CutInLook cutInLook(std::uint16_t elapsed) {
	CutInLook look;
	if (elapsed < kFirstStep) {
		return look;
	}
	// The steps as the harness logged them (field-moves.md, Cut-in): each moves the window or the Pokémon.
	look = {254, 255, 95, 97, kPokemonStart, true, std::nullopt};
	Phase phase = Phase::Line;
	std::int32_t speed = -64, grow = 0, count = 0;
	std::uint16_t opened = 0;
	for (std::uint16_t at = kFirstStep + 2; at <= elapsed && phase != Phase::Gone; at += 2) {
		// The sprites show by the window as it was before this step (field-moves.md, Cut-in).
		if (phase < Phase::Close) {
			look.streakY1 = look.y1;
			look.streakY2 = look.y2;
		}
		switch (phase) {
		case Phase::Line:
			look.x1 += speed;
			if (look.x1 <= 0) {
				look.x1 = 0;
				grow = 2;
				phase = Phase::Open;
			}
			break;
		case Phase::Open:
			look.y1 -= grow;
			look.y2 += grow;
			grow = std::min(grow + 2, 32);
			if (look.y1 <= 56) {
				look.y1 = 56;
				look.y2 = 136;
				count = 0;
				opened = at;
				phase = Phase::Wait;
			}
			break;
		case Phase::Wait:
			if (++count >= 15) {
				speed = -64;
				phase = Phase::Rush;
			}
			break;
		case Phase::Rush:
			look.pokemonX += speed;
			if (look.pokemonX <= 160) {
				look.pokemonX = 192;
				phase = Phase::Ease;
			}
			break;
		case Phase::Ease:
			speed /= 2;
			if (speed >= -1) {
				look.pokemonX = kCentre;
				count = 0;
				phase = Phase::Hold;
			} else {
				look.pokemonX += speed;
			}
			break;
		case Phase::Hold:
			if (++count >= 8) {
				speed = -1;
				phase = Phase::Leave;
			}
			break;
		case Phase::Leave:
			speed = std::max(speed * 2, -64);
			look.pokemonX += speed;
			if (look.pokemonX <= -40) {
				grow = 1;
				phase = Phase::Close;
			}
			break;
		case Phase::Close:
			look.y1 += grow;
			look.y2 -= grow;
			grow = std::min(grow + 4, 32);
			if (look.y1 >= 88) {
				look = {};
				phase = Phase::Gone;
			}
			break;
		case Phase::Gone:
			break;
		}
	}
	if (elapsed >= kFirstStreakStep) {
		look.streakSteps = static_cast<std::uint16_t>((elapsed - kFirstStreakStep) / 2 + 1);
	}
	if (opened != 0 && look.sprites) {
		look.figureFrame = static_cast<std::uint16_t>((elapsed - opened) / 2);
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
	auto cells = read.template operator()<formats::g2d::Cells>(figure + 1, formats::g2d::readCells);
	auto animations = read.template operator()<formats::g2d::Animations>(figure + 2, formats::g2d::readAnimations);
	auto colors = read.template operator()<formats::g2d::Palettes>(girl ? kGirlColors : kBoyColors, formats::g2d::readPalettes);
	auto streakColors = read.template operator()<formats::g2d::Palettes>(kBoyColors, formats::g2d::readPalettes);
	auto streakTiles = read.template operator()<formats::g2d::Tiles>(kStreakArt, formats::g2d::readTiles);
	auto streakCells = read.template operator()<formats::g2d::Cells>(kStreakArt + 1, formats::g2d::readCells);
	auto streakAnimations =
		read.template operator()<formats::g2d::Animations>(kStreakArt + 2, formats::g2d::readAnimations);
	if (!bandTiles || !band || !bandColors || !tiles || !cells || !animations || !colors || !streakTiles ||
		!streakCells || !streakAnimations || !streakColors) {
		const Error &e = !bandTiles ? bandTiles.error() : !band ? band.error() : !bandColors ? bandColors.error()
						 : !tiles ? tiles.error() : !cells ? cells.error() : !animations ? animations.error()
						 : !colors ? colors.error() : !streakTiles ? streakTiles.error()
						 : !streakCells ? streakCells.error() : !streakAnimations ? streakAnimations.error()
						 : streakColors.error();
		return failed(e.message);
	}
	if (bandColors->colors.size() < 16 || animations->sequences.size() <= kFigureSequence) {
		return failed("too few colours or sequences");
	}
	const auto overlay = std::ranges::find(image.overlays(), kStreakOverlay, &rom::Overlay::id);
	if (overlay == image.overlays().end() || overlay->compressed) {
		return std::unexpected(Error{"the cut-in's streaks: overlay 6 is missing or compressed"});
	}
	auto code = image.file(overlay->fileId);
	if (!code || kStreakTable < overlay->ramAddress ||
		!rom::fits(*code, kStreakTable - overlay->ramAddress, kStreakCount * kStreakEntry)) {
		return std::unexpected(Error{"the cut-in's streaks: overlay 6 does not hold the table at 0x0224936C"});
	}
	const auto word = [&](std::size_t at) {
		const auto &b = *code;
		return std::uint32_t{b[at]} | std::uint32_t{b[at + 1]} << 8 | std::uint32_t{b[at + 2]} << 16 |
			   std::uint32_t{b[at + 3]} << 24;
	};
	for (std::uint32_t i = 0; i < kStreakCount; ++i) {
		const std::size_t at = kStreakTable - overlay->ramAddress + std::size_t{i} * kStreakEntry;
		const auto whole = [&](std::size_t o) { return static_cast<std::int32_t>(word(at + o)) / 4096; };
		const std::uint32_t sequence = word(at + 16);
		if (sequence >= streakAnimations->sequences.size()) {
			return std::unexpected(Error{"the cut-in's streaks: a sequence past member 12's"});
		}
		art.streaks.push_back({whole(0), whole(4), whole(8), sequence});
	}
	art.bandTiles = std::move(*bandTiles);
	art.band = std::move(*band);
	std::copy_n(bandColors->colors.begin(), 16, art.bandColors.begin());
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
		frame = q.mode == 2 && total > head ? head + (frame - head) % (total - head) : total - 1;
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
	constexpr std::uint32_t kW = 256, kH = 192;
	render::Picture band{{kW, kH}, std::vector<std::uint8_t>(std::size_t{kW} * kH * 4, 0)};
	if (look.x1 >= look.x2 || look.y1 >= look.y2) {
		return band;
	}
	// The window shows layer 3 and the sprites over the backdrop, which is black.
	for (std::uint32_t y = 0; y < kH; ++y) {
		for (std::uint32_t x = 0; x < kW; ++x) {
			std::uint8_t *p = band.rgba.data() + (std::size_t{y} * kW + x) * 4;
			p[3] = 255;
			const formats::g2d::ScreenEntry &e = art.band.at(x / 8, y / 8);
			const std::uint8_t v = e.tile < art.bandTiles.count()
									   ? art.bandTiles.pixel(e.tile, e.flipX ? 7 - x % 8 : x % 8, e.flipY ? 7 - y % 8 : y % 8)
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
		streaks(0);
		if (kCutInY - kFigureHalf >= look.streakY1 && kCutInY + kFigureHalf <= look.streakY2) {
			const formats::g2d::Sequence &q = art.figureAnimations.sequences[kFigureSequence];
			drawCellAt(band, art.figureCells, cellAt(q, look.figureFrame.value_or(0)), art.figureTiles, art.figureColors,
					   kCentre, kCutInY);
		}
		const formats::Image &s = pokemon.picture;
		const std::int64_t left = std::int64_t{look.pokemonX} - s.width / 2, top = std::int64_t{kCutInY} - s.height / 2;
		for (std::uint32_t y = 0; y < s.height; ++y) {
			for (std::uint32_t x = 0; x < s.width; ++x) {
				const std::uint8_t *c = s.rgba.data() + (std::size_t{y} * s.width + x) * 4;
				const std::int64_t px = left + x, py = top + y;
				if (c[3] != 0 && px >= 0 && py >= 0 && px < kW && py < kH) {
					std::copy_n(c, 4, band.rgba.data() + (py * kW + px) * 4);
				}
			}
		}
		streaks(1);
	}
	for (std::uint32_t y = 0; y < kH; ++y) {
		for (std::uint32_t x = 0; x < kW; ++x) {
			const bool inside = std::cmp_greater_equal(x, look.x1) && std::cmp_less(x, look.x2) &&
								std::cmp_greater_equal(y, look.y1) && std::cmp_less(y, look.y2);
			if (!inside) {
				std::fill_n(band.rgba.data() + (std::size_t{y} * kW + x) * 4, 4, std::uint8_t{0});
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
	const std::tuple<std::uint16_t, bool, std::uint16_t, bool> now{cutIn->species, female, cutIn->elapsed, girl};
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
	return PlayDrawing::Overlay{{0, 0}, {256, 192}, texture_.get()};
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
