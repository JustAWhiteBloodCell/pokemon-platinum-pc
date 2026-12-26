// Command 782's phrase screen (docs/design/field-menus.md, The phrase screen): with PT_ROM, its art read from the
// player's ROM and drawn, and with PT_PHRASE_PICTURES the "open" case's screens written there for
// tools/harness/menu_phrase.py.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <optional>
#include <vector>
#include <string>
#include <tuple>

#include "apps/phrase_screen.h"
#include "script/phrase_words.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

void write(const char *folder, const char *name, const render::Picture &p) {
	if (std::FILE *f = std::fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", p.extent.width, p.extent.height);
		for (std::size_t i = 0; i < p.rgba.size(); i += render::kRgbaBytes) {
			std::fwrite(&p.rgba[i], 1, render::kColorChannels, f);
		}
		std::fclose(f);
	}
}

// The colour at (x, y), 5 bits a channel packed as the DS's.
std::uint16_t at(const render::Picture &p, std::uint32_t x, std::uint32_t y) {
	const std::size_t i = (std::size_t{y} * p.extent.width + x) * render::kRgbaBytes;
	return static_cast<std::uint16_t>((p.rgba[i] >> 3) | (p.rgba[i + 1] >> 3) << 5 | (p.rgba[i + 2] >> 3) << 10);
}

// Whether every pixel of the box is one colour.
bool plain(const render::Picture &p, std::uint32_t x0, std::uint32_t y0, std::uint32_t w, std::uint32_t h) {
	for (std::uint32_t y = y0; y < y0 + h; ++y) {
		for (std::uint32_t x = x0; x < x0 + w; ++x) {
			if (at(p, x, y) != at(p, x0, y0)) {
				return false;
			}
		}
	}
	return true;
}

// menu_phrase.py's presses, 30 frames apart, the screen stepped every frame; the sounds started, in order.
std::vector<std::uint16_t> play(apps::PhraseScreen &screen, std::initializer_list<input::Action> keys,
								const apps::PhraseChoices &choices) {
	constexpr int gap = 30;
	std::vector<std::uint16_t> sounds;
	for (const input::Action key : keys) {
		for (int f = 0; f < gap; ++f) {
			input::Actions pressed;
			if (f == 0) {
				pressed.set(static_cast<std::size_t>(key));
			}
			apps::stepPhrase(screen, pressed, choices);
			sounds.insert(sounds.end(), screen.sounds.begin(), screen.sounds.end());
		}
	}
	return sounds;
}

// What locks words, on synthetic lists: species unseen, moves closed, greetings and trendy words by their bits.
void locks() {
	apps::PhraseArt art;
	constexpr std::uint16_t greeting = 1182, trendy = 1440, move = 600, species = 25;  // bank 441's and 444's first
	art.lists[0] = {species};
	art.lists[2] = {move};
	art.lists[7] = {greeting, greeting + 1, greeting + 6};
	art.lists[10] = {trendy, trendy + 1};
	const apps::PhraseLocks fresh;
	PT_CHECK(apps::phraseWords(art, 0, fresh).empty() && apps::phraseWords(art, 2, fresh).empty());
	PT_CHECK((apps::phraseWords(art, 7, fresh) == std::vector<std::uint16_t>{greeting + 1, greeting + 6}));
	PT_CHECK(apps::phraseWords(art, 10, fresh).empty());
	apps::PhraseLocks open{.greetings = 1, .trendy = 2, .moves = true, .seen = std::vector<bool>(species + 1)};
	open.seen[species] = true;
	PT_CHECK(apps::phraseWords(art, 0, open) == std::vector<std::uint16_t>{species});
	PT_CHECK(apps::phraseWords(art, 2, open) == std::vector<std::uint16_t>{move});
	PT_CHECK((apps::phraseWords(art, 7, open) == std::vector<std::uint16_t>{greeting, greeting + 6}));
	PT_CHECK(apps::phraseWords(art, 10, open) == std::vector<std::uint16_t>{trendy + 1});
	const apps::PhraseChoices choices = apps::phraseChoices(art, 0, fresh);
	PT_CHECK(!choices.open[0] && choices.open[7] && !choices.open[10]);
}

