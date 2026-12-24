#include "apps/scratch_view.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

#include "convert/g2d.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;
namespace cards = sim::scratch;

// scratch.narc's members (the explainer's reading, its pictures checked against the game's).
constexpr const char *kArchive = "resource/eng/scratch/scratch.narc";
constexpr std::size_t kLowerColors = 0, kUpperColors = 34, kFirstGlow = 22;
struct LayerMembers {
	std::size_t tiles, map;
};
constexpr LayerMembers kFilm{7, 9}, kCard{4, 6}, kPrizes{38, 40}, kBackdrop{35, 37};
struct SpriteMembers {
	std::size_t animations, cells, tiles, colors;
};
constexpr SpriteMembers kSymbolSet{30, 31, 32, 33}, kStripSet{10, 11, 12, 13}, kButtonSet{14, 15, 16, 17},
	kWinSet{18, 19, 20, 21};
// The button set's sequences.
constexpr std::size_t kCancelButton = 0, kNextButton = 1, kMarker = 2, kPanel = 3, kButtonSequences = 4;
constexpr std::size_t kSymbolSequences = 5;
constexpr std::uint32_t kCellReach = 256;  // no cell is wider

// Overlay 111's steps of the picked card, s8: eight in x for each place, then eight in y.
constexpr rom::CodeTable kGrowX{111, 0x2988}, kGrowY{111, 0x2A98};

constexpr std::uint16_t kLineBank = 540, kItemBank = 392;
constexpr std::size_t kNextLine = 4, kCancelLine = 5, kStopLine = 6, kStartLine = 9, kLostLine = 11, kPickLine = 12;
constexpr std::size_t kTextFont = 0, kPickFont = 1, kButtonFont = 2;
constexpr std::size_t kInk = 1, kShadow = 2;  // of the text window's colours

// The card's colour rows by the place it was picked from: this much past it.
constexpr std::uint8_t kLowerRow = 4, kUpperRow = 1;
constexpr std::uint32_t kMapWidth = 512;

// Places, in a screen's pixels.
constexpr std::array<std::int32_t, kStripCards> kStripX{0, 56, 112, 168};
constexpr std::int32_t kStripY = 36;
constexpr std::array<std::int32_t, 3> kSymbolX{41, 108, 175}, kSymbolY{18, 66, 114};
constexpr std::int32_t kPrizeX = 44;
constexpr std::array<std::int32_t, cards::kSymbols> kPrizeY{26, 68, 110, 152}, kNameY{34, 76, 118, 160};
constexpr std::int32_t kNameMiddle = 180;
constexpr ScratchPoint kNextAt{68, 160}, kCancelAt{88, 160}, kPanelAt{68, 68}, kWinAt{38, 56}, kStopAt{8, 0},
	kStopText{17, 9}, kPickText{17, 153};
constexpr std::int32_t kPanelMiddle = 128, kPanelTextY = 77, kButtonTextY = 169;
constexpr std::uint32_t kStopColumns = 27, kStopRows = 4;
constexpr std::array<std::int32_t, cards::kPicks> kWonX{52, 108, 164};
constexpr std::int32_t kWonY = 68;
constexpr std::int32_t kMarkerLeft = 20, kMarkerUp = 10;  // from a spot's symbol at rest
constexpr std::array<ScratchPoint, 2> kAnswerAt{{{192, 64}, {192, 104}}};

// Slides: a strip card 32 pixels a pass for 8 passes, the last first; the strip away and a card 16 a pass.
constexpr std::int32_t kStripStep = 32, kStripPasses = 8, kSlideStep = 16;
constexpr std::int32_t kCardPasses = 17;
constexpr float kGrowStep = 1.0F / 16;

// The wild symbols turn into the winning one: from this pass blocks grow for 4 passes, then shrink for 4.
constexpr std::int32_t kMosaicFrom = 30, kMosaicPasses = 4;

constexpr std::int32_t kFadeStep = 3;
constexpr std::array<std::uint8_t, 7> kFadeLevels{16, 13, 10, 8, 5, 2, 0};

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

render::Picture clear(std::uint32_t width, std::uint32_t height) {
	return {{width, height}, std::vector<std::uint8_t>(std::size_t{width} * height * render::kRgbaBytes)};
}

