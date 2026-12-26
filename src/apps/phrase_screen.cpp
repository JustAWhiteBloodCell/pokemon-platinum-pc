#include "apps/phrase_screen.h"

#include <algorithm>
#include <optional>

#include "apps/phrase_view_parts.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

using input::Action;

// The groups' grid: 3 columns, 4 rows, and a fifth row holding only the groups' CANCEL.
constexpr std::size_t kGroupColumns = 3, kGroupRows = 4, kGroupsCancel = kPhraseGroups;
constexpr std::uint8_t kQuitYes = 0, kQuitNo = 1;

bool pressed(input::Actions keys, Action action) { return input::has(keys, action); }

// The cursor at its new place, its sprites shown again `lag` frames on.
void moveTo(PhraseScreen &screen, PhraseCursor cursor, std::int32_t lag = kMoveSprites) {
	screen.view.cursor = cursor;
	screen.view.incomplete = false;
	screen.view.clock = -lag;
	screen.view.arrows = -lag;
	if (cursor != PhraseCursor::Group) {
		screen.view.blended = false;
	}
	screen.sounds.push_back(kPhraseMoveSound);
}

// The cursor on another slot or sentence: its frame shown again `lag` frames on, the arrows stepping on.
void moveSlot(PhraseScreen &screen, std::int32_t lag = kMoveSprites) {
	const std::int32_t arrows = screen.view.arrows;
	moveTo(screen, PhraseCursor::Slot, lag);
	screen.view.arrows = arrows;
}

// Asks `question` from where the cursor is, its cursor on `answer`.
void ask(PhraseScreen &screen, PhraseQuestion question, std::uint8_t answer) {
	screen.view.asked = screen.view.cursor;
	screen.view.cursor = PhraseCursor::Question;
	screen.view.question = question;
	screen.view.quit = answer;
	screen.sounds.push_back(kPhraseMoveSound);
}

// The next sentence, or the one before: through a kind's, then into the next kind, round all five. The words stay in
// their slots, and the cursor goes to the first (tools/harness/menu_phrase.py, turn-*).
void turnSentence(PhraseScreen &screen, const PhraseChoices &choices, bool next) {
	PhraseView &view = screen.view;
	const auto &kinds = choices.sentences;
	if (view.sentenceKind >= kinds.size() || std::ranges::any_of(kinds, [](const auto &k) { return k.empty(); })) {
		return;
	}
	const auto count = static_cast<std::uint16_t>(kinds.size());
	if (next && view.sentence + 1U < kinds[view.sentenceKind].size()) {
		++view.sentence;
	} else if (next) {
		view.sentenceKind = static_cast<std::uint16_t>((view.sentenceKind + 1) % count);
		view.sentence = 0;
	} else if (view.sentence > 0) {
		--view.sentence;
	} else {
		view.sentenceKind = static_cast<std::uint16_t>((view.sentenceKind + count - 1) % count);
		view.sentence = static_cast<std::uint16_t>(kinds[view.sentenceKind].size() - 1);
	}
	view.slot = 0;
	moveSlot(screen, kTurnSprites);
}

// On the phrase: Down to CONFIRM, A to the groups, B asks whether to quit with the cursor on NO; the question and
// its window show at once and the arrows go on stepping. `menu` switches between GROUP MODE and ABC MODE, as the
// bottom screen's buttons do. With 580's two words, Left and Right move between the slots
// (tools/harness/menu_phrase.py); on a sentence Up and Down do, Left and Right turn the sentence, and A on one without
// slots goes to CONFIRM.
void onSlot(PhraseScreen &screen, input::Actions keys, const PhraseChoices &choices) {
	std::size_t &slot = screen.view.slot;
	const bool sentence = screen.view.kind == PhraseKind::Sentence;
	const std::size_t slots = slotsShown(choices, screen.view);
	const Action onward = sentence ? Action::Down : Action::Right, back = sentence ? Action::Up : Action::Left;
	if (pressed(keys, onward) && slot + 1 < slots) {
		++slot;
		moveSlot(screen);
	} else if (pressed(keys, back) && slot > 0) {
		--slot;
		moveSlot(screen);
	} else if (sentence && (pressed(keys, Action::Right) || pressed(keys, Action::Left))) {
		turnSentence(screen, choices, pressed(keys, Action::Right));
	} else if (pressed(keys, Action::Menu)) {
		screen.view.abc = !screen.view.abc;
		screen.sounds.push_back(kPhraseModeSound);
	} else if (pressed(keys, Action::Confirm) && slots == 0) {
		moveTo(screen, PhraseCursor::Confirm);
	} else if (pressed(keys, Action::Confirm)) {
		screen.view.group = 0;
		screen.opening = kGroupsOpenFrames;
		moveTo(screen, PhraseCursor::Group, kGroupsSprites);
	} else if (pressed(keys, Action::Down)) {
		moveTo(screen, PhraseCursor::Confirm);
	} else if (pressed(keys, Action::Cancel)) {
		ask(screen, PhraseQuestion::Quit, kQuitNo);
	}
}

