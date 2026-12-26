#pragma once

// Command 782's phrase screen's state and input (docs/design/field-menus.md, The phrase screen): the cursor moves
// over the phrase, CONFIRM and CANCEL, the groups and a group's words; phrase_view.h draws it.

#include <array>
#include <cstdint>
#include <vector>

#include "apps/phrase_view.h"
#include "input/controls.h"

namespace pt::apps {

// The sounds the screen starts (tools/harness/menu_phrase.py): a move or a choice, A on a group not open yet, and a
// mode button.
inline constexpr std::uint16_t kPhraseMoveSound = 0x5DC, kPhraseLockedSound = 0x5F2, kPhraseModeSound = 0x5E4;

// Frames after the A that opens the groups or a group's list in which presses are dropped while it opens.
inline constexpr std::uint16_t kGroupsOpenFrames = 27, kListOpenFrames = 36;

// The frames from a press to the cursor's sprites showing again (PhraseView::clock 0), read from the game's OAM
// frame by frame: as the screen opens, a move on the phrase, plates or groups, a move in a list, the groups opening,
// a list opening, a list closing with its word (A) and back to the groups (B).
inline constexpr std::int32_t kOpenSprites = 18, kMoveSprites = 2, kListMoveSprites = 1, kGroupsSprites = 26,
							  kListSprites = 35, kListCloseSprites = 42, kListBackSprites = 29;
// From A on CONFIRM with some slots empty to the plate's blink starting again, read from the game's pictures at 12
// times in the 160 frames after it (tools/harness/menu_phrase.py).
inline constexpr std::int32_t kIncompleteSprites = 4;
// After a turn of the sentence: 4 in most of the game's turns, up to a frame either way; the arrows step on.
inline constexpr std::int32_t kTurnSprites = 4;

// What the screen chooses from: each group's words (phraseWords) and how many slots the sentence has.
// A group is open while it has a word (`likely`, field-menus.md).
struct PhraseChoices {
	std::array<std::vector<std::uint16_t>, kPhraseGroups> words;
	std::array<bool, kPhraseGroups> open{};
	std::size_t slots = 1;
	// The slots of every sentence, by kind: Left and Right go through the sentences.
	std::array<std::vector<PhrasePlaces>, kPhraseSentenceKinds> sentences;
};
// The slots shown: the sentence's under the view, or `slots` where the choices have no sentences.
[[nodiscard]] std::size_t slotsShown(const PhraseChoices &choices, const PhraseView &view);
// The slots a kind shows: 579's one and 580's two; a sentence's are its own (phraseSlots).
[[nodiscard]] std::size_t kindSlots(PhraseKind kind, std::size_t sentenceSlots);
[[nodiscard]] PhraseChoices phraseChoices(const PhraseArt &art, std::uint16_t sentence, const PhraseLocks &locks,
										  std::size_t sentenceKind = kPhraseKind);

// What locks the words in `game`: section 34's bits, event flag 0x964 for the moves and the species seen
// (field-menus.md, The phrase screen).
[[nodiscard]] PhraseLocks phraseLocksOf(const Game &game);

// How the screen ended: CONFIRM chose the phrase, or the player left it as it was.
enum class PhraseEnd : std::uint8_t { Open, Confirmed, Quit };

struct PhraseScreen {
	PhraseView view{.clock = -kOpenSprites, .arrows = -kOpenSprites};
	std::uint16_t opening = 0;  // frames left in which presses are dropped
	PhraseEnd end = PhraseEnd::Open;
	std::vector<std::uint16_t> sounds;  // started on this frame
	bool operator==(const PhraseScreen &) const = default;
};

// The screen as it opens on a saved phrase (its kind, sentence and words); 579's and 580's slots start empty.
[[nodiscard]] PhraseScreen openPhrase(PhraseKind kind, std::size_t sentenceKind,
									  const std::array<std::uint16_t, 4> &phrase, const PhraseChoices &choices,
									  const PhraseLocks &locks);

// The phrase under the view as CONFIRM saves it: its kind, sentence and words, none for a word the sentence has no
// slot for (field-menus.md, The phrase screen).
[[nodiscard]] std::array<std::uint16_t, 4> phraseOf(const PhraseChoices &choices, const PhraseView &view);

// The mouse over the top screen, as presses (docs/design/controls.md, The PC interface): moving over a plate, a group,
// a word or YES and NO puts the cursor there, and a click there also presses Confirm; a click on a word's slot opens
// the groups, and one on a list's arrow moves the list a row.
[[nodiscard]] input::Actions pointedPhrase(PhraseScreen &screen, const PhraseChoices &choices, input::Actions pressed,
										   const input::Pointer &pointer);

// One DS frame with the keys newly pressed on it.
void stepPhrase(PhraseScreen &screen, input::Actions pressed, const PhraseChoices &choices);

}  // namespace pt::apps
