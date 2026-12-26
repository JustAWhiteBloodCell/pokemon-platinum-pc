#include "apps/phrase_view.h"

#include "apps/phrase_view_parts.h"

namespace pt::apps {

using namespace phrase_parts;

namespace {

render::Picture clear() {
	return {{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * render::kRgbaBytes, 0)};
}

// The window filled, and `text` in it from `x` (centred when x is negative) and `ty` down.
void writeWindow(render::Picture &out, const PhraseArt &art, const std::vector<std::uint16_t> &colors, const Window &w,
				 const formats::Message &text, std::int64_t x, std::int64_t ty, std::uint8_t ink, std::uint8_t shadow) {
	const std::uint16_t fill = colorAt(colors, w.row, w.fill);
	for (std::int64_t y = w.y; y < w.y + w.h; ++y) {
		for (std::int64_t px = w.x; px < w.x + w.w; ++px) {
			putPixel15(out, px, y, fill);
		}
	}
	const std::vector<std::uint16_t> codes = characters(text);
	const std::int64_t left = x >= 0 ? x : (w.w - lettersWidth(art.font, codes)) / 2;
	writeLetters(out, art.font, codes, w.x + left, w.y + ty, colorAt(colors, w.row, ink), colorAt(colors, w.row, shadow));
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

// The phrase's sentence in kPhraseWindow: its letters, and at each slot the slot's fill with the word in it.
void writeSentence(render::Picture &out, const PhraseArt &art, const PhraseView &view,
				   const std::vector<std::uint16_t> &colors) {
	const Window &w = kPhraseWindow;
	const std::uint16_t ink = colorAt(colors, w.row, w.ink), shadow = colorAt(colors, w.row, w.shadow);
	if (view.sentenceKind >= art.sentences.size() || view.sentence >= art.sentences[view.sentenceKind].size()) {
		return;
	}
	std::int64_t x = w.x, y = w.y;
	for (const formats::Token &t : art.sentences[view.sentenceKind][view.sentence].tokens) {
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

// 579's or 580's slots in kPhraseWindow, with no sentence: each a kSlotWidth x kSentenceLine fill at kWordSlotsLeft's
// place for the kind, the word in it as a sentence's.
void writeWordSlots(render::Picture &out, const PhraseArt &art, const PhraseView &view,
					const std::vector<std::uint16_t> &colors) {
	const Window &w = kPhraseWindow;
	const std::uint16_t fill = colorAt(colors, w.row, kSlotFill);
	const auto &lefts = kWordSlotsLeft[static_cast<std::size_t>(view.kind)];
	for (std::size_t slot = 0; slot < lefts.size() && lefts[slot] >= 0; ++slot) {
		const std::int64_t x = lefts[slot];
		for (std::int64_t py = kWordSlotTop; py < kWordSlotTop + kSentenceLine; ++py) {
			for (std::int64_t px = x; px < x + kSlotWidth; ++px) {
				putPixel15(out, px, py, fill);
			}
		}
		if (const formats::Message *word = wordText(art, view.words[slot])) {
			writeLetters(out, art.font, characters(*word), x, kWordSlotTop, colorAt(colors, w.row, w.ink),
						 colorAt(colors, w.row, kSlotShadow));
		}
	}
}

// The slot frame's place: the middle of the slot under the cursor.
std::array<std::int32_t, 2> wordFrameAt(const PhraseView &view) {
	const auto &lefts = kWordSlotsLeft[static_cast<std::size_t>(view.kind)];
	const std::int64_t left = lefts[std::min<std::size_t>(view.slot, lefts.size() - 1)];
	return {static_cast<std::int32_t>(left + kSlotWidth / 2), static_cast<std::int32_t>(kWordSlotTop + kSentenceLine / 2)};
}

// The frame round what the cursor is on: the sentence's slot, 579's or 580's, or a whole sentence without slots.
void drawSlotFrame(render::Picture &out, const PhraseArt &art, const PhraseView &view) {
	if (view.kind != PhraseKind::Sentence) {
		const auto at = wordFrameAt(view);
		drawCellAt(out, art.cells, kSlotFrame, art.spriteTiles, art.spriteColors, at[0], at[1]);
		return;
	}
	const PhrasePlaces places = phrasePlaces(art, view.sentence, view.sentenceKind);
	if (places.count == 0) {
		drawCellAt(out, art.cells, kSentenceFrame, art.spriteTiles, art.spriteColors, kSentenceFrameAt[0],
				   kSentenceFrameAt[1]);
		return;
	}
	const auto &at = places.at[std::min(view.slot, places.count - 1)];
	drawCellAt(out, art.cells, kSlotFrame, art.spriteTiles, art.spriteColors,
			   at[0] + static_cast<std::int32_t>(kSlotWidth / 2), at[1] + static_cast<std::int32_t>(kSentenceLine / 2));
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

render::Picture phraseTop(const PhraseArt &art, const PhraseView &view) {
	const bool sentence = view.kind == PhraseKind::Sentence;
	const std::vector<std::uint16_t> colors = sentence ? phraseColors(art, view.sentenceKind) : art.colors;
	render::Picture out = clear();
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			putPixel15(out, x, y, colors[0]);  // the backdrop colour
		}
	}
	render::Picture frame = clear();
	render::Picture backdrop{{art.backdrop.width, art.backdrop.height},
							 std::vector<std::uint8_t>(
								 std::size_t{art.backdrop.width} * art.backdrop.height * render::kRgbaBytes, 0)};
	render::Picture list{{art.list.width, art.list.height},
						 std::vector<std::uint8_t>(
							 std::size_t{art.list.width} * art.list.height * render::kRgbaBytes, 0)};
	drawLayer(backdrop, art.backdrop, art.backdropTiles, colors);
	for (std::size_t i = 0; i < kPlateWindows.size(); ++i) {
		const Window &w = kPlateWindows[i];
		writeWindow(backdrop, art, colors, w, art.plates[i == 0 ? kConfirm : kCancel], -1, kPlateTextY, w.ink, w.shadow);
	}
	drawLayer(list, art.list, art.listTiles, colors);
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		Window w = kGroupWindow;
		w.x += kGroupColumnStep * static_cast<std::int64_t>(g % kGroupColumns);
		w.y += kGroupRowStep * static_cast<std::int64_t>(g / kGroupColumns);
		const bool open = view.groups[g];
		writeWindow(list, art, colors, w, art.groups[open ? g : kLocked], -1, kGroupTextY, open ? w.ink : kLockedInk,
					open ? w.shadow : kLockedShadow);
	}
	const std::int64_t cancelWidth = lettersWidth(art.font, characters(art.plates[kCancel]));
	const std::int64_t cancelLeft = (kGroupsCancel.w - cancelWidth) / 2 + kGroupsCancelTextRight;
	writeWindow(list, art, colors, kGroupsCancel, art.plates[kCancel], cancelLeft, kGroupsCancelTextY, kGroupsCancel.ink,
				kGroupsCancel.shadow);
	const std::array<bool, kPhraseLetters> letters = phraseLetters(art, view);
	for (std::size_t l = 0; l < kPhraseLetters; ++l) {
		const std::size_t cell = l < kAlphabet ? l : kOthersCell;
		const std::int64_t x = kHalf + kLettersX + kLetterStep * static_cast<std::int64_t>(cell % kLetterColumns);
		const std::int64_t y = kLettersY + kLetterStep * static_cast<std::int64_t>(cell / kLetterColumns);
		const std::uint16_t code = l < kAlphabet ? static_cast<std::uint16_t>(kLetterA + l) : kOthersMark;
		writeLetters(list, art.font, std::array{code}, x, y,
					 colorAt(colors, kGroupWindow.row, letters[l] ? kGroupWindow.ink : kLockedInk),
					 colorAt(colors, kGroupWindow.row, letters[l] ? kGroupWindow.shadow : kLockedShadow));
	}
	const bool choosing = view.cursor == PhraseCursor::Group;
	const bool listing = view.cursor == PhraseCursor::Word;
	backdrop = shifted(backdrop, 0, listing || (choosing && view.blended) ? kBackdropUp : 0);
	list = shifted(list, kListRight - (view.abc ? kHalf : 0), choosing ? kGroupsUp : kListUp);
	if (!choosing) {
		darken(list, kWindowBottom, kDarken);
	}
	inside(list, kWindowRight, kWindowBottom);
	drawLayer(frame, art.frame, art.frameTiles, colors);
	drawBoxFrame(frame, art.box);
	const bool asking = view.cursor == PhraseCursor::Question;
	const PhraseCursor at = asking ? view.asked : view.cursor;  // a question keeps the cursor where it was asked
	const std::size_t line = asking								 ? (view.question == PhraseQuestion::Answer ? kAnswerLine : kQuitLine)
							 : view.incomplete ? kIncompleteLine
											   : kChoose;
	writeWindow(frame, art, colors, kMessageWindow, art.lines[line], 0, kMessageTextY,
				kMessageWindow.ink, kMessageWindow.shadow);
	if (asking) {
		place(frame, yesNoPicture(art.menu, art.font, characters(art.lines[kQuitYes]), characters(art.lines[kQuitNo]),
								  view.quit, kQuitColumns, kQuitWordsX),
			  kQuitAt[0], kQuitAt[1]);
		const std::uint16_t paper = art.menu.windowColors[kQuitCursorPaper];
		const std::uint16_t cell = colorAt(colors, kQuitRow, kQuitCursorPaper);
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
	writeWindow(frame, art, colors, kPhraseWindow, none, 0, 0, kPhraseWindow.ink, kPhraseWindow.shadow);
	if (sentence) {
		writeSentence(frame, art, view, colors);
	} else {
		writeWordSlots(frame, art, view, colors);
	}
	place(out, backdrop);
	// A question asked from a plate keeps its cursor shown, not blinking (menu_phrase.py, 8 times in 60 frames).
	if ((at == PhraseCursor::Confirm || at == PhraseCursor::Cancel) && (asking || blinkShown(view.clock))) {
		const auto &plate = kPlateCursorAt[at == PhraseCursor::Confirm ? 0 : 1];
		drawCellAt(out, art.cells, kPlateCursor, art.spriteTiles, art.spriteColors, plate[0], plate[1]);
	}
	if (listing) {
		const std::vector<std::uint16_t> words = phraseWords(art, view.group, view.locks);
		render::Picture shown = clear();
		const std::uint16_t ink = colorAt(colors, kListRow, kListInk);
		const std::uint16_t shadow = colorAt(colors, kListRow, kListShadow);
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
		drawSlotFrame(out, art, view);
	}
	if (sentence && at == PhraseCursor::Slot && view.arrows >= 0) {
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