// A question: Up and Down between YES and NO; A on YES quits, leaving the phrase as it was, or ends with the phrase;
// A on NO and B go back to where it was asked, its cursor's blink started again (B on the answer question: `guess`).
void onQuestion(PhraseScreen &screen, input::Actions keys, const PhraseChoices &) {
	std::uint8_t &q = screen.view.quit;
	if (pressed(keys, Action::Confirm) && q == kQuitYes) {
		screen.end = screen.view.question == PhraseQuestion::Answer ? PhraseEnd::Confirmed : PhraseEnd::Quit;
		screen.sounds.push_back(kPhraseMoveSound);
	} else if (pressed(keys, Action::Confirm) || pressed(keys, Action::Cancel)) {
		screen.view.cursor = screen.view.asked;
		screen.view.clock = 0;
		screen.sounds.push_back(kPhraseMoveSound);
	} else if ((pressed(keys, Action::Up) && q == kQuitNo) || (pressed(keys, Action::Down) && q == kQuitYes)) {
		q = q == kQuitYes ? kQuitNo : kQuitYes;
		screen.sounds.push_back(kPhraseMoveSound);
	}
}

// On CONFIRM or CANCEL: Up to the phrase, Left and Right between them, either way round; A on CANCEL and B ask
// whether to quit, on NO. A on CONFIRM asks whether the phrase is the answer, on YES, with every slot filled; with none
// it asks whether to quit, and with some it says so in the message box, the cursor's blink started again, until any
// of A, B and the arrows takes that message away and does nothing else (tools/harness/menu_phrase.py, for 579 and
// 580; `guess` for 782's sentence).
void onPlate(PhraseScreen &screen, input::Actions keys, const PhraseChoices &choices) {
	const bool onConfirm = screen.view.cursor == PhraseCursor::Confirm;
	const auto &words = screen.view.words;
	const std::size_t slots = std::min(slotsShown(choices, screen.view), words.size());
	const auto empty = static_cast<std::size_t>(
		std::count(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(slots), kNoWord));
	constexpr std::array kTakesMessage{Action::Confirm, Action::Cancel, Action::Up,
									   Action::Down,	Action::Left,	Action::Right};
	if (screen.view.incomplete) {
		screen.view.incomplete = std::ranges::none_of(kTakesMessage, [&](Action a) { return pressed(keys, a); });
	} else if (pressed(keys, Action::Confirm) && onConfirm && empty > 0 && empty < slots) {
		screen.view.incomplete = true;
		screen.view.clock = -kIncompleteSprites;
		screen.sounds.push_back(kPhraseMoveSound);
	} else if (pressed(keys, Action::Confirm) && onConfirm && empty == 0) {
		ask(screen, PhraseQuestion::Answer, kQuitYes);
	} else if (pressed(keys, Action::Confirm) || pressed(keys, Action::Cancel)) {
		ask(screen, PhraseQuestion::Quit, kQuitNo);
	} else if (pressed(keys, Action::Up)) {
		moveTo(screen, PhraseCursor::Slot);
	} else if (pressed(keys, Action::Right) || pressed(keys, Action::Left)) {
		moveTo(screen, onConfirm ? PhraseCursor::Cancel : PhraseCursor::Confirm);
	}
}

