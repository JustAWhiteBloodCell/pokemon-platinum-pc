#include "apps/phrase_screen.h"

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
	screen.view.clock = -lag;
	screen.view.arrows = -lag;
	if (cursor != PhraseCursor::Group) {
		screen.view.blended = false;
	}
	screen.sounds.push_back(kPhraseMoveSound);
}

// Asks `question` from where the cursor is, its cursor on `answer`.
void ask(PhraseScreen &screen, PhraseQuestion question, std::uint8_t answer) {
	screen.view.asked = screen.view.cursor;
	screen.view.cursor = PhraseCursor::Question;
	screen.view.question = question;
	screen.view.quit = answer;
	screen.sounds.push_back(kPhraseMoveSound);
}

// On the phrase: Down to CONFIRM, A to the groups, B asks whether to quit with the cursor on NO; the question and
// its window show at once and the arrows go on stepping. `menu` switches between GROUP MODE and ABC MODE, as the
// bottom screen's buttons do.
void onSlot(PhraseScreen &screen, input::Actions keys, const PhraseChoices &) {
	if (pressed(keys, Action::Menu)) {
		screen.view.abc = !screen.view.abc;
		screen.sounds.push_back(kPhraseModeSound);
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

// On CONFIRM or CANCEL: Up to the phrase, Left and Right between them; A on CONFIRM asks whether the phrase is the
// answer, on YES; A on CANCEL and B ask whether to quit, on NO.
void onPlate(PhraseScreen &screen, input::Actions keys, const PhraseChoices &) {
	const bool onConfirm = screen.view.cursor == PhraseCursor::Confirm;
	if (pressed(keys, Action::Confirm) && onConfirm) {
		ask(screen, PhraseQuestion::Answer, kQuitYes);
	} else if (pressed(keys, Action::Confirm) || pressed(keys, Action::Cancel)) {
		ask(screen, PhraseQuestion::Quit, kQuitNo);
	} else if (pressed(keys, Action::Up)) {
		moveTo(screen, PhraseCursor::Slot);
	} else if (pressed(keys, Action::Right) && onConfirm) {
		moveTo(screen, PhraseCursor::Cancel);
	} else if (pressed(keys, Action::Left) && !onConfirm) {
		moveTo(screen, PhraseCursor::Confirm);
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
		if (v.word < words.size() && screen.slot < v.words.size()) {
			v.words[screen.slot] = words[v.word];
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

}  // namespace

PhraseChoices phraseChoices(const PhraseArt &art, std::uint16_t sentence, const PhraseLocks &locks) {
	PhraseChoices choices;
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		choices.words[g] = phraseWords(art, g, locks);
		choices.open[g] = !choices.words[g].empty();
	}
	choices.slots = phraseSlots(art, sentence);
	return choices;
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

}  // namespace pt::apps
