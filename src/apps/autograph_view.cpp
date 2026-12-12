#include "apps/autograph_view.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// graphic/mysign.narc's members (the explainer's reading, field-menus.md, The autograph screen).
constexpr const char *kArchive = "graphic/mysign.narc";
constexpr std::size_t kColors = 0, kSpriteColors = 1, kBackdropTiles = 3, kBackdropScreen = 5, kSpriteTiles = 7,
					  kCells = 8, kAnimations = 9;
constexpr std::uint16_t kLineBank = 425;
// Bank 425's lines: the title, the two questions and DONE's label.
constexpr std::size_t kTitle = 9, kRightQuestion = 10, kRedoQuestion = 11, kLastLine = 12;  // 12: DONE's label
// The YES/NO box (the explainer's reading of the common touch yes/no box): member 0's two rows, member 1's tiles,
// and each button's frames from member 2 (YES) and 3 (NO), a button's next frame two members on. YES's top left is
// at tile (25, 6) and NO's at (25, 11).
constexpr const char *kAnswerArchive = "graphic/touch_subwindow.narc";
constexpr std::size_t kAnswerColors = 0, kAnswerTiles = 1, kFirstAnswer = 2, kAnswerStep = 2;
constexpr std::array<std::array<std::int64_t, 2>, 2> kAnswerAt{{{200, 48}, {200, 88}}};
// A pressed button's frame by the frames since its touch: 0 before the first threshold, then 1, 2 and 3. The probe saw
// it dark from 9 frames after the touch and light from 13 (`likely`); frame 2 from 11 is a `guess`.
constexpr std::array<std::uint32_t, 3> kAnswerFrameAt{9, 11, 13};
// The message box: W1 at tile (2, 1), the field's box picture whose window starts at tile row 19.
constexpr std::int64_t kMessageY = -18 * 8 + 144;
constexpr std::uint32_t kFirstLetter = 2;
// DONE's sprite: animation 0 at rest, 1 from its press until NO on the first question.
constexpr std::size_t kRestAnimation = 0, kPressedAnimation = 1;
// The fades, by master brightness in sixteenths toward black: in from 8 frames after 299 over 36 frames, out over
// 32 frames a step each 2 (menu_autograph.py's pictures, `likely`).
constexpr std::uint32_t kFadeInFrom = 8, kFadeInFrames = 36, kFadeOutStep = 2;
constexpr std::uint32_t kBrightnessSteps = 16;

// The windows on BG1, by the explainer's reading: the canvas (palette row 1, paper colour 2 and ink 1) and the title
// (the font's row, 28 x 2 tiles at tile (2, 2), centred).
constexpr std::size_t kCanvasRow = 1, kPaper = 2, kInk = 1, kBackgroundRows = 3;
constexpr std::int64_t kTitleX = 16, kTitleY = 16, kTitleWidth = 224;
constexpr std::uint8_t kLetterInk = 1, kLetterShadow = 2;
// DONE's lettering (the explainer's reading): entry 12 printed in font 2, centred in a 64 x 16 bitmap at y 1, letter
// colour 14, shadow 7 and background 2 of the sprite's row 0, then copied over the sprite's first 16 tiles: its left
// and right 32 x 16 halves, each as 4 x 2 tiles in the sprites' order.
constexpr std::uint16_t kLabelFont = 2;
constexpr unsigned kLabelWidth = 64, kLabelHeight = 16, kLabelY = 1, kHalfColumns = 4, kLabelRows = 2;
constexpr std::array<std::uint8_t, 4> kLabelColors{0, 14, 7, 2};  // by the font's pixel value
constexpr std::size_t kLabelRow = 1;
// DONE's sprite, animation 0's first cell, centred at (224, 175).
constexpr std::int32_t kDoneButtonX = 224, kDoneButtonY = 175;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		const std::string where = std::string(kArchive) + " member " + std::to_string(n) + ": ";
		return std::unexpected(Error{where + out.error().message});
	}
	return out;
}

