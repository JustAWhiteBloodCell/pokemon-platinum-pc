#include "apps/phrase_view.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// graphic/pmsi.narc's members (field-menus.md, The phrase screen).
constexpr const char *kArchive = "graphic/pmsi.narc";
constexpr std::size_t kFrameScreen = 0, kFrameTiles = 1, kListScreen = 2, kListTiles = 3, kBackdropScreen = 4,
					  kBackdropTiles = 5, kColors = 6, kModeScreen = 11, kChosenButton = 15, kOtherButton = 16,
					  kModeTiles = 20, kModeColors = 21, kCells = 7, kSpriteTiles = 9, kSpriteColors = 10,
					  kButtonCells = 22, kButtonTiles = 24, kButtonColors = 25;
// The bottom screen's scroll buttons while a list is shown: cells 0 (up) and 2 (down), centred at these points, each
// shown while rows lie past the list's top or bottom.
constexpr std::size_t kUpButton = 0, kDownButton = 2;
constexpr std::array<std::int32_t, 2> kUpButtonAt{192, 56}, kDownButtonAt{192, 136};
// The arrows at the phrase's sides while the cursor is on a slot: cells 9 (pointing left) and 8, centred at these
// points (read from the game's OAM).
constexpr std::size_t kLeftArrow = 9, kRightArrow = 8;
constexpr std::array<std::array<std::int32_t, 2>, 2> kArrowAt{{{6, 24}, {250, 24}}};
// member 8's animations: the cursor in use shows kBlinkFrames and hides as many; the arrows step a pixel outward
// every kArrowStepFrames, kArrowSteps steps and back.
constexpr std::int32_t kBlinkFrames = 16, kArrowStepFrames = 4, kArrowSteps = 5;
// A list's arrows step with the screen's own clock, whenever the list opened or its cursor moved: their first step
// on frames 9 short of a multiple of 20 after the screen opens (read from the game's OAM in two lists opened 30
// frames apart).
constexpr std::int32_t kListArrowsPhase = 9;
// The cursor on a plate: cell 2 centred on CONFIRM or CANCEL, under the layers of priority below 3.
constexpr std::size_t kPlateCursor = 2;
constexpr std::array<std::array<std::int32_t, 2>, 2> kPlateCursorAt{{{64, 56}, {192, 56}}};
// A group's list (BG2, priority 2): the words in two columns at x 32 and 144, rows 24 apart from y 48, in palette
// row 12's colours 1 and 2, the layer blended over the ones below at 15 and 1 sixteenths (BLDCNT 0x3F44, BLDALPHA
// 0x010F) inside window 0. BG3 stands 40 up so its plates hide under the phrase (40 and 44 draw the same).
constexpr std::int64_t kListX = 32, kListColumnStep = 112, kListY = 48, kListRowStep = 24, kListTextY = 0;
constexpr std::size_t kListRow = 12;
constexpr std::uint8_t kListInk = 1, kListShadow = 2;
constexpr unsigned kListAlpha = 15, kUnderAlpha = 1;
constexpr std::int64_t kBackdropUp = 40;
// Its sprites at priority 2: cell 5 frames the chosen word, centred at kWordCursorAt for the first shown row's left
// word; cells 6 and 7 point down and up while rows lie past the list's bottom or top, at these points before their
// steps.
constexpr std::size_t kWordCursor = 5, kDownArrow = 6, kUpArrow = 7;
constexpr std::array<std::int32_t, 2> kWordCursorAt{72, 56}, kDownArrowAt{240, 144}, kUpArrowAt{240, 64};
// Each group's list (field-menus.md, The phrase screen): ARM9's table of 12 rows of 12 bytes, a row's u32 at + 4 the
// list's RAM address and its u32 at + 8 the count of entries. An entry is a word id, or kRun followed by a count n
// and n ids, the first of which is listed.
constexpr rom::CodeTable kGroupLists{std::nullopt, 0xF7864};
constexpr std::uint32_t kArm9Base = 0x02000000, kListRowBytes = 12, kListAt = 4, kListCount = 8;
constexpr std::uint16_t kRun = 0xFFFE;
constexpr std::uint32_t kEntryBytes = 2;
constexpr std::size_t kMaxListBytes = 0x1000;  // the longest list's bytes, folded runs included, is far below this
// What locks a group's words: groups 0 and 1 hold species (seen), 2 and 3 moves (all or none), 7 the greetings
// (bank 441's first six ids, a bit each) and 10 the trendy words (bank 444's 32, a bit each).
constexpr std::size_t kSpeciesGroups = 2, kMoveGroups = 4, kGreetingsGroup = 7, kTrendyGroup = 10;
constexpr std::size_t kGreetingsBank = 6, kTrendyBank = 9, kGreetings = 6;