Result<ScratchLayer> readLayer(const fs::Tree &tree, LayerMembers members) {
	auto tiles = member(tree, members.tiles, g2d::readTiles);
	auto map = tiles ? member(tree, members.map, g2d::readScreen) : std::unexpected(tiles.error());
	if (!map) {
		return std::unexpected(map.error());
	}
	return ScratchLayer{std::move(*tiles), std::move(*map)};
}

// A cell's pixels to the right of its origin and below it.
Result<render::Picture> cellPicture(const g2d::Cells &cells, std::size_t cell, const g2d::Tiles &tiles,
									const g2d::Palettes &colors) {
	auto image = convert::cellImage(cells, cell, tiles, colors, {.half = kCellReach});
	if (!image) {
		return std::unexpected(Error{std::string(kArchive) + ": cell " + std::to_string(cell) + ": " + image.error().message});
	}
	render::Picture out = clear(kCellReach, kCellReach / 2);
	pasteOpaque(out, image->rgba, image->width, image->height, -std::int64_t{kCellReach}, -std::int64_t{kCellReach});
	return out;
}

Result<ScratchSprites> readSprites(const fs::Tree &tree, SpriteMembers members, std::size_t sequences) {
	auto animations = member(tree, members.animations, g2d::readAnimations);
	auto cells = animations ? member(tree, members.cells, g2d::readCells) : std::unexpected(animations.error());
	auto tiles = cells ? member(tree, members.tiles, g2d::readTiles) : std::unexpected(cells.error());
	auto colors = tiles ? member(tree, members.colors, g2d::readPalettes) : std::unexpected(tiles.error());
	if (!colors) {
		return std::unexpected(colors.error());
	}
	const auto &found = animations->sequences;
	if (found.size() < sequences || std::ranges::any_of(found, [&](const g2d::Sequence &s) {
			return s.frames.empty() || std::ranges::any_of(s.frames, [&](const g2d::Frame &f) {
					   return f.element.cell >= cells->cells.size();
				   });
		})) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(members.animations) +
									 ": too few sequences or cells"});
	}
	ScratchSprites out;
	for (std::size_t c = 0; c < cells->cells.size(); ++c) {
		auto picture = cellPicture(*cells, c, *tiles, *colors);
		if (!picture) {
			return std::unexpected(picture.error());
		}
		out.cells.push_back(std::move(*picture));
	}
	out.animations = std::move(*animations);
	return out;
}

// The marker's cell in each of its colours.
Result<void> readGlow(const fs::Tree &tree, ScratchArt &art) {
	auto cells = member(tree, kButtonSet.cells, g2d::readCells);
	auto tiles = cells ? member(tree, kButtonSet.tiles, g2d::readTiles) : std::unexpected(cells.error());
	if (!tiles) {
		return std::unexpected(tiles.error());
	}
	const std::size_t cell = art.buttons.animations.sequences[kMarker].frames.front().element.cell;
	for (std::size_t k = 0; k < kGlowColors; ++k) {
		auto colors = member(tree, kFirstGlow + k, g2d::readPalettes);
		auto picture = colors ? cellPicture(*cells, cell, *tiles, *colors) : std::unexpected(colors.error());
		if (!picture) {
			return std::unexpected(picture.error());
		}
		art.glow[k] = std::move(*picture);
	}
	return {};
}

Result<void> readTexts(const fs::Tree &tree, ScratchArt &art) {
	for (std::size_t f = 0; f < art.fonts.size(); ++f) {
		auto file = tree.member(kFontArchive, f);
		auto font = file ? formats::readFont(*file) : std::unexpected(file.error());
		if (!font) {
			return std::unexpected(Error{"the scratch cards' font " + std::to_string(f) + ": " + font.error().message});
		}
		art.fonts[f] = std::move(*font);
	}
	for (const auto &[bank, lines, least] : {std::tuple(kLineBank, &art.lines, kPickLine + 1),
											 std::tuple(kItemBank, &art.items, std::size_t{cards::kSpecialItem} + 1)}) {
		auto file = tree.member(kBankArchive, bank);
		auto read = file ? formats::readBank(*file, art.fonts[kTextFont].glyphs.size()) : std::unexpected(file.error());
		if (!read || read->size() < least) {
			return std::unexpected(Error{"bank " + std::to_string(bank) + ": " +
										 (read ? std::string("too few entries") : read.error().message)});
		}
		*lines = std::move(*read);
	}
	return {};
}