// A sequence's cell `frames` after it started: looping in modes 2 and 4, else held on its last frame.
std::size_t cellAt(const formats::g2d::Sequence &sequence, std::uint32_t frames) {
	constexpr std::uint32_t kLoop = 2, kLoopBack = 4;
	std::uint32_t total = 0;
	for (const formats::g2d::Frame &f : sequence.frames) {
		total += f.duration;
	}
	if (total == 0) {
		return sequence.frames.front().element.cell;
	}
	if (sequence.mode == kLoop || sequence.mode == kLoopBack) {
		frames %= total;
	}
	for (const formats::g2d::Frame &f : sequence.frames) {
		if (frames < f.duration) {
			return f.element.cell;
		}
		frames -= f.duration;
	}
	return sequence.frames.back().element.cell;
}

// Every pixel `level` sixteenths of the way to black, each 5-bit channel as the DS's master brightness does.
void darken(render::Picture &out, std::uint32_t level) {
	if (level == 0) {
		return;
	}
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);
			out.rgba[i + c] = widen5(static_cast<std::uint8_t>(v - ((v * std::min(level, kBrightnessSteps)) >> 4)));
		}
	}
}

// How far toward black the screen is.
std::uint32_t fade(const AutographScreen &screen) {
	if (screen.stage == AutographStage::Opening) {
		if (screen.frames < kFadeInFrom) {
			return kBrightnessSteps;
		}
		const std::uint32_t in = std::min(screen.frames - kFadeInFrom, kFadeInFrames);
		return kBrightnessSteps - in * kBrightnessSteps / kFadeInFrames;
	}
	if (screen.stage == AutographStage::Closing) {
		return screen.frames / kFadeOutStep;
	}
	return screen.stage == AutographStage::Closed ? kBrightnessSteps : 0;
}

// The label's bitmap written over the sprite's first tiles.
Result<void> letterDone(formats::g2d::Tiles &tiles, const formats::Font &font, const formats::Message &label) {
	constexpr std::size_t kTileBytes = 32, kRowBytes = 4;
	constexpr unsigned kTile = 8;
	const std::size_t labelTiles = std::size_t{kLabelWidth / kTile} * kLabelRows;
	if (tiles.bits != 4 || tiles.data.size() < labelTiles * kTileBytes) {
		return std::unexpected(Error{std::string(kArchive) + ": DONE's tiles are not 4-bit or too few"});
	}
	std::array<std::uint8_t, std::size_t{kLabelWidth} * kLabelHeight> bitmap{};
	const auto codes = characters(label);
	std::int64_t x = (std::int64_t{kLabelWidth} - lettersWidth(font, codes)) / 2;
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::int64_t px = x + gx, py = std::int64_t{kLabelY} + gy;
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (px >= 0 && px < kLabelWidth && py < kLabelHeight && v < kLabelColors.size()) {
					bitmap[static_cast<std::size_t>(py * kLabelWidth + px)] = kLabelColors[v];
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
	for (std::size_t t = 0; t < labelTiles; ++t) {
		const std::size_t half = t / (kHalfColumns * kLabelRows), row = t / kHalfColumns % kLabelRows;
		const std::size_t column = half * kHalfColumns + t % kHalfColumns;
		for (unsigned y = 0; y < kTile; ++y) {
			for (unsigned b = 0; b < kRowBytes; ++b) {
				const std::size_t at = (row * kTile + y) * kLabelWidth + column * kTile + 2 * b;
				tiles.data[t * kTileBytes + y * kRowBytes + b] =
					static_cast<std::uint8_t>(bitmap[at] | bitmap[at + 1] << 4);
			}
		}
	}
	return {};
}

std::uint16_t colorAt(const std::vector<std::uint16_t> &colors, std::size_t row, std::size_t k) {
	const std::size_t i = row * kRowColors + k;
	return i < colors.size() ? colors[i] : 0;
}

}  // namespace