// On the groups: the arrows over the grid and its CANCEL row; A on a group open lists its words, on one not open
// plays kPhraseLockedSound; A on CANCEL and B go back to the phrase.
void onGroup(PhraseScreen &screen, input::Actions keys, const PhraseChoices &) {
	std::size_t &g = screen.view.group;
	const std::size_t row = g == kGroupsCancel ? kGroupRows : g / kGroupColumns;
	const std::size_t column = g == kGroupsCancel ? 1 : g % kGroupColumns;
	std::size_t to = g;
	if (pressed(keys, Action::Confirm)) {
		if (g == kGroupsCancel) {
			moveTo(screen, PhraseCursor::Slot);
		} else if (screen.view.groups[g]) {
			screen.view.word = 0;
			screen.view.top = 0;
			screen.opening = kListOpenFrames;
			moveTo(screen, PhraseCursor::Word, kListSprites);
		} else {
			screen.sounds.push_back(kPhraseLockedSound);
		}
		return;
	}
	if (pressed(keys, Action::Cancel)) {
		moveTo(screen, PhraseCursor::Slot);
		return;
	}
	if (pressed(keys, Action::Up) && row > 0) {
		to = (row - 1) * kGroupColumns + column;
	} else if (pressed(keys, Action::Down) && row + 1 < kGroupRows) {
		to = (row + 1) * kGroupColumns + column;
	} else if (pressed(keys, Action::Down) && row + 1 == kGroupRows) {
		to = kGroupsCancel;
	} else if (pressed(keys, Action::Left) && row < kGroupRows && column > 0) {
		to = g - 1;
	} else if (pressed(keys, Action::Right) && row < kGroupRows && column + 1 < kGroupColumns) {
		to = g + 1;
	}
	if (to != g) {
		g = to;
		moveTo(screen, PhraseCursor::Group);
	}
}

// On a group's words: the arrows over the two columns, the list moving a row when the cursor passes its shown rows;
// A puts the word in the slot and goes back to the phrase, B goes back to the groups.
void onWord(PhraseScreen &screen, input::Actions keys, const PhraseChoices &choices) {
	PhraseView &v = screen.view;
	const std::vector<std::uint16_t> &words = choices.words[v.group];
	if (pressed(keys, Action::Confirm)) {
		if (v.word < words.size() && v.slot < v.words.size()) {
			v.words[v.slot] = words[v.word];
		}
		moveTo(screen, PhraseCursor::Slot, kListCloseSprites);
		return;
	}
	if (pressed(keys, Action::Cancel)) {
		moveTo(screen, PhraseCursor::Group, kListBackSprites);
		screen.view.blended = true;
		return;
	}
	std::size_t to = v.word;
	if (pressed(keys, Action::Up) && v.word >= kPhraseListColumns) {
		to = v.word - kPhraseListColumns;
	} else if (pressed(keys, Action::Down) && v.word + kPhraseListColumns < words.size()) {
		to = v.word + kPhraseListColumns;
	} else if (pressed(keys, Action::Left) && v.word % kPhraseListColumns > 0) {
		to = v.word - 1;
	} else if (pressed(keys, Action::Right) && v.word % kPhraseListColumns + 1 < kPhraseListColumns &&
			   v.word + 1 < words.size()) {
		to = v.word + 1;
	}
	if (to == v.word) {
		return;
	}
	v.word = to;
	const std::size_t row = to / kPhraseListColumns;
	if (row < v.top) {
		v.top = row;
	} else if (row >= v.top + kPhraseListRows) {
		v.top = row + 1 - kPhraseListRows;
	}
	moveTo(screen, PhraseCursor::Word, kListMoveSprites);
}

using Handler = void (*)(PhraseScreen &, input::Actions, const PhraseChoices &);
// One handler per place the cursor stands, in PhraseCursor's order.
constexpr std::array<Handler, 6> kHandlers{onSlot, onPlate, onPlate, onGroup, onWord, onQuestion};

// The mouse over each part of the screen.
using pointing::Spot;
namespace parts = phrase_parts;

constexpr int px(std::int64_t v) { return static_cast<int>(v); }
constexpr Spot spotOf(const parts::Window &w) { return {px(w.x), px(w.y), px(w.w), px(w.h)}; }

