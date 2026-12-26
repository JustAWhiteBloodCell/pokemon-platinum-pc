#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "apps/phrase_view.h"
#include "script/phrase_words.h"

// What phrase_view.cpp (reading the art) and phrase_view_draw.cpp (drawing the screens) share: graphic/pmsi.narc's
// members and the screens' places (field-menus.md, The phrase screen).
namespace pt::apps::phrase_parts {

using rom::Error;

using rom::Result;

// graphic/pmsi.narc's members (field-menus.md, The phrase screen).
inline constexpr const char *kArchive = "graphic/pmsi.narc";

inline constexpr std::size_t kFrameScreen = 0, kFrameTiles = 1, kListScreen = 2, kListTiles = 3, kBackdropScreen = 4,
					  kBackdropTiles = 5, kColors = 6, kModeScreen = 11, kChosenButton = 15, kOtherButton = 16,
					  kModeTiles = 20, kModeColors = 21, kCells = 7, kSpriteTiles = 9, kSpriteColors = 10,
					  kButtonCells = 22, kButtonTiles = 24, kButtonColors = 25;

// The bottom screen's scroll buttons while a list is shown: cells 0 (up) and 2 (down), centred at these points, each
// shown while rows lie past the list's top or bottom.
inline constexpr std::size_t kUpButton = 0, kDownButton = 2;

inline constexpr std::array<std::int32_t, 2> kUpButtonAt{192, 56}, kDownButtonAt{192, 136};

// The arrows at the phrase's sides while the cursor is on a slot: cells 9 (pointing left) and 8, centred at these
// points (read from the game's OAM).
inline constexpr std::size_t kLeftArrow = 9, kRightArrow = 8;

inline constexpr std::array<std::array<std::int32_t, 2>, 2> kArrowAt{{{6, 24}, {250, 24}}};

// member 8's animations: the cursor in use shows kBlinkFrames and hides as many; the arrows step a pixel outward
// every kArrowStepFrames, kArrowSteps steps and back.
inline constexpr std::int32_t kBlinkFrames = 16, kArrowStepFrames = 4, kArrowSteps = 5;

// A list's arrows step with the screen's own clock, whenever the list opened or its cursor moved: their first step
// on frames 9 short of a multiple of 20 after the screen opens (read from the game's OAM in two lists opened 30
// frames apart).
inline constexpr std::int32_t kListArrowsPhase = 9;

// The cursor on a plate: cell 2 centred on CONFIRM or CANCEL, under the layers of priority below 3.
inline constexpr std::size_t kPlateCursor = 2;

inline constexpr std::array<std::array<std::int32_t, 2>, 2> kPlateCursorAt{{{64, 56}, {192, 56}}};

// A group's list (BG2, priority 2): the words in two columns at x 32 and 144, rows 24 apart from y 48, in palette
// row 12's colours 1 and 2, the layer blended over the ones below at 15 and 1 sixteenths (BLDCNT 0x3F44, BLDALPHA
// 0x010F) inside window 0. BG3 stands 40 up so its plates hide under the phrase (40 and 44 draw the same).
inline constexpr std::int64_t kListX = 32, kListColumnStep = 112, kListY = 48, kListRowStep = 24, kListTextY = 0;

inline constexpr std::size_t kListRow = 12;

inline constexpr std::uint8_t kListInk = 1, kListShadow = 2;

inline constexpr unsigned kListAlpha = 15, kUnderAlpha = 1;

inline constexpr std::int64_t kBackdropUp = 40;

// Its sprites at priority 2: cell 5 frames the chosen word, centred at kWordCursorAt for the first shown row's left
// word; cells 6 and 7 point down and up while rows lie past the list's bottom or top, at these points before their
// steps.
inline constexpr std::size_t kWordCursor = 5, kDownArrow = 6, kUpArrow = 7;

inline constexpr std::array<std::int32_t, 2> kWordCursorAt{72, 56}, kDownArrowAt{240, 144}, kUpArrowAt{240, 64};

// Each group's list (field-menus.md, The phrase screen): ARM9's table of 12 rows of 12 bytes, a row's u32 at + 4 the
// list's RAM address and its u32 at + 8 the count of entries. An entry is a word id, or kRun followed by a count n
// and n ids, the first of which is listed.
inline constexpr rom::CodeTable kGroupLists{std::nullopt, 0xF7864};

inline constexpr std::uint32_t kArm9Base = 0x02000000, kListRowBytes = 12, kListAt = 4, kListCount = 8;

inline constexpr std::uint16_t kRun = 0xFFFE;

inline constexpr std::uint32_t kEntryBytes = 2;

inline constexpr std::size_t kMaxListBytes = 0x1000;  // the longest list's bytes, folded runs included, is far below this
// What locks a group's words: groups 0 and 1 hold species (seen), 2 and 3 moves (all or none), 7 the greetings
// (bank 441's first six ids, a bit each) and 10 the trendy words (bank 444's 32, a bit each).
inline constexpr std::size_t kSpeciesGroups = 2, kMoveGroups = 4, kGreetingsGroup = 7, kTrendyGroup = 10;

inline constexpr std::size_t kGreetingsBank = 6, kTrendyBank = 9, kGreetings = 6;

// Choosing a group: cell 1 frames the slot over everything, and cell 3 frames the group under the phrase's layer,
// centred at kGroupCursorAt, a column and a row of the grid apart.
inline constexpr std::size_t kSlotFrame = 1, kGroupCursor = 3, kGroupsCancelCursor = 11;

inline constexpr std::array<std::int32_t, 2> kGroupsCancelCursorAt{132, 150};  // cell 11 over the groups' CANCEL row
inline constexpr std::array<std::int32_t, 2> kGroupCursorAt{48, 54};

// The cursor on a sentence without slots: cell 10 round the phrase's window.
inline constexpr std::size_t kSentenceFrame = 10;

inline constexpr std::array<std::int32_t, 2> kSentenceFrameAt{128, 24};

// The message banks: the groups' names, the plates' words and the screen's lines.
inline constexpr std::uint16_t kGroupBank = 436, kLineBank = 437, kPlateBank = 438;
// The sentences' banks, by the phrase's kind (field-menus.md, The phrase screen).
inline constexpr std::array<std::uint16_t, kPhraseSentenceKinds> kSentenceBanks{448, 450, 446, 447, 449};

using script::kWordBanks;

using script::kWordCounts;

using script::kWordIdBits;

// The sentence's slot command (its parameter the slot) and the sentence's colours: palette row 0 is
// the row kFirstKindRow past the phrase's kind.
inline constexpr std::uint16_t kSlotCommand = 0x11C;

inline constexpr std::size_t kFirstKindRow = 1;

inline constexpr std::size_t kLocked = 12, kChoose = 0, kConfirm = 0, kCancel = 1, kLastLine = 12;

// The quit question: bank 437's entry 8 in the message box, and its YES and NO (entries 9 and 10) in a window 8 tiles
// wide and 4 high with its frame's top left at (176, 112).
inline constexpr std::size_t kQuitLine = 8, kQuitYes = 9, kQuitNo = 10;

inline constexpr std::size_t kAnswerLine = 6;  // the answer question's line (A on CONFIRM), in the same window
// The line A on CONFIRM shows in place of kChoose with some slots filled and some not (PhraseView::incomplete).
inline constexpr std::size_t kIncompleteLine = 7;
inline constexpr std::uint32_t kQuitColumns = 8;

inline constexpr std::array<std::int64_t, 2> kQuitAt{176, 112};

// Its letters and their shadow are this screen's palette row 11's colours 1 and 2.
inline constexpr std::size_t kQuitRow = 11;

inline constexpr std::uint8_t kQuitInk = 1, kQuitShadow = 2;

inline constexpr std::int64_t kQuitWordsX = 14;  // the words from the window's left, 6 further in than the field's
// The cursor's cell, 6 x 12 from (8, 9) of the picture on the cursor's row, 16 down for NO, is row 11's colour 15
// where the window's paper shows.
inline constexpr std::int64_t kQuitCursorX = 8, kQuitCursorY = 9, kQuitCursorW = 6, kQuitCursorH = 12, kQuitRowStep = 16;

inline constexpr std::uint8_t kQuitCursorPaper = 15;

inline constexpr std::uint32_t kWidth = 256, kHeight = 192;

inline constexpr std::int64_t kTile = kTileSize;

// The bottom screen's buttons, in tiles, their palette rows and their labels (bank 437) in pl_font's member 2, two
// lines centred in the button from the label's top down, a line kLabelLine apart, glyph values 1, 2 and 3 in the
// row's colours 1, 2 and 3. The chosen button's label stands a pixel higher.
inline constexpr std::array<std::array<std::int64_t, 2>, 2> kButtonAt{{{3, 3}, {3, 14}}};

inline constexpr std::size_t kChosenRow = 1, kOtherRow = 0;

inline constexpr std::array<std::size_t, 2> kButtonLabel{11, 12};

inline constexpr std::int64_t kChosenLabelTop = 13, kOtherLabelTop = 14;

inline constexpr std::int64_t kButtonWidth = 88, kLabelLine = 16;

inline constexpr std::size_t kButtonFont = 2;

inline constexpr std::uint8_t kLetter = 1, kLetterShadow = 2, kLetterBack = 3;

// A window of text: its place and size in pixels, its palette row and the colours in it.
struct Window {
	std::int64_t x, y, w, h;
	std::size_t row;
	std::uint8_t fill, ink, shadow;
};

// The groups' windows: 3 columns 80 pixels apart, 4 rows 24 apart, on the list's layer.
// BG1 stands 4 pixels right of and 2 above its screen's place (read off the game's screen).
// Choosing a group it stands 26 up, not darkened, so the groups' CANCEL row (tile rows 21 and 22) shows.
inline constexpr std::int64_t kListRight = 4, kListUp = 2, kGroupsUp = 26;

// ABC MODE shows the layer's right half, its letters' page: A to Z and the other words' mark in 10 columns 16 pixels
// apart and rows 16 apart from (kLettersX, kLettersY) of that half, a letter no word begins with in the locked ink.
inline constexpr std::int64_t kHalf = 256, kLettersX = 47, kLettersY = 92, kLetterStep = 16, kLetterColumns = 10;

inline constexpr Window kGroupsCancel{8, 168, 232, 16, 11, 15, 1, 2};

// Its text stands 4 pixels right of the window's centre.
inline constexpr std::int64_t kGroupsCancelTextY = 0, kGroupsCancelTextRight = 4;

inline constexpr Window kGroupWindow{8, 72, 72, 16, 11, 15, 1, 2};

inline constexpr std::int64_t kGroupColumnStep = 80, kGroupRowStep = 24, kGroupColumns = 3;

// A locked group's ??? (field-menus.md, The phrase screen).
inline constexpr std::uint8_t kLockedInk = 3, kLockedShadow = 4;

inline constexpr std::array<Window, 2> kPlateWindows{{{24, 48, 80, 16, 13, 14, 1, 2}, {152, 48, 80, 16, 13, 14, 1, 2}}};

inline constexpr Window kMessageWindow{16, 168, 216, 16, 11, 9, 1, 2};

// The message's frame, the field's tiles (play.md, Talking) around kMessageWindow: tile rows 20 to 23, the window's
// columns 2 to 28 with two frame columns at each side and one more at the right.
inline constexpr std::int64_t kBoxTop = 20, kBoxBottom = 23, kBoxLeft = 2, kBoxRight = 29;

inline constexpr std::size_t kTopBand = 0, kMiddleBand = 6, kBottomBand = 12, kBandMiddle = 2, kBandRight = 3;

inline constexpr Window kPhraseWindow{24, 8, 216, 32, 0, 13, 1, 2};

// A word's slot in the sentence: kSlotGap clear at each side, its width and fill; the sentence's lines are 16 apart.
inline constexpr std::int64_t kSlotWidth = 96, kSlotGap = 2, kSentenceLine = 16;
// 579's and 580's slots, with no sentence (tools/harness/menu_phrase.py): from y 16, one at x 80, or two at 24 and 136;
// -1 for none. Palette row 0 is then the file's own, so the window is green where 782's is the kind row's cyan.
inline constexpr std::int64_t kWordSlotTop = 16;
inline constexpr std::array<std::array<std::int64_t, 2>, 2> kWordSlotsLeft{{{80, -1}, {24, 136}}};

inline constexpr std::uint8_t kSlotFill = 14, kSlotShadow = 6;

// The text's top in its window.
inline constexpr std::int64_t kGroupTextY = 0, kPlateTextY = 0, kMessageTextY = 0;

// BG1, the list, shows only inside window 0, x 0 to 254 and y 0 to 159 (WIN0H 0xFF, WIN0V 0xA0, WINOUT 0x3D), and is
// darkened there by 10 sixteenths (BLDCNT 0xC2, BLDY 10) while the phrase has the cursor.
inline constexpr std::int64_t kWindowRight = 255, kWindowBottom = 160;

inline constexpr unsigned kDarken = 10, kSixteenths = 16;

inline std::uint16_t colorAt(const std::vector<std::uint16_t> &colors, std::size_t row, std::uint8_t index) {
	const std::size_t at = row * kRowColors + index;
	return at < colors.size() ? colors[at] : 0;
}

// A word's text, or nothing for an id no bank holds.
inline const formats::Message *wordText(const PhraseArt &art, std::uint16_t id) {
	std::uint16_t n = id & kWordIdBits;
	for (std::size_t b = 0; b < kWordCounts.size() && b < art.words.size(); ++b) {
		if (n < kWordCounts[b]) {
			return n < art.words[b].size() ? &art.words[b][n] : nullptr;
		}
		n = static_cast<std::uint16_t>(n - kWordCounts[b]);
	}
	return nullptr;
}

}  // namespace pt::apps::phrase_parts