// Choosing a group: cell 1 frames the slot over everything, and cell 3 frames the group under the phrase's layer,
// centred at kGroupCursorAt, a column and a row of the grid apart.
constexpr std::size_t kSlotFrame = 1, kGroupCursor = 3, kGroupsCancelCursor = 11;
constexpr std::array<std::int32_t, 2> kGroupsCancelCursorAt{132, 150};  // cell 11 over the groups' CANCEL row
constexpr std::array<std::int32_t, 2> kSlotFrameAt{74, 16}, kGroupCursorAt{48, 54};
// The message banks: the groups' names, the plates' words and the screen's lines.
constexpr std::uint16_t kGroupBank = 436, kLineBank = 437, kPlateBank = 438, kSentenceBank = 449;
// The word banks in the ids' order, and how many ids each takes (field-menus.md, The phrase screen).
constexpr std::array<std::uint16_t, 11> kWordBanks{412, 648, 624, 611, 439, 440, 441, 442, 443, 444, 445};
constexpr std::array<std::uint16_t, 11> kWordCounts{496, 468, 18, 124, 38, 38, 107, 104, 47, 32, 23};
constexpr std::uint16_t kWordIdBits = 0x0FFF;
// The sentence's slot command (its parameter the slot) and the sentence's colours: palette row 0 is row 5's while
// 782's kind is shown.
constexpr std::uint16_t kSlotCommand = 0x11C;
constexpr std::size_t kKindRow = 5;
constexpr std::size_t kLocked = 12, kChoose = 0, kConfirm = 0, kCancel = 1, kLastLine = 12;
// The quit question: bank 437's entry 8 in the message box, and its YES and NO (entries 9 and 10) in a window 8 tiles
// wide and 4 high with its frame's top left at (176, 112).
constexpr std::size_t kQuitLine = 8, kQuitYes = 9, kQuitNo = 10;
constexpr std::size_t kAnswerLine = 6;  // the answer question's line (A on CONFIRM), in the same window
constexpr std::uint32_t kQuitColumns = 8;
constexpr std::array<std::int64_t, 2> kQuitAt{176, 112};
// Its letters and their shadow are this screen's palette row 11's colours 1 and 2.
constexpr std::size_t kQuitRow = 11;
constexpr std::uint8_t kQuitInk = 1, kQuitShadow = 2;
constexpr std::int64_t kQuitWordsX = 14;  // the words from the window's left, 6 further in than the field's
// The cursor's cell, 6 x 12 from (8, 9) of the picture on the cursor's row, 16 down for NO, is row 11's colour 15
// where the window's paper shows.
constexpr std::int64_t kQuitCursorX = 8, kQuitCursorY = 9, kQuitCursorW = 6, kQuitCursorH = 12, kQuitRowStep = 16;
constexpr std::uint8_t kQuitCursorPaper = 15;
constexpr std::uint32_t kWidth = 256, kHeight = 192;
constexpr std::int64_t kTile = kTileSize;

// The bottom screen's buttons, in tiles, their palette rows and their labels (bank 437) in pl_font's member 2, two
// lines centred in the button from the label's top down, a line kLabelLine apart, glyph values 1, 2 and 3 in the
// row's colours 1, 2 and 3. The chosen button's label stands a pixel higher.
constexpr std::array<std::array<std::int64_t, 2>, 2> kButtonAt{{{3, 3}, {3, 14}}};
constexpr std::size_t kChosenRow = 1, kOtherRow = 0;
constexpr std::array<std::size_t, 2> kButtonLabel{11, 12};
constexpr std::int64_t kChosenLabelTop = 13, kOtherLabelTop = 14;
constexpr std::int64_t kButtonWidth = 88, kLabelLine = 16;
constexpr std::size_t kButtonFont = 2;
constexpr std::uint8_t kLetter = 1, kLetterShadow = 2, kLetterBack = 3;

// A window of text: its place and size in pixels, its palette row and the colours in it.
struct Window {
	std::int64_t x, y, w, h;
	std::size_t row;
	std::uint8_t fill, ink, shadow;
};
// The groups' windows: 3 columns 80 pixels apart, 4 rows 24 apart, on the list's layer.
// BG1 stands 4 pixels right of and 2 above its screen's place (read off the game's screen).
// Choosing a group it stands 26 up, not darkened, so the groups' CANCEL row (tile rows 21 and 22) shows.
constexpr std::int64_t kListRight = 4, kListUp = 2, kGroupsUp = 26;
// ABC MODE shows the layer's right half, its letters' page: A to Z and the other words' mark in 10 columns 16 pixels
// apart and rows 16 apart from (kLettersX, kLettersY) of that half, a letter no word begins with in the locked ink.
constexpr std::int64_t kHalf = 256, kLettersX = 47, kLettersY = 92, kLetterStep = 16, kLetterColumns = 10;
constexpr Window kGroupsCancel{8, 168, 232, 16, 11, 15, 1, 2};
// Its text stands 4 pixels right of the window's centre.
constexpr std::int64_t kGroupsCancelTextY = 0, kGroupsCancelTextRight = 4;
constexpr Window kGroupWindow{8, 72, 72, 16, 11, 15, 1, 2};
constexpr std::int64_t kGroupColumnStep = 80, kGroupRowStep = 24, kGroupColumns = 3;
// A locked group's ??? (field-menus.md, The phrase screen).
constexpr std::uint8_t kLockedInk = 3, kLockedShadow = 4;
constexpr std::array<Window, 2> kPlateWindows{{{24, 48, 80, 16, 13, 14, 1, 2}, {152, 48, 80, 16, 13, 14, 1, 2}}};
constexpr Window kMessageWindow{16, 168, 216, 16, 11, 9, 1, 2};
// The message's frame, the field's tiles (play.md, Talking) around kMessageWindow: tile rows 20 to 23, the window's
// columns 2 to 28 with two frame columns at each side and one more at the right.
constexpr std::int64_t kBoxTop = 20, kBoxBottom = 23, kBoxLeft = 2, kBoxRight = 29;
constexpr std::size_t kTopBand = 0, kMiddleBand = 6, kBottomBand = 12, kBandMiddle = 2, kBandRight = 3;
constexpr Window kPhraseWindow{24, 8, 216, 32, 0, 13, 1, 2};
// A word's slot in the sentence: kSlotGap clear at each side, its width and fill; the sentence's lines are 16 apart.
constexpr std::int64_t kSlotWidth = 96, kSlotGap = 2, kSentenceLine = 16;
constexpr std::uint8_t kSlotFill = 14, kSlotShadow = 6;
// The text's top in its window.
constexpr std::int64_t kGroupTextY = 0, kPlateTextY = 0, kMessageTextY = 0;
// BG1, the list, shows only inside window 0, x 0 to 254 and y 0 to 159 (WIN0H 0xFF, WIN0V 0xA0, WINOUT 0x3D), and is
// darkened there by 10 sixteenths (BLDCNT 0xC2, BLDY 10) while the phrase has the cursor.
constexpr std::int64_t kWindowRight = 255, kWindowBottom = 160;
constexpr unsigned kDarken = 10, kSixteenths = 16;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(
			Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, const formats::Font &font,
										   std::size_t least) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto lines = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(Error{file.error().message});
	if (lines && lines->size() < least) {
		return std::unexpected(Error{"bank " + std::to_string(n) + " is short"});
	}
	if (!lines) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": " + lines.error().message});
	}
	return lines;
}

