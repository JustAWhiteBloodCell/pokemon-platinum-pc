// Command 548's move-learning screen (docs/design/field-menus.md, The move-learning screen): its fades against the
// harness's pictures, the list, the pages, the questions and what is learnt.
#include <cstdio>
#include <cstdlib>

#include "apps/move_learn_screen.h"
#include "rom_fixture.h"

namespace {

using namespace pt;
using input::Action;

constexpr std::uint16_t kLetter = 0x12B;

formats::Message words(std::size_t letters, bool waits = false, std::size_t pages = 1) {
	formats::Message m;
	for (std::size_t p = 0; p < pages; ++p) {
		for (std::size_t i = 0; i < letters; ++i) {
			m.tokens.push_back({formats::Token::Kind::Character, kLetter, {}});
		}
		if (p + 1 < pages || waits) {
			m.tokens.push_back({formats::Token::Kind::Layout, formats::text::pageWait, {}});
		}
	}
	return m;
}

apps::MoveLearnSetup setup(std::array<std::uint16_t, 4> known) {
	apps::MoveLearnSetup s;
	s.moves = {14};
	s.known = known;
	for (auto &m : s.messages) {
		m = words(3);
	}
	s.messages[3] = words(2, true);          // learnt, waiting
	s.messages[4] = words(2, false, 2);      // full: two pages, then the question
	s.messages[5] = words(2, true);          // forgot
	s.messages[6] = words(2, true);          // learnt after
	s.messages[8] = words(2, true);          // not learnt
	s.nickname = {kLetter};
	s.moveNames = {{kLetter, kLetter}};
	s.knownNames = {{{kLetter}, {kLetter}, {kLetter}, {kLetter}}};
	s.letterFrames = 1;
	return s;
}

input::Actions press(Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

// Steps until `done` holds, at most `limit` frames.
template <typename F>
void until(apps::MoveLearnScreen &s, F done, std::uint32_t limit = 400) {
	for (std::uint32_t i = 0; i < limit && !done(); ++i) {
		s.step({}, {});
	}
}

void fades() {
	apps::MoveLearnScreen s(setup({33, 110, 0, 0}));
	const auto at = [&](std::uint32_t frame) {
		until(s, [&] { return s.frame() >= frame; });
		return std::pair{s.fieldShown(), s.black()};
	};
	// The field until 8, black, then 13 from 37 down to 0 at 47 (tools/harness/menu_move_learn.py).
	PT_CHECK(at(7).first && !at(8).first && at(36).second == 16 && at(37).second == 13 && at(39).second == 10);
	PT_CHECK(at(46).second == 2 && at(47).second == 0);
}

void learns() {
	apps::MoveLearnScreen s(setup({33, 110, 0, 0}));
	until(s, [&] { return s.frame() >= 47; });
	// Pages turn with their sound; the cursor stops at CANCEL.
	s.step(press(Action::Right), {});
	PT_CHECK(s.page() == apps::MoveLearnPage::Contest && s.sounds() == std::vector<std::uint16_t>{apps::kMoveLearnSound});
	s.step(press(Action::Down), {});
	PT_CHECK(s.row() == 1 && !s.moveShown());
	s.step(press(Action::Down), {});
	PT_CHECK(s.row() == 1 && s.sounds().empty());
	s.step(press(Action::Up), {});
	PT_CHECK(s.row() == 0 && s.moveShown() == 14);
	// A: "teach it?", YES/NO 8 frames after its last letter, YES: "learnt" waits; its press closes the screen.
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.message() == apps::LearnMessage::TeachIt);
	until(s, [&] { return s.box().printed(); });
	const std::uint32_t printed = s.frame();
	until(s, [&] { return s.answerCursor().has_value(); });
	PT_CHECK(s.frame() == printed + 8 && s.answerCursor() == 0);
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.message() == apps::LearnMessage::Learnt && s.sounds() == std::vector<std::uint16_t>{apps::kMoveLearnAnswerSound});
	until(s, [&] { return s.waiting(); });
	s.step({}, {});
	PT_CHECK(s.waiting() && !s.learnt());
	s.step(press(Action::Confirm), {});
	const std::uint32_t closed = s.frame();
	PT_CHECK(s.learnt() == 2 && !s.ended() && s.black() == 0);
	until(s, [&] { return s.ended(); });
	PT_CHECK(s.frame() == closed + 19 && s.black() == 16);
}