Result<AutographArt> readAutographArt(const fs::Tree &tree, std::uint8_t frameStyle) {
	AutographArt art;
	auto backdrop = member<formats::g2d::Screen>(tree, kBackdropScreen, formats::g2d::readScreen);
	auto backdropTiles = backdrop ? member<formats::g2d::Tiles>(tree, kBackdropTiles, formats::g2d::readTiles)
								  : std::unexpected(backdrop.error());
	auto colors = backdropTiles ? member<formats::g2d::Palettes>(tree, kColors, formats::g2d::readPalettes)
								: std::unexpected(backdropTiles.error());
	auto cells = colors ? member<formats::g2d::Cells>(tree, kCells, formats::g2d::readCells)
						: std::unexpected(colors.error());
	auto spriteTiles = cells ? member<formats::g2d::Tiles>(tree, kSpriteTiles, formats::g2d::readTiles)
							 : std::unexpected(cells.error());
	auto animations = spriteTiles ? member<formats::g2d::Animations>(tree, kAnimations, formats::g2d::readAnimations)
								  : std::unexpected(spriteTiles.error());
	auto spriteColors = animations ? member<formats::g2d::Palettes>(tree, kSpriteColors, formats::g2d::readPalettes)
								   : std::unexpected(animations.error());
	if (!spriteColors) {
		return std::unexpected(spriteColors.error());
	}
	if (cells->cells.empty() || animations->sequences.empty() || animations->sequences[0].frames.empty() ||
		colors->colors.size() < kBackgroundRows * kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": too few cells, animations or colours"});
	}
	art.backdrop = std::move(*backdrop);
	art.backdropTiles = std::move(*backdropTiles);
	art.colors = std::move(colors->colors);
	art.cells = std::move(*cells);
	art.spriteTiles = std::move(*spriteTiles);
	art.animations = std::move(*animations);
	art.spriteColors = std::move(*spriteColors);
	auto fontFile = tree.member(kFontArchive, kMessageFont);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto box = font ? readMessageArt(tree, frameStyle) : std::unexpected(Error{font.error().message});
	if (!box) {
		return std::unexpected(Error{"the autograph screen's font: " + box.error().message});
	}
	art.font = std::move(*font);
	art.box = std::move(*box);
	auto file = tree.member(kBankArchive, kLineBank);
	auto lines = file ? formats::readBank(*file, art.font.glyphs.size()) : std::unexpected(Error{file.error().message});
	if (!lines || lines->size() <= kLastLine) {
		return std::unexpected(Error{"bank 425: " + (lines ? std::string("too few entries") : lines.error().message)});
	}
	art.lines = std::move(*lines);
	auto labelFile = tree.member(kFontArchive, kLabelFont);
	auto labelFont = labelFile ? formats::readFont(*labelFile) : std::unexpected(Error{labelFile.error().message});
	auto lettered = labelFont ? letterDone(art.spriteTiles, *labelFont, art.lines[kLastLine])
							  : std::unexpected(Error{"DONE's font: " + labelFont.error().message});
	if (!lettered) {
		return std::unexpected(lettered.error());
	}
	// The label's OAMs name colour row 1, where the game shows member 1's row 0 (menu_autograph.py's pictures).
	if (art.spriteColors.colors.size() < kLabelRow * kRowColors + kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": the sprites' colours have no row for DONE's label"});
	}
	std::copy_n(art.spriteColors.colors.begin(), kRowColors, art.spriteColors.colors.begin() + kLabelRow * kRowColors);
	const auto answerMember = [&]<typename T>(std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
		auto bytes = tree.member(kAnswerArchive, n);
		auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
		return out ? out
				   : std::unexpected(Error{std::string(kAnswerArchive) + " member " + std::to_string(n) + ": " +
										   out.error().message});
	};
	auto answerTiles = answerMember(kAnswerTiles, formats::g2d::readTiles);
	auto answerColors = answerTiles ? answerMember(kAnswerColors, formats::g2d::readPalettes)
									: std::unexpected(answerTiles.error());
	if (!answerColors) {
		return std::unexpected(answerColors.error());
	}
	if (answerColors->colors.size() < art.answers.size() * kRowColors) {
		return std::unexpected(Error{std::string(kAnswerArchive) + ": fewer than two rows of colours"});
	}
	art.answerTiles = std::move(*answerTiles);
	art.answerColors = std::move(answerColors->colors);
	for (std::size_t b = 0; b < art.answers.size(); ++b) {
		for (std::size_t f = 0; f < art.answers[b].size(); ++f) {
			auto screen = answerMember(kFirstAnswer + b + kAnswerStep * f, formats::g2d::readScreen);
			if (!screen) {
				return std::unexpected(screen.error());
			}
			for (formats::g2d::ScreenEntry &e : screen->entries) {
				e.palette = static_cast<std::uint8_t>(b);  // the box gives YES its first row and NO its second
			}
			art.answers[b][f] = std::move(*screen);
		}
	}
	return art;
}