render::Picture clear() {
	return {{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * render::kRgbaBytes, 0)};
}

std::uint16_t colorAt(const std::vector<std::uint16_t> &colors, std::size_t row, std::uint8_t index) {
	const std::size_t at = row * kRowColors + index;
	return at < colors.size() ? colors[at] : 0;
}

// The window filled, and `text` in it from `x` (centred when x is negative) and `ty` down.
void writeWindow(render::Picture &out, const PhraseArt &art, const Window &w, const formats::Message &text,
				 std::int64_t x, std::int64_t ty, std::uint8_t ink, std::uint8_t shadow) {
	const std::uint16_t fill = colorAt(art.colors, w.row, w.fill);
	for (std::int64_t y = w.y; y < w.y + w.h; ++y) {
		for (std::int64_t px = w.x; px < w.x + w.w; ++px) {
			putPixel15(out, px, y, fill);
		}
	}
	const std::vector<std::uint16_t> codes = characters(text);
	const std::int64_t left = x >= 0 ? x : (w.w - lettersWidth(art.font, codes)) / 2;
	writeLetters(out, art.font, codes, w.x + left, w.y + ty, colorAt(art.colors, w.row, ink),
				 colorAt(art.colors, w.row, shadow));
}

// The message box's frame around kMessageWindow, colour 0 left clear.
void drawBoxFrame(render::Picture &out, const MessageArt &box) {
	for (std::int64_t row = kBoxTop; row <= kBoxBottom; ++row) {
		const std::size_t band = row == kBoxTop ? kTopBand : row == kBoxBottom ? kBottomBand : kMiddleBand;
		for (std::int64_t column = kBoxLeft - 2; column < kBoxRight + 3; ++column) {
			std::size_t tile = band + kBandMiddle;
			if (column < kBoxLeft) {
				tile = band + static_cast<std::size_t>(column + 2 - kBoxLeft);
			} else if (column >= kBoxRight) {
				tile = band + kBandRight + static_cast<std::size_t>(column - kBoxRight);
			} else if (band == kMiddleBand) {
				continue;  // the window's own cells
			}
			for (std::uint32_t y = 0; y < kTileSize; ++y) {
				for (std::uint32_t x = 0; x < kTileSize; ++x) {
					const std::uint8_t v = box.frame.pixel(tile, x, y);
					if (v != 0) {
						putPixel15(out, column * kTile + x, row * kTile + y, box.frameColors[v]);
					}
				}
			}
		}
	}
}

// A word's text, or nothing for an id no bank holds.
const formats::Message *wordText(const PhraseArt &art, std::uint16_t id) {
	std::uint16_t n = id & kWordIdBits;
	for (std::size_t b = 0; b < kWordCounts.size() && b < art.words.size(); ++b) {
		if (n < kWordCounts[b]) {
			return n < art.words[b].size() ? &art.words[b][n] : nullptr;
		}
		n = static_cast<std::uint16_t>(n - kWordCounts[b]);
	}
	return nullptr;
}

// The phrase's sentence in kPhraseWindow: its letters, and at each slot the slot's fill with the word in it.
void writeSentence(render::Picture &out, const PhraseArt &art, const PhraseView &view,
				   const std::vector<std::uint16_t> &colors) {
	const Window &w = kPhraseWindow;
	const std::uint16_t ink = colorAt(colors, w.row, w.ink), shadow = colorAt(colors, w.row, w.shadow);
	if (view.sentence >= art.sentences.size()) {
		return;
	}
	std::int64_t x = w.x, y = w.y;
	for (const formats::Token &t : art.sentences[view.sentence].tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			const std::uint16_t code = t.code;
			x = writeLetters(out, art.font, std::span(&code, 1), x, y, ink, shadow);
		} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			x = w.x;
			y += kSentenceLine;
		} else if (t.kind == formats::Token::Kind::Command && t.code == kSlotCommand && !t.params.empty()) {
			const std::size_t slot = t.params[0];
			const std::uint16_t fill = colorAt(colors, w.row, kSlotFill);
			x += kSlotGap;
			for (std::int64_t py = y; py < y + kSentenceLine; ++py) {
				for (std::int64_t px = x; px < x + kSlotWidth; ++px) {
					putPixel15(out, px, py, fill);
				}
			}
			if (slot < view.words.size()) {
				if (const formats::Message *word = wordText(art, view.words[slot])) {
					writeLetters(out, art.font, characters(*word), x, y, ink, colorAt(colors, w.row, kSlotShadow));
				}
			}
			x += kSlotWidth + kSlotGap;
		}
	}
}

// A message's lines, split at its line breaks, without its commands.
std::vector<std::vector<std::uint16_t>> textLines(const formats::Message &message) {
	std::vector<std::vector<std::uint16_t>> out(1);
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.back().push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			out.emplace_back();
		}
	}
	return out;
}