// Puts the cursor at `cursor` with its sprites shown at once.
void aim(PhraseView &view, PhraseCursor cursor) {
	view.cursor = cursor;
	view.clock = view.arrows = 0;
}

// The slot under the pointer: a sentence's own, and for one with fewer than two anywhere on the phrase's window; 579's
// and 580's are their fills.
std::optional<std::size_t> slotAt(const PhraseView &view, const PhraseChoices &choices, const input::Pointer &pointer) {
	if (view.kind == PhraseKind::Sentence && slotsShown(choices, view) < kPhraseWords) {
		constexpr std::array kPhrase{spotOf(parts::kPhraseWindow)};
		return pointing::spotAt(kPhrase, pointer);
	}
	if (view.kind == PhraseKind::Sentence && !choices.sentences[0].empty()) {
		std::array<Spot, kPhraseWords> slots{};
		const PhrasePlaces &places = choices.sentences[view.sentenceKind][view.sentence];
		for (std::size_t n = 0; n < slots.size(); ++n) {
			slots[n] = {places.at[n][0], places.at[n][1], px(parts::kSlotWidth), px(parts::kSentenceLine)};
		}
		return pointing::spotAt(slots, pointer);
	}
	if (view.kind == PhraseKind::Sentence) {
		return std::nullopt;
	}
	const auto &lefts = parts::kWordSlotsLeft[static_cast<std::size_t>(view.kind)];
	std::array<Spot, kPhraseWords> slots{};
	for (std::size_t n = 0; n < slots.size(); ++n) {
		if (lefts[n] >= 0) {
			slots[n] = {px(lefts[n]), px(parts::kWordSlotTop), px(parts::kSlotWidth), px(parts::kSentenceLine)};
		}
	}
	return pointing::spotAt(slots, pointer);
}

using Pointed = input::Actions (*)(PhraseScreen &, const PhraseChoices &, input::Actions, const input::Pointer &);

input::Actions overPhrase(PhraseScreen &screen, const PhraseChoices &choices, input::Actions pressed,
						  const input::Pointer &pointer) {
	PhraseView &view = screen.view;
	if (view.incomplete) {
		return pointing::goesOn(pressed, pointer);
	}
	// The arrows at the phrase's sides: a click turns the sentence.
	constexpr int kArrow = px(parts::kSentenceLine);
	constexpr std::array kArrows{Spot{0, px(parts::kArrowAt[0][1]) - kArrow / 2, kArrow, kArrow},
								 Spot{px(parts::kWidth) - kArrow, px(parts::kArrowAt[1][1]) - kArrow / 2, kArrow, kArrow}};
	if (view.kind == PhraseKind::Sentence && view.cursor == PhraseCursor::Slot && pointer.clicked) {
		if (const auto arrow = pointing::spotAt(kArrows, pointer)) {
			return pointing::with(pressed, *arrow == 0 ? Action::Left : Action::Right);
		}
	}
	constexpr std::array kPlates{spotOf(parts::kPlateWindows[0]), spotOf(parts::kPlateWindows[1])};
	const auto plate = pointing::spotAt(kPlates, pointer);
	const auto slot = plate ? std::nullopt : slotAt(view, choices, pointer);
	if (!plate && !slot) {
		return pressed;
	}
	const PhraseCursor to = !plate ? PhraseCursor::Slot : *plate == 0 ? PhraseCursor::Confirm : PhraseCursor::Cancel;
	if (view.cursor != to || (slot && view.slot != *slot)) {
		aim(view, to);
		view.slot = slot.value_or(view.slot);
	}
	return pointer.clicked ? pointing::with(pressed, Action::Confirm) : pressed;
}