// The cases of menu_phrase.py, on synthetic choices: STATUS open with 140 words, the screen's other groups as the
// probe's save shows them. Each ends where the game's screen showed the cursor, with one move sound per press the
// game sounded.
void inputCases() {
	using input::Action;
	apps::PhraseChoices choices;
	for (std::uint16_t i = 0; i < 140; ++i) {
		choices.words[4].push_back(i);
	}
	apps::PhraseScreen start;
	for (const std::size_t g : {4u, 5u, 6u, 7u, 8u, 9u, 11u}) {
		start.view.groups[g] = true;
	}
	const auto moves = [](std::size_t n) { return std::vector<std::uint16_t>(n, apps::kPhraseMoveSound); };
	{
		apps::PhraseScreen s = start;
		PT_CHECK(play(s, {Action::Down}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Confirm);
		PT_CHECK(play(s, {Action::Right}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Cancel);
	}
	{
		apps::PhraseScreen s = start;
		PT_CHECK(play(s, {Action::Confirm, Action::Down, Action::Right}, choices) == moves(3));
		PT_CHECK(s.view.cursor == apps::PhraseCursor::Group && s.view.group == 4);
		PT_CHECK(play(s, {Action::Confirm}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Word);
		// The list drops the first press, 30 frames after its A (it opens for 36), then takes five.
		PT_CHECK(play(s, {Action::Down, Action::Down, Action::Down, Action::Down, Action::Down, Action::Down},
					  choices) == moves(5));
		PT_CHECK(s.view.word == 10 && s.view.top == 1);
		// A puts the word in the slot and goes back to the phrase; A on CONFIRM asks, on YES, and A ends with it.
		PT_CHECK(play(s, {Action::Confirm, Action::Down, Action::Confirm}, choices) == moves(3));
		PT_CHECK(s.view.cursor == apps::PhraseCursor::Question && s.view.question == apps::PhraseQuestion::Answer);
		PT_CHECK(s.view.quit == 0 && s.end == apps::PhraseEnd::Open);
		// NO goes back to CONFIRM; asked again, YES ends with the phrase.
		PT_CHECK(play(s, {Action::Down, Action::Confirm}, choices) == moves(2) &&
				 s.view.cursor == apps::PhraseCursor::Confirm);
		PT_CHECK(play(s, {Action::Confirm, Action::Confirm}, choices) == moves(2));
		PT_CHECK(s.view.words[0] == 10 && s.end == apps::PhraseEnd::Confirmed);
	}
	{
		apps::PhraseScreen s = start;
		// A on a group not open yet plays its sound and stays; B goes back to the phrase.
		PT_CHECK(play(s, {Action::Confirm, Action::Confirm}, choices) ==
				 (std::vector<std::uint16_t>{apps::kPhraseMoveSound, apps::kPhraseLockedSound}));
		PT_CHECK(play(s, {Action::Cancel}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Slot);
		// Menu switches to ABC MODE and back, with the mode buttons' sound.
		const std::vector<std::uint16_t> mode{apps::kPhraseModeSound};
		PT_CHECK(play(s, {Action::Menu}, choices) == mode && s.view.abc);
		PT_CHECK(play(s, {Action::Menu}, choices) == mode && !s.view.abc);
		// B asks first, on NO; Up to YES and A leaves.
		PT_CHECK(play(s, {Action::Cancel}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Question);
		PT_CHECK(s.view.quit == 1 && s.end == apps::PhraseEnd::Open);
		PT_CHECK(play(s, {Action::Up, Action::Confirm}, choices) == moves(2) && s.end == apps::PhraseEnd::Quit);
	}
}

// menu_phrase.py's turn-* cases and a sentence's slots, on synthetic sentences: two a kind, the first with two slots,
// the second with none. Left and Right go round the kinds; Up and Down go through the slots, then to CONFIRM and back
// to the last.
void sentenceCases() {
	using input::Action;
	apps::PhraseChoices choices;
	apps::PhrasePlaces two;
	two.count = 2;
	two.at = {{{26, 8}, {26, 24}}};
	for (auto &kind : choices.sentences) {
		kind = {two, apps::PhrasePlaces{}};
	}
	apps::PhraseScreen start;
	start.view.sentenceKind = 4;
	start.view.sentence = 0;
	start.view.words = {7, 9};
	const auto moves = [](std::size_t n) { return std::vector<std::uint16_t>(n, apps::kPhraseMoveSound); };
	apps::PhraseScreen s = start;
	PT_CHECK(play(s, {Action::Right}, choices) == moves(1) && s.view.sentenceKind == 4 && s.view.sentence == 1);
	PT_CHECK(play(s, {Action::Right}, choices) == moves(1) && s.view.sentenceKind == 0 && s.view.sentence == 0);
	PT_CHECK(play(s, {Action::Left, Action::Left, Action::Left}, choices) == moves(3));
	PT_CHECK(s.view.sentenceKind == 3 && s.view.sentence == 1 && s.view.words == start.view.words);
	// Without slots A goes to CONFIRM.
	PT_CHECK(play(s, {Action::Confirm}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Confirm);
	s = start;
	PT_CHECK(play(s, {Action::Up}, choices).empty() && s.view.slot == 0);
	PT_CHECK(play(s, {Action::Down}, choices) == moves(1) && s.view.slot == 1);
	PT_CHECK(play(s, {Action::Down}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Confirm);
	PT_CHECK(play(s, {Action::Up}, choices) == moves(1) && s.view.cursor == apps::PhraseCursor::Slot);
	PT_CHECK(s.view.slot == 1 && play(s, {Action::Up}, choices) == moves(1) && s.view.slot == 0);
	// Turned from the second slot, the cursor is on the first; the phrase kept is the one shown.
	PT_CHECK(play(s, {Action::Down, Action::Left, Action::Left}, choices) == moves(3) && s.view.slot == 0);
	PT_CHECK((apps::phraseOf(choices, s.view) == std::array<std::uint16_t, 4>{3, 0, 7, 9}));
	// A sentence with fewer slots saves no word it does not show.
	PT_CHECK(play(s, {Action::Right}, choices) == moves(1));
	PT_CHECK((apps::phraseOf(choices, s.view) == std::array<std::uint16_t, 4>{3, 1, apps::kNoWord, apps::kNoWord}));
	// The mouse: a side arrow turns the sentence, a slot takes the cursor and opens the groups, and the window beside
	// the slots does nothing.
	const auto click = [&](apps::PhraseScreen &screen, float x, float y) {
		constexpr float kAcross = 256, kDown = 192;
		const input::Pointer at{.at = std::array{x / kAcross, y / kDown}, .moved = true, .clicked = true};
		apps::stepPhrase(screen, apps::pointedPhrase(screen, choices, {}, at), choices);
	};
	s = start;
	for (int f = 0; f < 40; ++f)
		apps::stepPhrase(s, {}, choices);
	click(s, 250, 24);
	PT_CHECK(s.view.sentenceKind == 4 && s.view.sentence == 1);
	click(s, 6, 24);
	PT_CHECK(s.view.sentenceKind == 4 && s.view.sentence == 0);
	click(s, 200, 30);
	PT_CHECK(s.view.cursor == apps::PhraseCursor::Slot && s.view.slot == 0);
	click(s, 60, 30);
	PT_CHECK(s.view.cursor == apps::PhraseCursor::Group && s.view.slot == 1);
	s.view.sentenceKind = 3;
	s.view.sentence = 1;
	choices.sentences[3][1].count = 1;
	PT_CHECK((apps::phraseOf(choices, s.view) == std::array<std::uint16_t, 4>{3, 1, 7, apps::kNoWord}));
}

// menu_phrase.py's cases for 579 (k0) and 580 (k1): empty slots, no sentence, a frame at the slot under the cursor;
// CONFIRM asks only with every slot filled. A wait (none) presses nothing, for a list's closing.
void kindCases(const apps::PhraseArt &art, const apps::PhraseView &shown) {
	using input::Action;
	using Press = std::optional<Action>;
	const std::vector<Press> word{Action::Confirm, Action::Down, Action::Right, Action::Confirm,
								  Action::Down,	   Action::Down, Action::Confirm, std::nullopt, std::nullopt};
	const auto with = [&](std::vector<Press> a, const std::vector<Press> &b) {
		a.insert(a.end(), b.begin(), b.end());
		return a;
	};
	const std::vector<std::tuple<const char *, apps::PhraseKind, std::vector<Press>>> cases{
		{"k0-open", apps::PhraseKind::OneWord, {}},
		{"k0-right", apps::PhraseKind::OneWord, {Action::Right}},
		{"k0-down", apps::PhraseKind::OneWord, {Action::Down}},
		{"k0-groups", apps::PhraseKind::OneWord, {Action::Confirm}},
		{"k0-empty-a", apps::PhraseKind::OneWord, {Action::Down, Action::Confirm}},
		{"k0-w-confirm", apps::PhraseKind::OneWord, with(word, {Action::Down, Action::Confirm})},
		{"k1-open", apps::PhraseKind::TwoWords, {}},
		{"k1-right", apps::PhraseKind::TwoWords, {Action::Right}},
		{"k1-left", apps::PhraseKind::TwoWords, {Action::Right, Action::Left}},
		{"k1-one-confirm", apps::PhraseKind::TwoWords, with(word, {Action::Down, Action::Confirm})},
		{"k1-w2-confirm", apps::PhraseKind::TwoWords,
		 with(with(with(word, {Action::Right}), word), {Action::Down, Action::Confirm})},
		{"k1-one-right", apps::PhraseKind::TwoWords, with(word, {Action::Down, Action::Confirm, Action::Right})},
		{"k1-one-quit-back", apps::PhraseKind::TwoWords,
		 with(word, {Action::Down, Action::Confirm, Action::Cancel, Action::Cancel})},
		{"k1-one-right2", apps::PhraseKind::TwoWords,
		 with(word, {Action::Down, Action::Confirm, Action::Right, Action::Right})},
		{"k1-one-l", apps::PhraseKind::TwoWords, with(word, {Action::Down, Action::Confirm, std::nullopt})},
		{"k1-one-right-left", apps::PhraseKind::TwoWords,
		 with(word, {Action::Down, Action::Confirm, Action::Right, Action::Left})},
	};
	constexpr int firstPress = 60, gap = 30, drawn = 98;
	for (const auto &[name, kind, keys] : cases) {
		apps::PhraseChoices choices = apps::phraseChoices(art, 0, {});
		choices.slots = apps::kindSlots(kind, choices.slots);
		apps::PhraseScreen screen;
		screen.view = shown;
		screen.view.kind = kind;
		screen.view.words = {apps::kNoWord, apps::kNoWord};
		screen.view.groups = choices.open;
		screen.view.clock = screen.view.arrows = -apps::kOpenSprites;
		const int end = drawn + gap * static_cast<int>(keys.size());
		for (int t = 1; t <= end; ++t) {
			input::Actions pressed;
			const int k = (t - firstPress) / gap;
			if (t >= firstPress && (t - firstPress) % gap == 0 && k < static_cast<int>(keys.size()) &&
				keys[static_cast<std::size_t>(k)]) {
				pressed.set(static_cast<std::size_t>(*keys[static_cast<std::size_t>(k)]));
			}
			apps::stepPhrase(screen, pressed, choices);
		}
		const std::string n = name;
		const bool asking = screen.view.cursor == apps::PhraseCursor::Question;
		PT_CHECK(asking == (n == "k0-w-confirm" || n == "k1-w2-confirm" || n == "k0-empty-a" || n == "k1-one-quit-back"));
		PT_CHECK(screen.view.incomplete == (n == "k1-one-confirm" || n == "k1-one-l"));
		PT_CHECK(n != "k1-right" || screen.view.slot == 1);
		PT_CHECK(n != "k0-right" || screen.view.slot == 0);
		if (const char *folder = std::getenv("PT_PHRASE_PICTURES")) {
			write(folder, (n + ".top").c_str(), apps::phraseTop(art, screen.view));
			write(folder, (n + ".bottom").c_str(), apps::phraseBottom(art, screen.view));
		}
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("phrase_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readPhraseArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::fprintf(stderr, "%s\n", art.error().message.c_str());
		return;
	}
	PT_CHECK(art->list.width == 512 && art->list.height == 256 && art->frame.width == 256 && art->frame.height == 256);
	// The groups menu_phrase.py's save shows: STATUS to FEELINGS, and UNION.
	apps::PhraseView view;
	view.words[0] = 1281;  // the word the probe's save shows, in bank 441
	for (const std::size_t g : {4u, 5u, 6u, 7u, 8u, 9u, 11u}) {
		view.groups[g] = true;
	}
	const render::Picture top = apps::phraseTop(*art, view), bottom = apps::phraseBottom(*art, view);
	// The word's slot, 96 x 16 from (26, 8), in the kind's colours (row 5's colour 14 as row 0); the word's letters in
	// it, and none in an empty slot.
	constexpr std::uint32_t slotX = 26, slotY = 8, slotW = 96, slotH = 16, rowColors = 16, kindSlot = 5 * 16 + 14;
	PT_CHECK(art->colors.size() > kindSlot && at(top, slotX + slotW - 1, slotY) == (art->colors[kindSlot] & 0x7FFF));
	PT_CHECK(art->colors[14] == art->colors[kindSlot] && art->colors.size() >= rowColors);
	PT_CHECK(!plain(top, slotX, slotY, slotW, slotH));
	apps::PhraseView empty = view;
	empty.words[0] = apps::kNoWord;
	PT_CHECK(plain(apps::phraseTop(*art, empty), slotX, slotY, slotW, slotH));
	// On CONFIRM the arrows at the phrase's sides go and the plate's cursor shows; on the slot, the other way.
	apps::PhraseView confirm = view;
	confirm.cursor = apps::PhraseCursor::Confirm;
	const render::Picture onConfirm = apps::phraseTop(*art, confirm);
	constexpr std::uint32_t arrowX = 6, arrowY = 24, plateEdgeX = 20, plateEdgeY = 47;
	PT_CHECK(at(onConfirm, arrowX, arrowY) != at(top, arrowX, arrowY));
	PT_CHECK(at(onConfirm, plateEdgeX, plateEdgeY) != at(top, plateEdgeX, plateEdgeY));
	// Choosing a group the list is lit and moved up, so the groups' CANCEL row shows where the message's frame is not.
	apps::PhraseView choosing = view;
	choosing.cursor = apps::PhraseCursor::Group;
	const render::Picture onGroups = apps::phraseTop(*art, choosing);
	constexpr std::uint32_t cancelRowX = 128, cancelRowY = 150;
	PT_CHECK(at(onGroups, cancelRowX, cancelRowY) != at(top, cancelRowX, cancelRowY));
	// STATUS lists 17 of the 18 types and 121 of the 124 abilities: the types' entry 9 and the abilities'
	// entries 0, 121 and 123 (id 1105) left out; the list's down button shows, the up button not until it moves.
	const std::vector<std::uint16_t> status = apps::phraseWords(*art, 4, {});
	constexpr std::uint16_t lastAbility = 496 + 468 + 18 + 123;
	PT_CHECK(status.size() == 17 + 121);
	PT_CHECK(std::ranges::find(status, lastAbility) == status.end());
	// TRAINER lists bank 439's words.
	PT_CHECK(apps::phraseWords(*art, 5, {}).size() == 38);
	PT_CHECK(apps::phraseWords(*art, 0, {}).empty());
	PT_CHECK(apps::phraseSlots(*art, 0) == 1 && apps::phraseChoices(*art, 0, {}).words[4] == status);
	apps::PhraseView listing = view;
	listing.cursor = apps::PhraseCursor::Word;
	listing.group = 4;
	const render::Picture listBottom = apps::phraseBottom(*art, listing);
	constexpr std::uint32_t downX = 192, downY = 136, upY = 56;
	PT_CHECK(at(listBottom, downX, downY) != at(bottom, downX, downY));
	PT_CHECK(at(listBottom, downX, upY) == at(bottom, downX, upY));
	// The bottom screen's GROUP MODE label is drawn over its button.
	PT_CHECK(!plain(bottom, 50, 40, 35, 26));
	// Each case of menu_phrase.py stepped from the screen's opening with its presses, drawn at the frame its picture
	// shows: the game's picture after frame 99 + 30 n shows the sprites of frame 98 + 30 n.
	using input::Action;
	std::vector<Action> statusEnd{Action::Confirm, Action::Down, Action::Right, Action::Confirm};
	statusEnd.insert(statusEnd.end(), 72, Action::Down);
	const std::vector<std::pair<const char *, std::vector<Action>>> cases{
		{"open", {}},
		{"confirm", {Action::Down}},
		{"cancel", {Action::Down, Action::Right}},
		{"groups", {Action::Confirm}},
		{"group-status", {Action::Confirm, Action::Down, Action::Right}},
		{"status-list", {Action::Confirm, Action::Down, Action::Right, Action::Confirm}},
		{"status-list-down", {Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Down, Action::Down,
							  Action::Down, Action::Down, Action::Down, Action::Down}},
		{"word-chosen", {Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Down, Action::Down,
						 Action::Confirm}},
		{"list-back", {Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Cancel, Action::Cancel}},
		{"groups-cancel", {Action::Confirm, Action::Down, Action::Down, Action::Down, Action::Down}},
		{"status-list-end", statusEnd},
		{"trainer-list", {Action::Confirm, Action::Down, Action::Right, Action::Right, Action::Confirm}},
		{"people-list", {Action::Confirm, Action::Down, Action::Down, Action::Confirm}},
		{"lifestyle-list",
		 {Action::Confirm, Action::Down, Action::Down, Action::Right, Action::Right, Action::Confirm}},
		{"feelings-list", {Action::Confirm, Action::Down, Action::Down, Action::Down, Action::Confirm}},
		{"union-list",
		 {Action::Confirm, Action::Down, Action::Down, Action::Down, Action::Right, Action::Right, Action::Confirm}},
		{"greetings-list", {Action::Confirm, Action::Down, Action::Down, Action::Right, Action::Confirm}},
		{"greetings-all", {Action::Confirm, Action::Down, Action::Down, Action::Right, Action::Confirm}},
		{"trendy-one", {Action::Confirm, Action::Down, Action::Down, Action::Down, Action::Right, Action::Confirm}},
		{"quit-question", {Action::Cancel}},
		{"confirm-a", {Action::Down, Action::Confirm}},
		{"confirm-no", {Action::Down, Action::Confirm, Action::Down, Action::Confirm}},
		{"confirm-b", {Action::Down, Action::Cancel}},
		{"cancel-a", {Action::Down, Action::Right, Action::Confirm}},
		{"confirm-b-no", {Action::Down, Action::Cancel, Action::Confirm}},
		{"quit-no", {Action::Cancel, Action::Confirm}},
		{"quit-back", {Action::Cancel, Action::Cancel}},
		{"abc-mode", {Action::Menu}},
		{"abc-mode-back", {Action::Menu, Action::Menu}},
		{"confirm-left", {Action::Down, Action::Left}},
		{"cancel-right", {Action::Down, Action::Right, Action::Right}},
		{"turn-left", {Action::Left}},
		{"turn-back", {Action::Right, Action::Left}},
		{"turn-kind", std::vector<Action>(21, Action::Left)},
		{"turn-bare", std::vector<Action>(5, Action::Right)},
		{"turn-slot", {Action::Left, Action::Left, Action::Left, Action::Down}},
	};
	constexpr int firstPress = 60, gap = 30, shown = 98;
	// The cases' save opens STATUS to FEELINGS and UNION (the new game's greeting, bank 441 entry 1, only); two set
	// section 34 first.
	const std::map<std::string, apps::PhraseLocks> unlocks{{"greetings-all", {.greetings = 0x3F}},
															{"trendy-one", {.trendy = 1}}};
	for (const auto &[name, keys] : cases) {
		const auto set = unlocks.find(name);
		const apps::PhraseLocks locks = set == unlocks.end() ? apps::PhraseLocks{} : set->second;
		const apps::PhraseChoices caseChoices = apps::phraseChoices(*art, 0, locks);
		apps::PhraseScreen screen;
		screen.view = view;
		screen.view.locks = locks;
		screen.view.groups = caseChoices.open;
		screen.view.clock = screen.view.arrows = -apps::kOpenSprites;
		const int end = shown + gap * static_cast<int>(keys.size());
		for (int t = 1; t <= end; ++t) {
			input::Actions pressed;
			const int k = (t - firstPress) / gap;
			if (t >= firstPress && (t - firstPress) % gap == 0 && k < static_cast<int>(keys.size())) {
				pressed.set(static_cast<std::size_t>(keys[static_cast<std::size_t>(k)]));
			}
			apps::stepPhrase(screen, pressed, caseChoices);
		}
		if (std::string(name) == "status-list-down") {
			PT_CHECK(screen.view.word == 10 && screen.view.top == 1);  // STATUS's eleventh word, as the game shows
		}
		if (std::string(name) == "word-chosen") {
			PT_CHECK(screen.view.words[0] == status.at(2));  // STATUS's third word
		}
		if (const char *folder = std::getenv("PT_PHRASE_PICTURES")) {
			write(folder, (std::string(name) + ".top").c_str(), apps::phraseTop(*art, screen.view));
			write(folder, (std::string(name) + ".bottom").c_str(), apps::phraseBottom(*art, screen.view));
		}
	}
	kindCases(*art, view);
}

}  // namespace

// A word id's bank and entry: the first of each bank in order, the low 12 bits only, and none past the last.
void wordEntries() {
	using Entry = std::optional<std::pair<std::uint16_t, std::uint16_t>>;
	PT_CHECK(script::phraseWordEntry(0) == Entry({412, 0}));
	PT_CHECK(script::phraseWordEntry(495) == Entry({412, 495}));
	PT_CHECK(script::phraseWordEntry(496) == Entry({648, 0}));
	PT_CHECK(script::phraseWordEntry(0x1000 | 496) == Entry({648, 0}));
	PT_CHECK(script::phraseWordEntry(1494) == Entry({445, 22}));
	PT_CHECK(!script::phraseWordEntry(1495));
}

int main() {
	inputCases();
	sentenceCases();
	wordEntries();
	locks();
	playersRom();
	return test::finish("phrase_screen_test");
}