// The letters from (x, y) with each glyph value 1 to 3 in colours[value - 1], 0 left clear.
void writeCells(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes, std::int64_t x,
				std::int64_t y, const std::array<std::uint16_t, 3> &colors) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v != 0 && gx < (g < font.widths.size() ? font.widths[g] : formats::Font::cell)) {
					putPixel15(out, x + gx, y + gy, colors[v - 1u]);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}

// `over`'s drawn pixels onto `out` with its top left at (x, y).
void place(render::Picture &out, const render::Picture &over, std::int64_t x, std::int64_t y) {
	for (std::uint32_t oy = 0; oy < over.extent.height; ++oy) {
		for (std::uint32_t ox = 0; ox < over.extent.width; ++ox) {
			const std::int64_t tx = x + ox, ty = y + oy;
			const std::size_t from = (std::size_t{oy} * over.extent.width + ox) * render::kRgbaBytes;
			if (over.rgba[from + render::kAlpha] == 0 || tx < 0 || ty < 0 || tx >= out.extent.width ||
				ty >= out.extent.height) {
				continue;
			}
			const auto to = static_cast<std::size_t>(ty * out.extent.width + tx) * render::kRgbaBytes;
			std::copy_n(&over.rgba[from], render::kRgbaBytes, &out.rgba[to]);
		}
	}
}

// `over`'s drawn pixels onto `out`.
void place(render::Picture &out, const render::Picture &over) {
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		if (over.rgba[i + render::kAlpha] != 0) {
			std::copy_n(&over.rgba[i], render::kRgbaBytes, &out.rgba[i]);
		}
	}
}

// The screen's view of a layer as wide as `p` scrolled `right` pixels right and `up` up, wrapping across its width.
render::Picture shifted(const render::Picture &p, std::int64_t right, std::int64_t up) {
	render::Picture out = clear();
	const auto wide = static_cast<std::int64_t>(p.extent.width);
	for (std::int64_t y = 0; y + up < static_cast<std::int64_t>(p.extent.height) && y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			const auto from =
				static_cast<std::size_t>((y + up) * wide + (x - right + wide) % wide) * render::kRgbaBytes;
			const auto to = static_cast<std::size_t>(y * kWidth + x) * render::kRgbaBytes;
			std::copy_n(&p.rgba[from], render::kRgbaBytes, &out.rgba[to]);
		}
	}
	return out;
}

// Nothing of `p` left at or right of x `right`, or at or below y `bottom`.
void inside(render::Picture &p, std::int64_t right, std::int64_t bottom) {
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			if (x >= right || y >= bottom) {
				p.rgba[static_cast<std::size_t>(y * kWidth + x) * render::kRgbaBytes + render::kAlpha] = 0;
			}
		}
	}
}

bool blinkShown(std::int32_t clock) { return clock >= 0 && (clock / kBlinkFrames) % 2 == 0; }
std::int32_t arrowStep(std::int32_t clock) { return (clock / kArrowStepFrames) % kArrowSteps; }

// `over`'s drawn pixels onto `out`, each channel (over * a + out * b) / 16 at 5 bits, at most 31.
void blend(render::Picture &out, const render::Picture &over, unsigned a, unsigned b) {
	constexpr unsigned kTop = 31;
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		if (over.rgba[i + render::kAlpha] == 0) {
			continue;
		}
		for (std::size_t k = 0; k < render::kColorChannels; ++k) {
			const unsigned mixed = (over.rgba[i + k] >> 3) * a + (out.rgba[i + k] >> 3) * b;
			const unsigned five = std::min(kTop, mixed / kSixteenths);
			out.rgba[i + k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
		}
	}
}

// Each colour of the rows above `rows` darkened as the DS's brightness decrease does it, at 5 bits a channel.
void darken(render::Picture &p, std::int64_t rows, unsigned evy) {
	for (std::size_t i = 0; i < std::size_t{kWidth} * static_cast<std::size_t>(rows) * render::kRgbaBytes;
		 i += render::kRgbaBytes) {
		for (std::size_t k = 0; k < render::kColorChannels; ++k) {
			const unsigned five = p.rgba[i + k] >> 3;
			const unsigned dark = five - (five * evy) / kSixteenths;
			p.rgba[i + k] = static_cast<std::uint8_t>(dark << 3 | dark >> 2);
		}
	}
}

}  // namespace

// A u16 of ARM9 at RAM address `at`.
Result<std::uint16_t> arm9u16(const rom::Image &image, std::uint32_t at) {
	if (at < kArm9Base) {
		return std::unexpected(Error{"the phrase lists: an address below ARM9"});
	}
	auto bytes = rom::codeAt(image, rom::CodeTable{std::nullopt, at - kArm9Base}, sizeof(std::uint16_t));
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	return rom::le16(*bytes, 0);
}

Result<std::array<std::vector<std::uint16_t>, kPhraseGroups>> readGroupLists(const rom::Image &image) {
	auto table = rom::codeAt(image, kGroupLists, kPhraseGroups * kListRowBytes);
	if (!table) {
		return std::unexpected(Error{"the phrase lists' table: " + table.error().message});
	}
	std::array<std::vector<std::uint16_t>, kPhraseGroups> out;
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		std::uint32_t at = rom::le32(*table, g * kListRowBytes + kListAt);
		const std::uint32_t count = rom::le32(*table, g * kListRowBytes + kListCount);
		const std::uint32_t end = at + kMaxListBytes;
		while (out[g].size() < count) {
			auto entry = at < end ? arm9u16(image, at) : std::unexpected(Error{"a phrase list runs too long"});
			if (!entry) {
				return std::unexpected(entry.error());
			}
			at += kEntryBytes;
			if (*entry != kRun) {
				out[g].push_back(*entry);
				continue;
			}
			auto n = arm9u16(image, at);
			auto first = n ? arm9u16(image, at + kEntryBytes) : std::unexpected(n.error());
			if (!first || *n == 0) {
				return std::unexpected(first ? Error{"a phrase list's run of no words"} : first.error());
			}
			out[g].push_back(*first);
			at += kEntryBytes * (1U + *n);
		}
	}
	return out;
}

