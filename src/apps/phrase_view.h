#pragma once

// Command 782's phrase screen's drawing (docs/design/field-menus.md, The phrase screen): a phrase of two words to
// edit, with CONFIRM and CANCEL and the words' groups on the top screen, and the list's modes on the bottom one.
// phrase_screen.h moves its cursor.

#include <array>
#include <cstdint>
#include <vector>

#include "apps/menu_draw.h"
#include "apps/menu_window.h"
#include "apps/play.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::apps {

// The word groups as bank 436 names them, in the grid's order, left to right and down.
inline constexpr std::size_t kPhraseGroups = 12;
// The kinds of sentence: 0 to 2 the interview's (165), 4 command 782's.
inline constexpr std::size_t kPhraseSentenceKinds = 5;
inline constexpr std::size_t kPhraseWords = 2;  // the most slots a sentence has

// graphic/pmsi.narc's layers: on the top screen the frame (BG0), the list (BG1, 512 x 256) and the backdrop (BG3) in
// one palette; on the bottom screen one layer, the mode buttons copied into it, and its own palette. The text: the
// groups' names (bank 436), CONFIRM and CANCEL (438) and the screen's lines (437), in pl_font's members 0 and 2 (the
// buttons'). The message box's frame is the field's (readMessageArt).
struct PhraseArt {
	formats::g2d::Screen frame, list, backdrop, modes;
	formats::g2d::Tiles frameTiles, listTiles, backdropTiles, modeTiles;
	std::array<formats::g2d::Screen, 2> buttons;  // a mode button chosen and not
	// The top screen's colours as the file has them, as 579's and 580's words show them; a sentence's have the row of
	// its kind in row 0 (phraseColors).
	std::vector<std::uint16_t> colors, modeColors;
	formats::Font font, buttonFont;
	MessageArt box;  // the message's frame, the field's in style 0
	formats::g2d::Cells cells;  // the top screen's sprites: members 7 (cells), 9 (tiles) and 10 (colours)
	formats::g2d::Tiles spriteTiles;
	formats::g2d::Palettes spriteColors;
	MenuArt menu;  // the quit question's YES/NO window (readMenuArt)
	formats::g2d::Cells buttonCells;  // the bottom screen's: members 22 (cells), 24 (tiles) and 25 (colours)
	formats::g2d::Tiles buttonTiles;
	formats::g2d::Palettes buttonColors;
	std::vector<formats::Message> groups, plates, lines;
	std::array<std::vector<formats::Message>, kPhraseSentenceKinds> sentences;  // by the phrase's kind
	std::vector<std::vector<formats::Message>> words;  // the eleven word banks, in the ids' order
	std::array<std::vector<std::uint16_t>, kPhraseGroups> lists;  // each group's words in their order (ARM9's lists)
};
[[nodiscard]] rom::Result<PhraseArt> readPhraseArt(const fs::Tree &tree);

// The list's columns and the rows it shows at once.
// ABC MODE's letters: A to Z, then one for the words that begin with anything else.
inline constexpr std::size_t kAlphabet = 26, kPhraseLetters = kAlphabet + 1;
inline constexpr std::uint16_t kLetterA = 0x12B;  // the font's A; B to Z follow it
inline constexpr std::uint16_t kOthersMark = 0x1AB;  // the font's !, the other words' mark
inline constexpr std::size_t kOthersCell = 29;      // its place in the letters' 10-column grid
inline constexpr std::size_t kPhraseListColumns = 2, kPhraseListRows = 5;

// A group's words as its list shows them, in the order of their letters' codes (field-menus.md, The phrase screen):
// for STATUS the types' and abilities' names but the abilities' first and last entries. Empty for the groups not traced
// yet.
// What locks words (field-menus.md, The phrase screen): save section 34's u32 at + 0, bit n the greeting bank 441's
// entry n (n 0 to 5; a new game sets its own language's, entry 1 in this one), and its u32 at + 4, bit n the trendy
// word n; whether the moves are open (event flag 0x964); and which species are seen, by species.
inline constexpr std::uint32_t kOwnGreeting = 1U << 1;
inline constexpr std::size_t kPhraseTrendyWords = 32;
struct PhraseLocks {
	std::uint32_t greetings = kOwnGreeting, trendy = 0;
	bool moves = false;
	std::vector<bool> seen{};
	bool operator==(const PhraseLocks &) const = default;
};
// A group's words, in its list's order, those `locks` keeps out left out; a group with none is not open.
[[nodiscard]] std::vector<std::uint16_t> phraseWords(const PhraseArt &art, std::size_t group,
													 const PhraseLocks &locks);
