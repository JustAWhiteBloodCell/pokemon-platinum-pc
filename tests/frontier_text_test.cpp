// The Frontier's text commands (frontier-scripts.md, Text) on a synthetic script built here: word slots, the box's
// message and its wait, a menu and the YES/NO box answered by keys, and the state saved and loaded mid-way.

#include <vector>

#include "frontier/commands.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::frontier;

namespace {

constexpr std::uint16_t kMenuAnswer = 0x8008, kYesNoAnswer = 0x8009;

// A file whose entry 0 is `code`.
test::Blob withCode(const test::Blob &code) {
	test::Blob b;
	test::append32(b, 4);
	test::append16(b, 0xFD13);
	test::append16(b, 0);
	b.insert(b.end(), code.begin(), code.end());
	return b;
}

test::Blob script() {
	test::Blob b = withCode({});
	const auto h = [&b](std::initializer_list<std::uint16_t> words) {
		for (const std::uint16_t v : words) {
			test::append16(b, v);
		}
	};
	h({123});
	b.push_back(0);
	h({122});
	b.push_back(1);
	h({42, 16, 5, 18, 27});
	b.insert(b.end(), {31, 13, 0, 1});
	h({kMenuAnswer, 202});
	b.push_back(1);
	h({28, 1, 0xFF, 0, 28, 2, 0xFF, 0xFA, 29, 31, kYesNoAnswer});
	b.push_back(0);
	h({command::kEnd});
	return b;
}

void textAndMenus() {
	const test::Blob file = script();
	const Commands commands = Commands::engine();
	script::ScriptState field;
	State state;
	PT_CHECK(start(state, file, 0).has_value());
	script::Input input;
	const auto frame = [&](std::uint16_t pressed, bool out) {
		input.pressed = pressed;
		input.messageOut = out;
		PT_CHECK(step(state, field, commands, file, kCommandsPerFrame, &input).has_value());
	};
	// The words, then 16's message waits until it is all out.
	frame(0, false);
	PT_CHECK(state.words[0].kind == WordKind::PlayerName && state.words[1] == (Word{WordKind::Number, 42, 0, 0}));
	PT_CHECK(state.boxOpen && state.text == (BoxText{5, Printing::AtSpeed}) && state.contexts[0].until == Until::Printed);
	frame(0, false);
	PT_CHECK(state.text.has_value());
	// Out: a letter's wait (4 at mid) and the box's 2 frames, and 1 more for an odd count after 16 (frontier-scripts.md,
	// Text); then 18 closes the box, 27 makes the menu and yields; the next frame adds its rows and shows it.
	frame(0, true);
	PT_CHECK(state.text && state.contexts[0].until == Until::Frames);
	constexpr int kAfterOut = 7;
	for (int f = 1; f < kAfterOut; ++f) {
		frame(0, true);
	}
	PT_CHECK(state.text.has_value());
	frame(0, true);
	PT_CHECK(!state.boxOpen && !state.text && state.menu && state.shared[0] == kMenuOpen);
	frame(0, false);
	PT_CHECK(state.menu && state.menu->shown && state.menu->rightEdge && state.menu->cancels &&
			 state.menu->rows.size() == 2 && state.menu->rows[1].value == 0xFFFD);
	auto reloaded = script::load(script::save([&] {
		script::ScriptState s;
		s.frontier = state;
		s.frontier->started = true;
		return s;
	}()));
	PT_CHECK(reloaded && reloaded->frontier && reloaded->frontier->menu == state.menu &&
			 reloaded->frontier->words == state.words && reloaded->frontier->contexts == state.contexts);
	// Down moves the cursor; A answers its row's value, and the script runs on to the YES/NO box four frames later
	// (tools/harness/frontier_text_keys.py); B answers the box, and the script ends two frames later.
	frame(script::pad::down, false);
	PT_CHECK(state.menu && state.menu->cursor == 1);
	frame(script::pad::a, false);
	PT_CHECK(!state.menu && state.shared[0] == 0xFFFD && !state.yesNo && state.sounds.size() == 1);
	for (int k = 0; k < 3; ++k) {
		frame(0, false);
		PT_CHECK(!state.yesNo);
	}
	frame(0, false);
	PT_CHECK(state.yesNo);
	frame(script::pad::down, false);
	PT_CHECK(state.yesNo && state.yesNo->cursor == 1);
	frame(script::pad::b, false);
	PT_CHECK(!state.yesNo && state.shared[1] == 1 && !state.contexts.empty());
	frame(0, false);
	PT_CHECK(!state.contexts.empty());
	frame(0, false);
	PT_CHECK(state.contexts.empty());
	// 18 with no box, 28 with no menu and a word slot past the last fail.
	for (const test::Blob &bad : {withCode({18, 0, 1, 0}), withCode({28, 0, 1, 0, 0, 0, 0, 0, 1, 0}),
								  withCode({123, 0, 8, 1, 0})}) {
		State s;
		PT_CHECK(start(s, bad, 0).has_value());
		PT_CHECK(!step(s, field, commands, bad, kCommandsPerFrame, &input));
	}
}

}  // namespace

int main() {
	textAndMenus();
	return test::finish("frontier_text_test");
}