Result<PhraseArt> readPhraseArt(const fs::Tree &tree) {
	PhraseArt art;
	const std::array<std::pair<formats::g2d::Screen *, std::size_t>, 6> screens{
		{{&art.frame, kFrameScreen},
		 {&art.list, kListScreen},
		 {&art.backdrop, kBackdropScreen},
		 {&art.modes, kModeScreen},
		 {&art.buttons[0], kChosenButton},
		 {&art.buttons[1], kOtherButton}}};
	for (const auto &[into, n] : screens) {
		auto read = member<formats::g2d::Screen>(tree, n, formats::g2d::readScreen);
		if (!read) {
			return std::unexpected(read.error());
		}
		*into = std::move(*read);
	}
	const std::array<std::pair<formats::g2d::Tiles *, std::size_t>, 4> tiles{
		{{&art.frameTiles, kFrameTiles}, {&art.listTiles, kListTiles}, {&art.backdropTiles, kBackdropTiles},
		 {&art.modeTiles, kModeTiles}}};
	for (const auto &[into, n] : tiles) {
		auto read = member<formats::g2d::Tiles>(tree, n, formats::g2d::readTiles);
		if (!read) {
			return std::unexpected(read.error());
		}
		*into = std::move(*read);
	}
	auto cells = member<formats::g2d::Cells>(tree, kCells, formats::g2d::readCells);
	auto spriteTiles = cells ? member<formats::g2d::Tiles>(tree, kSpriteTiles, formats::g2d::readTiles)
							 : std::unexpected(cells.error());
	auto spriteColors = spriteTiles
							? member<formats::g2d::Palettes>(tree, kSpriteColors, formats::g2d::readPalettes)
							: std::unexpected(spriteTiles.error());
	if (!spriteColors) {
		return std::unexpected(spriteColors.error());
	}
	if (cells->cells.size() <= std::max({kLeftArrow, kRightArrow, kPlateCursor, kWordCursor, kDownArrow, kUpArrow,
										 kGroupsCancelCursor})) {
		return std::unexpected(Error{std::string(kArchive) + ": too few cells"});
	}
	auto buttonCells = member<formats::g2d::Cells>(tree, kButtonCells, formats::g2d::readCells);
	auto buttonTiles = buttonCells ? member<formats::g2d::Tiles>(tree, kButtonTiles, formats::g2d::readTiles)
								   : std::unexpected(buttonCells.error());
	auto buttonColors = buttonTiles
							? member<formats::g2d::Palettes>(tree, kButtonColors, formats::g2d::readPalettes)
							: std::unexpected(buttonTiles.error());
	if (!buttonColors) {
		return std::unexpected(buttonColors.error());
	}
	if (buttonCells->cells.size() <= std::max(kUpButton, kDownButton)) {
		return std::unexpected(Error{std::string(kArchive) + ": too few button cells"});
	}
	art.buttonCells = std::move(*buttonCells);
	art.buttonTiles = std::move(*buttonTiles);
	art.buttonColors = std::move(*buttonColors);
	art.cells = std::move(*cells);
	art.spriteTiles = std::move(*spriteTiles);
	art.spriteColors = std::move(*spriteColors);
	auto colors = member<formats::g2d::Palettes>(tree, kColors, formats::g2d::readPalettes);
	auto modeColors = colors ? member<formats::g2d::Palettes>(tree, kModeColors, formats::g2d::readPalettes)
							 : std::unexpected(colors.error());
	if (!modeColors) {
		return std::unexpected(modeColors.error());
	}
	if (colors->colors.empty() || modeColors->colors.empty()) {
		return std::unexpected(Error{std::string(kArchive) + ": a palette with no colours"});
	}
	art.colors = std::move(colors->colors);
	art.modeColors = std::move(modeColors->colors);
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the phrase screen's font: " + font.error().message});
	}
	art.font = std::move(*font);
	auto bf = tree.member("graphic/pl_font.narc", kButtonFont);
	auto bfont = bf ? formats::readFont(*bf) : std::unexpected(Error{bf.error().message});
	if (!bfont) {
		return std::unexpected(Error{"button font: " + bfont.error().message});
	}
	art.buttonFont = std::move(*bfont);
	auto menu = readMenuArt(tree);
	if (!menu) {
		return std::unexpected(Error{"the phrase screen's YES/NO window: " + menu.error().message});
	}
	art.menu = std::move(*menu);
	auto box = readMessageArt(tree);
	if (!box) {
		return std::unexpected(Error{"the phrase screen's message box: " + box.error().message});
	}
	art.box = std::move(*box);
	auto groups = bank(tree, kGroupBank, art.font, kLocked + 1);
	auto plates = groups ? bank(tree, kPlateBank, art.font, kCancel + 1) : std::unexpected(groups.error());
	auto lines = plates ? bank(tree, kLineBank, art.font, kLastLine + 1) : std::unexpected(plates.error());
	if (!lines) {
		return std::unexpected(lines.error());
	}
	art.groups = std::move(*groups);
	art.plates = std::move(*plates);
	art.lines = std::move(*lines);
	auto sentences = bank(tree, kSentenceBank, art.font, 1);
	if (!sentences) {
		return std::unexpected(sentences.error());
	}
	art.sentences = std::move(*sentences);
	for (std::size_t b = 0; b < kWordBanks.size(); ++b) {
		auto words = bank(tree, kWordBanks[b], art.font, kWordCounts[b]);
		if (!words) {
			return std::unexpected(words.error());
		}
		art.words.push_back(std::move(*words));
	}
	auto lists = readGroupLists(tree.image());
	if (!lists) {
		return std::unexpected(lists.error());
	}
	art.lists = std::move(*lists);
	// Palette row 0 is the kind's row (see kKindRow).
	if (art.colors.size() < (kKindRow + 1) * kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": the palette has no row for the phrase's kind"});
	}
	for (const std::uint8_t k : {kQuitInk, kQuitShadow}) {
		art.menu.windowColors[k] = colorAt(art.colors, kQuitRow, k);
	}
	const auto kindRow = art.colors.begin() + static_cast<std::ptrdiff_t>(kKindRow * kRowColors);
	std::copy_n(kindRow, kRowColors, art.colors.begin());
	return art;
}