// How many word slots a sentence of a kind has (its slot commands); 0 for a sentence its bank does not hold.
[[nodiscard]] std::size_t phraseSlots(const PhraseArt &art, std::uint16_t sentence,
									  std::size_t sentenceKind = kPhraseKind);
// Where a sentence's slots are on the top screen: the top left of each one's fill, by the word it holds.
struct PhrasePlaces {
	std::size_t count = 0;
	std::array<std::array<std::int32_t, 2>, kPhraseWords> at{};
	bool operator==(const PhrasePlaces &) const = default;
};
[[nodiscard]] PhrasePlaces phrasePlaces(const PhraseArt &art, std::uint16_t sentence, std::size_t sentenceKind);
// The top screen's colours for a sentence of a kind.
[[nodiscard]] std::vector<std::uint16_t> phraseColors(const PhraseArt &art, std::size_t sentenceKind);

// What the screen asks for (the app's kind byte): one word (579), two words (580) or a sentence's words (782).
enum class PhraseKind : std::uint8_t { OneWord, TwoWords, Sentence };

// A word's id names one of eleven banks by range (field-menus.md, The phrase screen); kNoWord is an empty slot.
inline constexpr std::uint16_t kNoWord = 0xFFFF;

// What the screen shows as it opens: the phrase's sentence (in its kind's bank) and words, and which
// groups the player may pick from (the rest show as ???).
// Where the cursor stands: while the phrase is chosen, on a word's slot or on CONFIRM or CANCEL; or, a slot chosen,
// on one of the groups (PhraseView::group, kPhraseGroups for the groups' CANCEL); or, a group chosen, on one of its
// words (PhraseView::word, in phraseWords' order, the list's first shown row PhraseView::top).
// Question: a YES or NO question over the phrase (PhraseView::question, its cursor PhraseView::quit), asked from the
// slot or a button (PhraseView::asked).
enum class PhraseCursor : std::uint8_t { Slot, Confirm, Cancel, Group, Word, Question };
// The questions: whether to quit (B, or A on CANCEL), or whether the phrase is the answer (A on CONFIRM).
enum class PhraseQuestion : std::uint8_t { Quit, Answer };

struct PhraseView {
	PhraseCursor cursor = PhraseCursor::Slot;
	std::size_t group = 0, word = 0, top = 0;
	// Frames since the cursor's place was shown or moved, negative while its part opens and its sprites are hidden:
	// the cursor blinks by it and the arrows step by `arrows` (field-menus.md, The phrase screen).
	std::int32_t clock = 0, arrows = 0;
	std::int32_t frames = 0;  // frames since the screen opened
	bool blended = false;   // the groups seen again after a list: blended over the layers below
	bool abc = false;       // ABC MODE: the letters' page in place of the groups
	std::uint8_t quit = 1;  // the question's cursor: 0 YES, 1 NO
	PhraseQuestion question = PhraseQuestion::Quit;
	PhraseCursor asked = PhraseCursor::Slot;  // where the question was asked from, and NO goes back to
	bool incomplete = false;  // A on CONFIRM with some slots empty: the message asks for the words until a press
	PhraseKind kind = PhraseKind::Sentence;
	std::size_t slot = 0;  // the slot the words are chosen for
	std::uint16_t sentence = 0;
	std::uint16_t sentenceKind = kPhraseKind;
	std::array<std::uint16_t, kPhraseWords> words{kNoWord, kNoWord};
	std::array<bool, kPhraseGroups> groups{};
	PhraseLocks locks{};  // what the lists leave out
	bool operator==(const PhraseView &) const = default;
};
// Which of ABC MODE's letters begin a word of the open groups, and the letter a word's first character falls under.
[[nodiscard]] std::array<bool, kPhraseLetters> phraseLetters(const PhraseArt &art, const PhraseView &view);
[[nodiscard]] std::size_t phraseLetter(std::uint16_t code);
// A word's text by its id, or none for an id past the banks.
[[nodiscard]] const formats::Message *phraseWordText(const PhraseArt &art, std::uint16_t id);

// The top and bottom screens in the view's state; the bottom one shows the list's scroll buttons while a list is
// shown.
[[nodiscard]] render::Picture phraseTop(const PhraseArt &art, const PhraseView &view);
[[nodiscard]] render::Picture phraseBottom(const PhraseArt &art, const PhraseView &view);

}  // namespace pt::apps