Result<void> readSteps(const rom::Image &image, ScratchArt &art) {
	auto xs = rom::codeAt(image, kGrowX, kStripCards * kGrowPasses);
	auto ys = xs ? rom::codeAt(image, kGrowY, kGrowPasses) : std::unexpected(xs.error());
	if (!ys) {
		return std::unexpected(Error{"the scratch cards' steps: " + ys.error().message});
	}
	for (std::size_t k = 0; k < kGrowPasses; ++k) {
		for (std::size_t place = 0; place < kStripCards; ++place) {
			art.growX[place][k] = static_cast<std::int8_t>((*xs)[place * kGrowPasses + k]);
		}
		art.growY[k] = static_cast<std::int8_t>((*ys)[k]);
	}
	return {};
}

// A sprite's picture `frames` after its sequence started.
const render::Picture &shown(const ScratchSprites &set, std::size_t sequence, std::uint32_t frames) {
	return set.cells[cellAfter(set.animations.sequences[sequence], frames)];
}

// The layer's whole map with every tile in colour row `row`.
render::Picture mapPicture(const ScratchLayer &layer, std::span<const std::uint16_t> colors, std::uint8_t row) {
	render::Picture out = clear(kMapWidth, kScreenHeight);
	const std::size_t from = std::size_t{row} * kRowColors;
	g2d::Screen map = layer.map;
	for (g2d::ScreenEntry &e : map.entries) {
		e.palette = 0;
	}
	drawLayer(out, map, layer.tiles, from < colors.size() ? colors.subspan(from) : std::span<const std::uint16_t>{});
	return out;
}

// A picture grown by `scale` about its origin, each pixel taking the source's at the inverse, as the DS's affine
// sprites do.
void pasteGrown(render::Picture &out, const render::Picture &in, float scale, std::int32_t x, std::int32_t y) {
	constexpr std::int32_t kOne = 256;
	const auto inverse = static_cast<std::int32_t>(static_cast<float>(kOne) / scale);
	for (std::int32_t dy = 0; dy < static_cast<std::int32_t>(kScreenHeight); ++dy) {
		for (std::int32_t dx = 0; dx < static_cast<std::int32_t>(kScreenWidth); ++dx) {
			const auto sx = static_cast<std::uint32_t>(dx * inverse / kOne), sy = static_cast<std::uint32_t>(dy * inverse / kOne);
			const std::int32_t tx = x + dx, ty = y + dy;
			if (sx >= in.extent.width || sy >= in.extent.height || tx < 0 || ty < 0 ||
				tx >= static_cast<std::int32_t>(out.extent.width) || ty >= static_cast<std::int32_t>(out.extent.height)) {
				continue;
			}
			const std::uint8_t *from = &in.rgba[(std::size_t{sy} * in.extent.width + sx) * render::kRgbaBytes];
			if (from[render::kAlpha] != 0) {
				std::memcpy(&out.rgba[(static_cast<std::size_t>(ty) * out.extent.width + static_cast<std::size_t>(tx)) *
									  render::kRgbaBytes],
							from, render::kRgbaBytes);
			}
		}
	}
}

// Blocks of `size` pixels, each in the colour of its top left, from the screen's corner.
void mosaic(render::Picture &picture, std::uint32_t size) {
	if (size < 2) {
		return;
	}
	const std::uint32_t width = picture.extent.width;
	for (std::uint32_t y = 0; y < picture.extent.height; ++y) {
		for (std::uint32_t x = 0; x < width; ++x) {
			const std::size_t from = std::size_t{y - y % size} * width + (x - x % size);
			std::memcpy(&picture.rgba[(std::size_t{y} * width + x) * render::kRgbaBytes],
						&picture.rgba[from * render::kRgbaBytes], render::kRgbaBytes);
		}
	}
}

void centred(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes, std::int64_t middle,
			 std::int64_t y, std::uint16_t ink, std::uint16_t shadow) {
	writeLetters(out, font, codes, middle - lettersWidth(font, codes) / 2, y, ink, shadow);
}