// The first id of word bank `bank` (the order of kWordBanks).
std::uint16_t firstId(std::size_t bank) {
	std::uint32_t first = 0;
	for (std::size_t b = 0; b < bank && b < kWordCounts.size(); ++b) {
		first += kWordCounts[b];
	}
	return static_cast<std::uint16_t>(first);
}

bool wordUnlocked(std::uint16_t id, std::size_t group, const PhraseLocks &locks) {
	if (group < kSpeciesGroups) {
		return id < locks.seen.size() && locks.seen[id];
	}
	if (group < kMoveGroups) {
		return locks.moves;
	}
	const std::uint16_t greetings = firstId(kGreetingsBank), trendy = firstId(kTrendyBank);
	if (group == kGreetingsGroup && id >= greetings && id < greetings + kGreetings) {
		return ((locks.greetings >> (id - greetings)) & 1U) != 0;
	}
	if (group == kTrendyGroup) {
		const unsigned n = id - trendy;
		return id >= trendy && n < kPhraseTrendyWords && ((locks.trendy >> n) & 1U) != 0;
	}
	return true;
}

std::vector<std::uint16_t> phraseWords(const PhraseArt &art, std::size_t group, const PhraseLocks &locks) {
	if (group >= art.lists.size()) {
		return {};
	}
	std::vector<std::uint16_t> out;
	for (const std::uint16_t id : art.lists[group]) {
		if (wordUnlocked(id, group, locks)) {
			out.push_back(id);
		}
	}
	return out;
}

std::array<bool, kPhraseLetters> phraseLetters(const PhraseArt &art, const PhraseView &view) {
	std::array<bool, kPhraseLetters> out{};
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		if (!view.groups[g]) {
			continue;
		}
		for (const std::uint16_t id : phraseWords(art, g, view.locks)) {
			const formats::Message *word = wordText(art, id);
			const std::vector<std::uint16_t> codes = word != nullptr ? characters(*word) : std::vector<std::uint16_t>{};
			if (!codes.empty()) {
				out[phraseLetter(codes.front())] = true;
			}
		}
	}
	return out;
}

const formats::Message *phraseWordText(const PhraseArt &art, std::uint16_t id) { return wordText(art, id); }

std::optional<std::pair<std::uint16_t, std::uint16_t>> phraseWordEntry(std::uint16_t id) {
	std::uint16_t n = id & kWordIdBits;
	for (std::size_t b = 0; b < kWordCounts.size(); ++b) {
		if (n < kWordCounts[b]) {
			return std::pair{kWordBanks[b], n};
		}
		n = static_cast<std::uint16_t>(n - kWordCounts[b]);
	}
	return std::nullopt;
}

std::size_t phraseLetter(std::uint16_t code) {
	return code >= kLetterA && code < kLetterA + kAlphabet ? std::size_t{code} - kLetterA : kAlphabet;
}

std::size_t phraseSlots(const PhraseArt &art, std::uint16_t sentence) {
	if (sentence >= art.sentences.size()) {
		return 0;
	}
	return static_cast<std::size_t>(std::ranges::count_if(art.sentences[sentence].tokens, [](const formats::Token &t) {
		return t.kind == formats::Token::Kind::Command && t.code == kSlotCommand;
	}));
}