void stops() {
	apps::MoveLearnScreen s(setup({33, 0, 0, 0}));
	until(s, [&] { return s.frame() >= 47; });
	// B: "stop?"; NO goes back to the list; B and YES close with nothing learnt.
	s.step(press(Action::Cancel), {});
	PT_CHECK(s.message() == apps::LearnMessage::StopTeaching);
	until(s, [&] { return s.answerCursor().has_value(); });
	s.step(press(Action::Cancel), {});
	PT_CHECK(s.message() == apps::LearnMessage::Prompt && !s.answerCursor());
	s.step(press(Action::Cancel), {});
	until(s, [&] { return s.answerCursor().has_value(); });
	s.step(press(Action::Confirm), {});
	until(s, [&] { return s.ended(); });
	PT_CHECK(s.ended() && !s.learnt());
}

void forgets() {
	apps::MoveLearnScreen s(setup({33, 110, 45, 39}));
	until(s, [&] { return s.frame() >= 47; });
	// Four moves: "full" over two pages, then "forget one?"; NO asks to give up, NO again asks to forget.
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.message() == apps::LearnMessage::Full);
	until(s, [&] { return s.waiting(); });
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.box().page == 1 && !s.answerCursor());
	until(s, [&] { return s.answerCursor().has_value(); });
	s.step(press(Action::Down), {});
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.message() == apps::LearnMessage::GiveUp);
	until(s, [&] { return s.answerCursor().has_value(); });
	s.step(press(Action::Cancel), {});
	PT_CHECK(s.message() == apps::LearnMessage::Full);
	until(s, [&] { return s.waiting(); });
	s.step(press(Action::Confirm), {});
	until(s, [&] { return s.answerCursor().has_value(); });
	// YES: the pick; slot 1, YES: "forgot", "learnt" and slot 1 learnt.
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.forgetAsked());
	s.forget(1);
	PT_CHECK(s.message() == apps::LearnMessage::ForgetThat && s.buffers()[0] == std::vector<std::uint16_t>{kLetter});
	until(s, [&] { return s.answerCursor().has_value(); });
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.message() == apps::LearnMessage::Forgot);
	until(s, [&] { return s.waiting(); });
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.message() == apps::LearnMessage::LearntAfter);
	until(s, [&] { return s.waiting(); });
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.learnt() == 1);
	// A pick of none asks to give up; YES: "not learnt", its press closes with nothing learnt.
	apps::MoveLearnScreen g(setup({33, 110, 45, 39}));
	until(g, [&] { return g.frame() >= 47; });
	g.step(press(Action::Confirm), {});
	until(g, [&] { return g.waiting(); });
	g.step(press(Action::Confirm), {});
	until(g, [&] { return g.answerCursor().has_value(); });
	g.step(press(Action::Confirm), {});
	g.forget(std::nullopt);
	PT_CHECK(g.message() == apps::LearnMessage::GiveUp);
	until(g, [&] { return g.answerCursor().has_value(); });
	g.step(press(Action::Confirm), {});
	PT_CHECK(g.message() == apps::LearnMessage::NotLearnt);
	until(g, [&] { return g.waiting(); });
	g.step(press(Action::Confirm), {});
	until(g, [&] { return g.ended(); });
	PT_CHECK(g.ended() && !g.learnt());
}

}  // namespace

int main() {
	fades();
	learns();
	stops();
	forgets();
	std::puts(pt::test::failures == 0 ? "move_learn_test: ok" : "move_learn_test: FAILED");
	return pt::test::failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