bool cardShown(ScratchStage stage) {
	return stage != ScratchStage::FadeIn && stage != ScratchStage::StripIn && stage != ScratchStage::Picking &&
		   stage != ScratchStage::Picked;
}

// How many passes of the stage have been shown.
std::int32_t passes(const ScratchScreen &screen) { return static_cast<std::int32_t>(screen.frames() / kScratchPass); }

// How far right of its place the card is as it slides in or out.
std::int32_t cardOffset(const ScratchScreen &screen) {
	constexpr std::int32_t kMade = 2;  // the passes that make the card before it moves
	if (screen.stage() == ScratchStage::CardIn) {
		return (std::clamp(passes(screen) - kMade, 0, kCardPasses) - kCardPasses) * kSlideStep;
	}
	return screen.stage() == ScratchStage::CardOut ? std::min(passes(screen), kCardPasses) * kSlideStep : 0;
}

struct Painter {
	const ScratchLook &look;
	const ScratchScreen &screen;
	const ScratchArt &art = *look.art;
	// The panel's, the names' and the buttons' letters; the messages have the message box's colours.
	const std::uint16_t ink = look.menu->windowColors[kInk], shadow = look.menu->windowColors[kShadow];

	void message(render::Picture &out, std::size_t font, std::span<const std::uint16_t> codes, ScratchPoint at) const {
		writeLetters(out, art.fonts[font], codes, at.x, at.y, look.text->windowColors[kInk], look.text->windowColors[kShadow]);
	}

	[[nodiscard]] std::array<std::vector<std::uint16_t>, 1> number() const {
		return {numberCodes(static_cast<std::uint32_t>(screen.number() + 1))};
	}

	void strip(render::Picture &out) const {
		const std::size_t picked = screen.picks()[screen.number()];
		const bool growing = screen.stage() == ScratchStage::Picked;
		const std::int32_t pass = passes(screen);
		for (std::size_t k = kStripCards; k-- > 0;) {  // the first in front
			if (growing && k == picked) {
				continue;
			}
			std::int32_t x = kStripX[k];
			if (screen.stage() == ScratchStage::StripIn) {
				const auto before = static_cast<std::int32_t>(kStripCards - 1 - k) * kStripPasses;
				x += (std::clamp(pass - before, 0, kStripPasses) - kStripPasses) * kStripStep;
			} else if (growing) {
				x += std::max(pass - static_cast<std::int32_t>(kGrowPasses), 0) * kSlideStep;
			}
			pasteOpaque(out, shown(art.strip, k, 0), x, kStripY);
		}
		if (!growing) {
			return;
		}
		const std::int32_t grown = std::min(pass, static_cast<std::int32_t>(kGrowPasses));
		std::int32_t x = kStripX[picked] + (pass - grown) * kSlideStep, y = kStripY;
		for (std::size_t k = 0; k < static_cast<std::size_t>(grown); ++k) {
			x += art.growX[picked][k];
			y += art.growY[k];
		}
		pasteGrown(out, shown(art.strip, picked, 0), 1 + kGrowStep * static_cast<float>(grown), x, y);
	}

	// The three spots' symbols in the win's banner, the wild ones turning into the winning one.
	void won(render::Picture &out) const {
		pasteOpaque(out, shown(art.win, 0, screen.frames()), kWinAt.x, kWinAt.y);
		const auto &spots = screen.card().spots;
		std::array<std::uint8_t, cards::kPicks> symbols{};
		std::ranges::transform(screen.film().shown(), symbols.begin(), [&](std::uint8_t s) { return spots[s]; });
		const auto winning = std::ranges::find_if(symbols, [](std::uint8_t s) { return s != cards::kWild; });
		const bool wild = std::ranges::contains(symbols, cards::kWild);
		const std::int32_t since = passes(screen) - kMosaicFrom;
		if (wild && winning != symbols.end() && since >= kMosaicPasses) {
			std::ranges::replace(symbols, cards::kWild, *winning);
		}
		render::Picture three = clear(kScreenWidth, kScreenHeight);
		for (std::size_t k = 0; k < symbols.size(); ++k) {
			pasteOpaque(three, shown(art.symbols, symbols[k], 0), kWonX[k], kWonY);
		}
		if (wild && since >= 0 && since < 2 * kMosaicPasses) {
			mosaic(three, static_cast<std::uint32_t>(since < kMosaicPasses ? since + 2 : 2 * kMosaicPasses - since));
		}
		pasteOpaque(out, three, 0, 0);
	}