render::Picture phraseTop(const PhraseArt &art, const PhraseView &view) {
	render::Picture out = clear();
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			putPixel15(out, x, y, art.colors[0]);  // the backdrop colour
		}
	}
	render::Picture frame = clear();
	render::Picture backdrop{{art.backdrop.width, art.backdrop.height},
							 std::vector<std::uint8_t>(
								 std::size_t{art.backdrop.width} * art.backdrop.height * render::kRgbaBytes, 0)};
	render::Picture list{{art.list.width, art.list.height},
						 std::vector<std::uint8_t>(
							 std::size_t{art.list.width} * art.list.height * render::kRgbaBytes, 0)};
	drawLayer(backdrop, art.backdrop, art.backdropTiles, art.colors);
	for (std::size_t i = 0; i < kPlateWindows.size(); ++i) {
		const Window &w = kPlateWindows[i];
		writeWindow(backdrop, art, w, art.plates[i == 0 ? kConfirm : kCancel], -1, kPlateTextY, w.ink, w.shadow);
	}
	drawLayer(list, art.list, art.listTiles, art.colors);
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		Window w = kGroupWindow;
		w.x += kGroupColumnStep * static_cast<std::int64_t>(g % kGroupColumns);
		w.y += kGroupRowStep * static_cast<std::int64_t>(g / kGroupColumns);
		const bool open = view.groups[g];
		writeWindow(list, art, w, art.groups[open ? g : kLocked], -1, kGroupTextY, open ? w.ink : kLockedInk,
					open ? w.shadow : kLockedShadow);
	}
	const std::int64_t cancelWidth = lettersWidth(art.font, characters(art.plates[kCancel]));
	const std::int64_t cancelLeft = (kGroupsCancel.w - cancelWidth) / 2 + kGroupsCancelTextRight;
	writeWindow(list, art, kGroupsCancel, art.plates[kCancel], cancelLeft, kGroupsCancelTextY, kGroupsCancel.ink,
				kGroupsCancel.shadow);
	const std::array<bool, kPhraseLetters> letters = phraseLetters(art, view);
	for (std::size_t l = 0; l < kPhraseLetters; ++l) {
		const std::size_t cell = l < kAlphabet ? l : kOthersCell;
		const std::int64_t x = kHalf + kLettersX + kLetterStep * static_cast<std::int64_t>(cell % kLetterColumns);
		const std::int64_t y = kLettersY + kLetterStep * static_cast<std::int64_t>(cell / kLetterColumns);
		const std::uint16_t code = l < kAlphabet ? static_cast<std::uint16_t>(kLetterA + l) : kOthersMark;
		writeLetters(list, art.font, std::array{code}, x, y,
					 colorAt(art.colors, kGroupWindow.row, letters[l] ? kGroupWindow.ink : kLockedInk),
					 colorAt(art.colors, kGroupWindow.row, letters[l] ? kGroupWindow.shadow : kLockedShadow));
	}
	const bool choosing = view.cursor == PhraseCursor::Group;
	const bool listing = view.cursor == PhraseCursor::Word;
	backdrop = shifted(backdrop, 0, listing || (choosing && view.blended) ? kBackdropUp : 0);
	list = shifted(list, kListRight - (view.abc ? kHalf : 0), choosing ? kGroupsUp : kListUp);
	if (!choosing) {
		darken(list, kWindowBottom, kDarken);
	}
	inside(list, kWindowRight, kWindowBottom);
	drawLayer(frame, art.frame, art.frameTiles, art.colors);
	drawBoxFrame(frame, art.box);
	const bool asking = view.cursor == PhraseCursor::Question;
	const PhraseCursor at = asking ? view.asked : view.cursor;  // a question keeps the cursor where it was asked
	const std::size_t line = !asking ? kChoose : view.question == PhraseQuestion::Answer ? kAnswerLine : kQuitLine;
	writeWindow(frame, art, kMessageWindow, art.lines[line], 0, kMessageTextY,
				kMessageWindow.ink, kMessageWindow.shadow);
	if (asking) {
		place(frame, yesNoPicture(art.menu, art.font, characters(art.lines[kQuitYes]), characters(art.lines[kQuitNo]),
								  view.quit, kQuitColumns, kQuitWordsX),
			  kQuitAt[0], kQuitAt[1]);
		const std::uint16_t paper = art.menu.windowColors[kQuitCursorPaper];
		const std::uint16_t cell = colorAt(art.colors, kQuitRow, kQuitCursorPaper);
		const std::int64_t top = kQuitAt[1] + kQuitCursorY + kQuitRowStep * view.quit;
		for (std::int64_t y = top; y < top + kQuitCursorH; ++y) {
			for (std::int64_t x = kQuitAt[0] + kQuitCursorX; x < kQuitAt[0] + kQuitCursorX + kQuitCursorW; ++x) {
				const auto i = static_cast<std::size_t>(y * kWidth + x) * render::kRgbaBytes;
				if (std::equal(&frame.rgba[i], &frame.rgba[i] + render::kRgbaBytes, rgbaOf15(paper).begin())) {
					putPixel15(frame, x, y, cell);
				}
			}
		}
	}
	const formats::Message none;
	writeWindow(frame, art, kPhraseWindow, none, 0, 0, kPhraseWindow.ink, kPhraseWindow.shadow);
	writeSentence(frame, art, view, art.colors);
	place(out, backdrop);
	if ((at == PhraseCursor::Confirm || at == PhraseCursor::Cancel) && blinkShown(view.clock)) {
		const auto &plate = kPlateCursorAt[at == PhraseCursor::Confirm ? 0 : 1];
		drawCellAt(out, art.cells, kPlateCursor, art.spriteTiles, art.spriteColors, plate[0], plate[1]);
	}
	if (listing) {
		const std::vector<std::uint16_t> words = phraseWords(art, view.group, view.locks);
		render::Picture shown = clear();
		const std::uint16_t ink = colorAt(art.colors, kListRow, kListInk);
		const std::uint16_t shadow = colorAt(art.colors, kListRow, kListShadow);
		for (std::size_t r = 0; r < kPhraseListRows; ++r) {
			for (std::size_t k = 0; k < kPhraseListColumns; ++k) {
				const std::size_t i = (view.top + r) * kPhraseListColumns + k;
				const formats::Message *word = i < words.size() ? wordText(art, words[i]) : nullptr;
				if (word != nullptr) {
					const std::int64_t x = kListX + kListColumnStep * static_cast<std::int64_t>(k);
					const std::int64_t y = kListY + kListRowStep * static_cast<std::int64_t>(r) + kListTextY;
					writeLetters(shown, art.font, characters(*word), x, y, ink, shadow);
				}
			}
		}
		inside(shown, kWindowRight, kWindowBottom);
		blend(out, shown, kListAlpha, kUnderAlpha);
		const std::size_t rows = (words.size() + kPhraseListColumns - 1) / kPhraseListColumns;
		if (view.word >= view.top * kPhraseListColumns && blinkShown(view.clock)) {
			const auto row = static_cast<std::int32_t>(view.word / kPhraseListColumns - view.top);
			const auto column = static_cast<std::int32_t>(view.word % kPhraseListColumns);
			drawCellAt(out, art.cells, kWordCursor, art.spriteTiles, art.spriteColors,
					   kWordCursorAt[0] + static_cast<std::int32_t>(kListColumnStep) * column,
					   kWordCursorAt[1] + static_cast<std::int32_t>(kListRowStep) * row);
		}
		const std::int32_t step = arrowStep(view.frames + kListArrowsPhase);
		if (view.top > 0 && view.clock >= 0) {
			drawCellAt(out, art.cells, kUpArrow, art.spriteTiles, art.spriteColors, kUpArrowAt[0],
					   kUpArrowAt[1] - step);
		}
		if (view.top + kPhraseListRows < rows && view.clock >= 0) {
			drawCellAt(out, art.cells, kDownArrow, art.spriteTiles, art.spriteColors, kDownArrowAt[0],
					   kDownArrowAt[1] + step);
		}
	} else if (choosing && view.blended) {
		blend(out, list, kListAlpha, kUnderAlpha);
	} else {
		place(out, list);
	}
	if (choosing && view.group == kPhraseGroups && blinkShown(view.clock)) {
		drawCellAt(out, art.cells, kGroupsCancelCursor, art.spriteTiles, art.spriteColors, kGroupsCancelCursorAt[0],
				   kGroupsCancelCursorAt[1]);
	} else if (choosing && view.group < kPhraseGroups && blinkShown(view.clock)) {
		const auto column = static_cast<std::int32_t>(view.group % kGroupColumns);
		const auto row = static_cast<std::int32_t>(view.group / kGroupColumns);
		drawCellAt(out, art.cells, kGroupCursor, art.spriteTiles, art.spriteColors,
				   kGroupCursorAt[0] + static_cast<std::int32_t>(kGroupColumnStep) * column,
				   kGroupCursorAt[1] + static_cast<std::int32_t>(kGroupRowStep) * row);
	}
	place(out, frame);
	const bool slotShown = at == PhraseCursor::Slot && (asking || blinkShown(view.clock));
	if (choosing || listing || slotShown) {
		drawCellAt(out, art.cells, kSlotFrame, art.spriteTiles, art.spriteColors, kSlotFrameAt[0], kSlotFrameAt[1]);
	}
	if (at == PhraseCursor::Slot && view.clock >= 0) {
		const std::int32_t step = arrowStep(view.arrows);
		drawCellAt(out, art.cells, kLeftArrow, art.spriteTiles, art.spriteColors, kArrowAt[0][0] - step,
				   kArrowAt[0][1]);
		drawCellAt(out, art.cells, kRightArrow, art.spriteTiles, art.spriteColors, kArrowAt[1][0] + step,
				   kArrowAt[1][1]);
	}
	return out;
}