input::Actions overGroups(PhraseScreen &screen, const PhraseChoices &, input::Actions pressed,
						  const input::Pointer &pointer) {
	PhraseView &view = screen.view;
	if (view.abc) {
		return pressed;  // the letters' page has no groups
	}
	std::array<Spot, kPhraseGroups + 1> spots{};  // the groups, then their CANCEL
	const auto n = static_cast<std::int64_t>(kPhraseGroups);
	for (std::int64_t g = 0; g < n; ++g) {
		spots[static_cast<std::size_t>(g)] = {px(parts::kGroupWindow.x + parts::kListRight + parts::kGroupColumnStep * (g % parts::kGroupColumns)),
											  px(parts::kGroupWindow.y - parts::kGroupsUp + parts::kGroupRowStep * (g / parts::kGroupColumns)),
											  px(parts::kGroupWindow.w), px(parts::kGroupWindow.h)};
	}
	spots[kPhraseGroups] = {px(parts::kGroupsCancel.x + parts::kListRight), px(parts::kGroupsCancel.y - parts::kGroupsUp), px(parts::kGroupsCancel.w),
							px(parts::kGroupsCancel.h)};
	const auto over = pointing::spotAt(spots, pointer);
	if (over && *over != view.group && (pointer.moved || pointer.clicked)) {
		view.group = *over;
		aim(view, PhraseCursor::Group);
	}
	return over && pointer.clicked ? pointing::with(pressed, Action::Confirm) : pressed;
}

input::Actions overWords(PhraseScreen &screen, const PhraseChoices &choices, input::Actions pressed,
						 const input::Pointer &pointer) {
	PhraseView &view = screen.view;
	const std::size_t count = choices.words[view.group].size();
	constexpr int kArrow = 16;  // an arrow's cell, about its centre
	constexpr Spot kUp{px(parts::kUpArrowAt[0]) - kArrow / 2, px(parts::kUpArrowAt[1]) - kArrow / 2, kArrow, kArrow};
	constexpr Spot kDown{px(parts::kDownArrowAt[0]) - kArrow / 2, px(parts::kDownArrowAt[1]) - kArrow / 2, kArrow, kArrow};
	const std::size_t rows = (count + kPhraseListColumns - 1) / kPhraseListColumns;
	const auto scroll = [&](std::size_t top) {
		// The cursor stays on a row shown.
		view.top = top;
		const std::size_t column = view.word % kPhraseListColumns;
		const std::size_t row = std::clamp(view.word / kPhraseListColumns, top, top + kPhraseListRows - 1);
		view.word = std::min(row * kPhraseListColumns + column, count - 1);
		aim(view, PhraseCursor::Word);
		screen.sounds.push_back(kPhraseMoveSound);
	};
	if (view.top > 0 && pointing::clickedIn(kUp, pointer)) {
		scroll(view.top - 1);
		return pressed;
	}
	if (view.top + kPhraseListRows < rows && pointing::clickedIn(kDown, pointer)) {
		scroll(view.top + 1);
		return pressed;
	}
	std::array<Spot, kPhraseListRows * kPhraseListColumns> spots{};
	for (std::size_t i = 0; i < spots.size(); ++i) {
		spots[i] = {px(parts::kListX + parts::kListColumnStep * static_cast<std::int64_t>(i % kPhraseListColumns)),
					px(parts::kListY + parts::kListRowStep * static_cast<std::int64_t>(i / kPhraseListColumns)), px(parts::kSlotWidth),
					px(parts::kListRowStep)};
	}
	const auto over = pointing::spotAt(spots, pointer);
	const std::size_t word = view.top * kPhraseListColumns + over.value_or(0);
	if (!over || word >= count) {
		return pressed;
	}
	if (word != view.word && (pointer.moved || pointer.clicked)) {
		view.word = word;
		aim(view, PhraseCursor::Word);
	}
	return pointer.clicked ? pointing::with(pressed, Action::Confirm) : pressed;
}

input::Actions overQuestion(PhraseScreen &screen, const PhraseChoices &, input::Actions pressed,
							const input::Pointer &pointer) {
	constexpr std::size_t kAnswers = 2;
	constexpr int kWidthInFrame = px(parts::kQuitColumns * parts::kTile);
	return pointing::pickRow(screen.view.quit,
							 pointing::rowAt(pointer, px(parts::kQuitAt[0]), px(parts::kQuitAt[1]), kWidthInFrame, kAnswers), pressed,
							 pointer);
}

// One handler per place the cursor stands, in PhraseCursor's order.
constexpr std::array<Pointed, 6> kPointed{overPhrase, overPhrase, overPhrase, overGroups, overWords, overQuestion};

}  // namespace