	// Two spots that a third could win with are marked.
	void markers(render::Picture &out) const {
		const auto &film = screen.film();
		const auto &spots = screen.card().spots;
		const std::uint8_t a = spots[film.shown()[0]], b = spots[film.shown()[1]];
		if (film.count() < 2 || (a != b && a != cards::kWild && b != cards::kWild) || screen.stage() == ScratchStage::Lost) {
			return;
		}
		for (std::size_t k = 0; k < 2; ++k) {
			const std::size_t spot = film.shown()[k];
			pasteOpaque(out, art.glow[screen.glow() % kGlowColors], kSymbolX[spot % 3] - kMarkerLeft,
						kSymbolY[spot / 3] - kMarkerUp);
		}
	}

	void panel(render::Picture &out, std::span<const std::uint16_t> codes) const {
		pasteOpaque(out, shown(art.buttons, kPanel, 0), kPanelAt.x, kPanelAt.y);
		centred(out, art.fonts[kTextFont], codes, kPanelMiddle, kPanelTextY, ink, shadow);
	}

	void card(render::Picture &out) const {
		const std::int32_t dx = cardOffset(screen);
		const auto row = static_cast<std::uint8_t>(screen.picks()[screen.number()] + kLowerRow);
		pasteOpaque(out, mapPicture(art.card, art.lowerColors, row), dx, 0);
		const ScratchStage stage = screen.stage();
		const bool made = stage != ScratchStage::CardIn || passes(screen) > 1;
		for (std::size_t s = 0; made && s < cards::kSpots; ++s) {
			pasteOpaque(out, shown(art.symbols, screen.card().spots[s], 0), kSymbolX[s % 3] + dx, kSymbolY[s / 3]);
		}
		const bool bare = stage == ScratchStage::Lost && screen.frames() + kScratchShown >= scratchFrames(stage);
		if (!bare) {
			render::Picture film = clear(kMapWidth, kScreenHeight);
			drawLayer(film, art.film.map, art.film.tiles, art.lowerColors);
			for (std::int32_t y = 0; y < cards::Film::kHeight; ++y) {
				for (std::int32_t x = 0; x < cards::Film::kWidth; ++x) {
					if (screen.film().cleared(x, y)) {
						film.rgba[(static_cast<std::size_t>(y) * kMapWidth + static_cast<std::size_t>(x)) * render::kRgbaBytes +
								  render::kAlpha] = 0;
					}
				}
			}
			pasteOpaque(out, film, dx, 0);
		}
		if (stage == ScratchStage::CardIn || stage == ScratchStage::CardOut) {
			return;
		}
		const bool last = screen.number() + 1 == kScratchCards;
		const ScratchPoint at = last ? kCancelAt : kNextAt;
		pasteOpaque(out, shown(art.buttons, last ? kCancelButton : kNextButton, 0), at.x, at.y);
		centred(out, art.fonts[kButtonFont], characters(art.lines[last ? kCancelLine : kNextLine]), kPanelMiddle,
				kButtonTextY, ink, ink);
		markers(out);
		if (stage == ScratchStage::Won) {
			won(out);
		} else if (stage == ScratchStage::Panel) {
			panel(out, characters(art.lines[kStartLine], number()));
		} else if (stage == ScratchStage::Lost && !bare) {
			panel(out, characters(art.lines[kLostLine]));
		} else if (stage == ScratchStage::Asking) {
			pasteOpaque(out, menuWindow(*look.menu, kStopColumns, kStopRows), kStopAt.x, kStopAt.y);
			message(out, kTextFont, characters(art.lines[kStopLine]), kStopText);
			for (std::size_t k = 0; k < kAnswerAt.size(); ++k) {
				drawTouchAnswer(out, art.answers, k, 0, kAnswerAt[k].x, kAnswerAt[k].y);
			}
		}
	}