void drawAutographPen(render::Picture &out, const AutographArt &art, const AutographScreen &screen) {
	constexpr std::int64_t kArm = 3;
	if (screen.stage != AutographStage::Drawing) {
		return;
	}
	const std::uint16_t paper = colorAt(art.colors, kCanvasRow, kPaper), ink = colorAt(art.colors, kCanvasRow, kInk);
	for (const bool ring : {true, false}) {
		for (std::int64_t d = -kArm - (ring ? 1 : 0); d <= kArm + (ring ? 1 : 0); ++d) {
			for (std::int64_t side = ring ? -1 : 0; side <= (ring ? 1 : 0); ++side) {
				putPixel15(out, screen.pen.x + d, screen.pen.y + side, ring ? paper : ink);
				putPixel15(out, screen.pen.x + side, screen.pen.y + d, ring ? paper : ink);
			}
		}
	}
}

std::array<std::uint32_t, 2> autographLetters(const AutographArt &art) {
	return {static_cast<std::uint32_t>(lettersOf(art.lines[kRightQuestion], 0)),
			static_cast<std::uint32_t>(lettersOf(art.lines[kRedoQuestion], 0))};
}

render::Picture autographBottom(const AutographArt &art, const AutographScreen &screen) {
	render::Picture out = blackScreen();
	drawLayer(out, art.backdrop, art.backdropTiles, art.colors);
	// DONE's press shows from the frame it asks until NO on the first question, and on through YES's fade.
	const bool pressed = screen.stage == AutographStage::Asking || screen.stage == AutographStage::Closing ||
						 screen.stage == AutographStage::Closed;
	const std::size_t animation = pressed && art.animations.sequences.size() > kPressedAnimation ? kPressedAnimation
																									 : kRestAnimation;
	const std::uint32_t since = screen.stage == AutographStage::Asking ? screen.frames : kFadeInFrames;
	drawCellAt(out, art.cells, cellAt(art.animations.sequences[animation], since), art.spriteTiles,
			   art.spriteColors, kDoneButtonX, kDoneButtonY);
	const std::uint16_t paper = colorAt(art.colors, kCanvasRow, kPaper), ink = colorAt(art.colors, kCanvasRow, kInk);
	for (std::int32_t y = 0; y < kCanvasHeight; ++y) {
		for (std::int32_t x = 0; x < kCanvasWidth; ++x) {
			if (canvasInk(screen.canvas, x, y)) {
				putPixel15(out, kCanvasX + x, kCanvasY + y, ink);
			} else if (screen.painted) {
				putPixel15(out, kCanvasX + x, kCanvasY + y, paper);
			}
		}
	}
	const auto title = characters(art.lines[kTitle]);
	writeLetters(out, art.font, title, kTitleX + (kTitleWidth - lettersWidth(art.font, title)) / 2, kTitleY,
				 art.box.windowColors[kLetterInk], art.box.windowColors[kLetterShadow]);
	const bool asking = screen.stage == AutographStage::Asking || screen.stage == AutographStage::Redo;
	if (asking) {
		const std::size_t asked = screen.stage == AutographStage::Asking ? kRightQuestion : kRedoQuestion;
		const formats::Message &line = art.lines[asked];
		// The first letter shows on the question's second frame, then one each letterFrames.
		const std::uint32_t each = std::max<std::uint32_t>(screen.letterFrames, 1);
		const std::size_t shown = screen.frames < kFirstLetter ? 0 : (screen.frames - kFirstLetter) / each + 1;
		pasteOpaque(out, messagePicture(line, 0, art.font, art.box, {}, {}, shown), 0, kMessageY);
	}
	if (asking && screen.frames >= autographAskFrames(screen)) {
		for (std::size_t b = 0; b < art.answers.size(); ++b) {
			std::size_t frame = 0;
			if (screen.button && *screen.button == b) {
				frame = static_cast<std::size_t>(std::ranges::count_if(
					kAnswerFrameAt, [&](std::uint32_t at) { return screen.pressedFrames >= at; }));
			}
			const formats::g2d::Screen &shown = art.answers[b][frame];
			const std::size_t bytes = std::size_t{shown.width} * shown.height * render::kRgbaBytes;
			render::Picture button{{shown.width, shown.height}, std::vector<std::uint8_t>(bytes)};
			drawLayer(button, shown, art.answerTiles, art.answerColors);
			pasteOpaque(out, button, kAnswerAt[b][0], kAnswerAt[b][1]);
		}
	}
	darken(out, fade(screen));
	return out;
}

}  // namespace pt::apps