PhraseChoices phraseChoices(const PhraseArt &art, std::uint16_t sentence, const PhraseLocks &locks,
							std::size_t sentenceKind) {
	PhraseChoices choices;
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		choices.words[g] = phraseWords(art, g, locks);
		choices.open[g] = !choices.words[g].empty();
	}
	choices.slots = phraseSlots(art, sentence, sentenceKind);
	for (std::size_t kind = 0; kind < choices.sentences.size(); ++kind) {
		for (std::size_t n = 0; n < art.sentences[kind].size(); ++n) {
			choices.sentences[kind].push_back(phrasePlaces(art, static_cast<std::uint16_t>(n), kind));
		}
	}
	return choices;
}

std::size_t slotsShown(const PhraseChoices &choices, const PhraseView &view) {
	if (view.kind != PhraseKind::Sentence || view.sentenceKind >= choices.sentences.size() ||
		view.sentence >= choices.sentences[view.sentenceKind].size()) {
		return choices.slots;
	}
	return choices.sentences[view.sentenceKind][view.sentence].count;
}

std::size_t kindSlots(PhraseKind kind, std::size_t sentenceSlots) {
	constexpr std::array<std::size_t, 2> kWordSlots{1, 2};
	return kind == PhraseKind::Sentence ? sentenceSlots : kWordSlots[static_cast<std::size_t>(kind)];
}

PhraseScreen openPhrase(PhraseKind kind, std::size_t sentenceKind, const std::array<std::uint16_t, 4> &phrase,
						const PhraseChoices &choices, const PhraseLocks &locks) {
	PhraseScreen screen;
	screen.view.kind = kind;
	screen.view.sentence = phrase[kPhraseSentenceAt];
	screen.view.sentenceKind = static_cast<std::uint16_t>(sentenceKind);
	if (kind == PhraseKind::Sentence) {
		std::ranges::copy_n(phrase.begin() + kPhraseWordsAt, kPhraseWords, screen.view.words.begin());
	}
	screen.view.groups = choices.open;
	screen.view.locks = locks;
	return screen;
}

std::array<std::uint16_t, 4> phraseOf(const PhraseChoices &choices, const PhraseView &view) {
	const std::size_t slots = slotsShown(choices, view);
	return {view.sentenceKind, view.sentence, slots > 0 ? view.words[0] : kNoWord, slots > 1 ? view.words[1] : kNoWord};
}

input::Actions pointedPhrase(PhraseScreen &screen, const PhraseChoices &choices, input::Actions pressed,
							 const input::Pointer &pointer) {
	if (!pointer.at || (!pointer.moved && !pointer.clicked) || screen.opening > 0 || screen.end != PhraseEnd::Open) {
		return pressed;
	}
	return kPointed[static_cast<std::size_t>(screen.view.cursor)](screen, choices, pressed, pointer);
}

void stepPhrase(PhraseScreen &screen, input::Actions pressed, const PhraseChoices &choices) {
	screen.sounds.clear();
	++screen.view.clock;
	++screen.view.arrows;
	++screen.view.frames;
	if (screen.end != PhraseEnd::Open) {
		return;
	}
	if (screen.opening > 0) {
		--screen.opening;
		return;
	}
	kHandlers[static_cast<std::size_t>(screen.view.cursor)](screen, pressed, choices);
}

PhraseLocks phraseLocksOf(const Game &game) {
	constexpr std::uint16_t kMovesFlag = 0x964;
	constexpr std::size_t kBitsPerByte = 8;
	PhraseLocks locks{.greetings = game.phrase().greetings, .trendy = game.phrase().trendy};
	const auto moves = script::flag(game.scripts(), kMovesFlag);
	locks.moves = moves && *moves;
	const auto &seen = game.wild().dexSeen;
	locks.seen.assign(seen.size() * kBitsPerByte + 1, false);
	for (std::size_t species = 1; species < locks.seen.size(); ++species) {
		const unsigned byte = seen[(species - 1) / kBitsPerByte];
		locks.seen[species] = ((byte >> ((species - 1) % kBitsPerByte)) & 1U) != 0;
	}
	return locks;
}

}  // namespace pt::apps