	void prizes(render::Picture &out) const {
		const std::int32_t dx = cardOffset(screen);
		const auto row = static_cast<std::uint8_t>(screen.picks()[screen.number()] + kUpperRow);
		pasteOpaque(out, mapPicture(art.prizes, art.upperColors, row), dx, 0);
		const ScratchStage stage = screen.stage();
		for (std::size_t k = 0; k < cards::kSymbols; ++k) {
			pasteOpaque(out, shown(art.symbols, k, 0), kPrizeX + dx, kPrizeY[k]);
			const std::uint16_t item = screen.card().prizes[k];
			if (stage != ScratchStage::CardIn && stage != ScratchStage::CardOut && item < art.items.size()) {
				centred(out, art.fonts[kTextFont], characters(art.items[item]), kNameMiddle, kNameY[k], ink, shadow);
			}
		}
	}

	[[nodiscard]] std::uint32_t dark() const {
		if (screen.stage() == ScratchStage::FadeIn) {
			const std::uint32_t last = scratchFrames(ScratchStage::FadeIn), left = last - std::min(screen.frames(), last);
			return kFadeLevels[kFadeLevels.size() - 1 -
							   std::min<std::size_t>((left + kFadeStep - 1) / kFadeStep, kFadeLevels.size() - 1)];
		}
		if (screen.stage() == ScratchStage::FadeOut) {
			const std::uint32_t last = scratchFrames(ScratchStage::FadeOut), left = last - std::min(screen.frames(), last);
			return kFadeLevels[std::min<std::size_t>(left, kFadeLevels.size() - 1)];
		}
		return screen.stage() == ScratchStage::Closed ? kBlendFull : 0;
	}
};

render::Picture filled(std::span<const std::uint16_t> colors) {
	render::Picture out = blackScreen();
	const std::array<std::uint8_t, 4> color = rgbaOf15(colors.front());
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		std::ranges::copy(color, out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	return out;
}

// The pad's place: a white line, two pixels wide, between black ones.
void outline(render::Picture &out, std::int64_t x, std::int64_t y, std::int64_t width, std::int64_t height) {
	constexpr std::uint16_t kWhite = 0x7FFF, kBlack = 0;
	constexpr std::int64_t kRings = 4;
	for (std::int64_t ring = 0; ring < kRings; ++ring) {
		const std::uint16_t color = ring == 0 || ring + 1 == kRings ? kBlack : kWhite;
		const std::int64_t left = x - ring, right = x + width - 1 + ring, top = y - ring, bottom = y + height - 1 + ring;
		for (std::int64_t k = left; k <= right; ++k) {
			putPixel15(out, k, top, color);
			putPixel15(out, k, bottom, color);
		}
		for (std::int64_t k = top; k <= bottom; ++k) {
			putPixel15(out, left, k, color);
			putPixel15(out, right, k, color);
		}
	}
}

void drawPad(render::Picture &lower, const ScratchScreen &screen) {
	constexpr std::int32_t kStripWidth = 84, kStripHeight = 116, kSpotRoom = 8, kAnswerWidth = 48, kAnswerHeight = 32;
	if (screen.stage() == ScratchStage::Picking) {
		outline(lower, kStripX[screen.stripCursor()] + 2, kStripY + 2, kStripWidth, kStripHeight);
	} else if (screen.stage() == ScratchStage::Scratching) {
		const cards::Area middle = cards::middleOf(screen.spotCursor());
		outline(lower, middle.x - kSpotRoom, middle.y - kSpotRoom, middle.width + 2 * kSpotRoom, middle.height + 2 * kSpotRoom);
	} else if (screen.stage() == ScratchStage::Asking) {
		const ScratchPoint at = kAnswerAt[screen.answerCursor()];
		outline(lower, at.x, at.y, kAnswerWidth, kAnswerHeight);
	}
}

}  // namespace