render::Picture phraseBottom(const PhraseArt &art, const PhraseView &view) {
	render::Picture out = clear();
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			putPixel15(out, x, y, art.modeColors[0]);
		}
	}
	formats::g2d::Screen modes = art.modes;
	for (std::size_t b = 0; b < art.buttons.size(); ++b) {
		const formats::g2d::Screen &button = art.buttons[((b == 1) == view.abc) ? 0 : 1];
		for (unsigned y = 0; y < button.height / kTileSize; ++y) {
			for (unsigned x = 0; x < button.width / kTileSize; ++x) {
				const auto tx = static_cast<unsigned>(kButtonAt[b][0]) + x;
				const auto ty = static_cast<unsigned>(kButtonAt[b][1]) + y;
				if (tx < modes.width / kTileSize && ty < modes.height / kTileSize) {
					modes.entries[static_cast<std::size_t>(&modes.at(tx, ty) - modes.entries.data())] = button.at(x, y);
				}
			}
		}
	}
	drawLayer(out, modes, art.modeTiles, art.modeColors);
	for (std::size_t b = 0; b < art.buttons.size(); ++b) {
		const bool chosen = (b == 1) == view.abc;
		const std::size_t row = chosen ? kChosenRow : kOtherRow;
		const std::array<std::uint16_t, 3> colors{colorAt(art.modeColors, row, kLetter),
												  colorAt(art.modeColors, row, kLetterShadow),
												  colorAt(art.modeColors, row, kLetterBack)};
		const auto lines = textLines(art.lines[kButtonLabel[b]]);
		for (std::size_t i = 0; i < lines.size(); ++i) {
			const std::int64_t left = (kButtonWidth - lettersWidth(art.buttonFont, lines[i])) / 2;
			const std::int64_t x = kButtonAt[b][0] * kTile + left;
			const std::int64_t y = kButtonAt[b][1] * kTile + (chosen ? kChosenLabelTop : kOtherLabelTop) +
								   kLabelLine * static_cast<std::int64_t>(i);
			writeCells(out, art.buttonFont, lines[i], x, y,
					   colors);
		}
	}
	if (view.cursor == PhraseCursor::Word) {
		const std::size_t rows =
			(phraseWords(art, view.group, view.locks).size() + kPhraseListColumns - 1) / kPhraseListColumns;
		if (view.top > 0) {
			drawCellAt(out, art.buttonCells, kUpButton, art.buttonTiles, art.buttonColors, kUpButtonAt[0],
					   kUpButtonAt[1]);
		}
		if (view.top + kPhraseListRows < rows) {
			drawCellAt(out, art.buttonCells, kDownButton, art.buttonTiles, art.buttonColors, kDownButtonAt[0],
					   kDownButtonAt[1]);
		}
	}
	return out;
}

}  // namespace pt::apps