Result<ScratchArt> readScratchArt(const rom::Image &image, const fs::Tree &tree) {
	ScratchArt art;
	for (const auto &[layer, members] : {std::pair(&art.film, kFilm), std::pair(&art.card, kCard),
										 std::pair(&art.prizes, kPrizes), std::pair(&art.backdrop, kBackdrop)}) {
		auto read = readLayer(tree, members);
		if (!read) {
			return std::unexpected(read.error());
		}
		*layer = std::move(*read);
	}
	for (const auto &[set, members, sequences] :
		 {std::tuple(&art.symbols, kSymbolSet, kSymbolSequences), std::tuple(&art.strip, kStripSet, kStripCards),
		  std::tuple(&art.buttons, kButtonSet, kButtonSequences), std::tuple(&art.win, kWinSet, std::size_t{1})}) {
		auto read = readSprites(tree, members, sequences);
		if (!read) {
			return std::unexpected(read.error());
		}
		*set = std::move(*read);
	}
	auto lower = member(tree, kLowerColors, g2d::readPalettes);
	auto upper = lower ? member(tree, kUpperColors, g2d::readPalettes) : std::unexpected(lower.error());
	if (!upper) {
		return std::unexpected(upper.error());
	}
	if (lower->colors.empty() || upper->colors.empty()) {
		return std::unexpected(Error{std::string(kArchive) + ": a background without colours"});
	}
	art.lowerColors = std::move(lower->colors);
	art.upperColors = std::move(upper->colors);
	auto answers = readTouchAnswers(tree);
	if (!answers) {
		return std::unexpected(answers.error());
	}
	art.answers = std::move(*answers);
	for (const auto &read : {readGlow(tree, art), readTexts(tree, art), readSteps(image, art)}) {
		if (!read) {
			return std::unexpected(read.error());
		}
	}
	return art;
}

std::array<render::Picture, 2> scratchScreens(const ScratchLook &look, const ScratchScreen &screen) {
	const Painter painter{look, screen};
	const ScratchArt &art = *look.art;
	render::Picture upper = filled(art.upperColors), lower = filled(art.lowerColors);
	drawLayer(upper, art.backdrop.map, art.backdrop.tiles, art.upperColors);
	const ScratchStage stage = screen.stage();
	if (stage == ScratchStage::StripIn || stage == ScratchStage::Picking || stage == ScratchStage::Picked) {
		painter.strip(lower);
		if (stage != ScratchStage::Picked) {
			const auto codes = characters(art.lines[kPickLine], painter.number());
			pasteOpaque(upper, messagePicture({}, 0, art.fonts[kPickFont], *look.text), kMessageBoxAt[0], kMessageBoxAt[1]);
			painter.message(upper, kPickFont, codes, kPickText);
		}
	}
	if (cardShown(stage)) {
		painter.prizes(upper);
		painter.card(lower);
	}
	darken(upper, painter.dark());
	darken(lower, painter.dark());
	return {std::move(upper), std::move(lower)};
}

render::Picture scratchPicture(const ScratchLook &look, const ScratchScreen &screen) {
	std::array<render::Picture, 2> screens = scratchScreens(look, screen);
	if (screen.padUsed()) {
		drawPad(screens[1], screen);
	}
	render::Picture out = clear(kScratchPicture.width, kScratchPicture.height);
	// The sides go on with the colour at the backdrop's corner, darkened with it; colour 0 behind it never shows.
	const ScratchArt &art = *look.art;
	render::Picture side = filled(art.upperColors);
	drawLayer(side, art.backdrop.map, art.backdrop.tiles, art.upperColors);
	for (std::size_t i = render::kRgbaBytes; i < side.rgba.size(); ++i) {
		side.rgba[i] = side.rgba[i - render::kRgbaBytes];
	}
	darken(side, Painter{look, screen}.dark());
	for (std::uint32_t y = 0; y < 2; ++y) {
		for (std::uint32_t x = 0; x < 2; ++x) {
			pasteOpaque(out, side, x * kScreenWidth, y * kScreenHeight);
		}
		pasteOpaque(out, screens[y], kScreenWidth / 2, y * kScreenHeight);
	}
	return out;
}

std::optional<ScratchPoint> scratchPointAt(std::array<float, 2> at) {
	const auto x = static_cast<std::int32_t>(at[0] * static_cast<float>(kScratchPicture.width)) -
				   static_cast<std::int32_t>(kScreenWidth / 2);
	const auto y = static_cast<std::int32_t>(at[1] * static_cast<float>(kScratchPicture.height)) -
				   static_cast<std::int32_t>(kScreenHeight);
	if (x < 0 || y < 0 || x >= static_cast<std::int32_t>(kScreenWidth) || y >= static_cast<std::int32_t>(kScreenHeight)) {
		return std::nullopt;
	}
	return ScratchPoint{x, y};
}

}  // namespace pt::apps
