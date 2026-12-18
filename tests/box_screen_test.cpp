// Command 171's box screen (docs/design/boxes.md, The screen): its cursor, menu, chooser and questions on a synthetic
// party and boxes, and what it asks; the keys are those tools/harness/box_deposit.py presses in the game.
#include <cstdio>

#include "apps/box_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

using apps::BoxAsk;
using apps::BoxRequest;
using apps::BoxScreen;
using input::Action;

input::Actions key(Action a) {
	input::Actions k;
	k.set(static_cast<std::size_t>(a));
	return k;
}

void press(BoxScreen &s, Action a) { s.step(key(a)); }

apps::BoxesShown shown(std::size_t party) {
	apps::BoxesShown out;
	for (std::size_t i = 0; i < party; ++i) {
		out.party.push_back({static_cast<std::uint16_t>(387 + i), 0, false});
	}
	out.slots[0] = apps::Shown{390, 0, false};
	return out;
}

// Deposit: Right to party slot 1, A opens the menu on STORE, A opens the chooser on the box shown, Right to box 2,
// A asks for the deposit; answered, the party shown is the one given.
void deposits() {
	BoxScreen s(apps::BoxMode::Deposit, shown(2));
	PT_CHECK(s.inParty() && s.cursor() == 0);
	press(s, Action::Down);
	PT_CHECK(s.cursor() == 2);
	press(s, Action::Up);
	press(s, Action::Right);
	PT_CHECK(s.cursor() == 1);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().size() == 3 && s.menu()[0] == apps::BoxEntry::Store && s.message() == apps::kPickMessage);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().empty() && s.choosing() == 0 && s.message() == apps::kChooseBoxMessage);
	press(s, Action::Right);
	PT_CHECK(s.choosing() == 1);
	press(s, Action::Confirm);
	PT_CHECK((s.request() == BoxRequest{BoxAsk::Deposit, 1, 1, true}) && !s.request());
	press(s, Action::Cancel);  // waiting: nothing happens
	PT_CHECK(!s.answerCursor());
	s.answer(std::nullopt, shown(1));
	PT_CHECK(s.shown().party.size() == 1 && s.cursor() == 0 && !s.message());
	// The last one refused: its message, which A clears.
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	PT_CHECK(s.request().has_value());
	s.answer(sim::boxes::Refusal::LastAble, shown(1));
	PT_CHECK(s.message() == 6);
	press(s, Action::Confirm);
	PT_CHECK(!s.message());
	// B asks to continue; NO closes.
	press(s, Action::Cancel);
	PT_CHECK(s.message() == apps::kContinueMessage && s.answerCursor() == 0);
	press(s, Action::Down);
	press(s, Action::Confirm);
	PT_CHECK(s.ended());
}

// Withdraw: the cursor in the box; A on an empty slot does nothing; on a Pokémon the menu's WITHDRAW asks for it.
// L and R change the box; RELEASE asks first.
void withdraws() {
	BoxScreen s(apps::BoxMode::Withdraw, shown(1));
	PT_CHECK(!s.inParty());
	press(s, Action::Right);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().empty());
	press(s, Action::Left);
	press(s, Action::Confirm);
	PT_CHECK(s.menu()[0] == apps::BoxEntry::Withdraw);
	press(s, Action::Confirm);
	PT_CHECK((s.request() == BoxRequest{BoxAsk::Withdraw, 0, 0, false}));
	s.answer(std::nullopt, shown(2));
	press(s, Action::L);
	PT_CHECK(s.shown().box == 17);
	press(s, Action::R);
	press(s, Action::Confirm);
	press(s, Action::Down);
	press(s, Action::Confirm);
	PT_CHECK(s.message() == apps::kReleaseAskMessage && s.answerCursor() == 0);
	press(s, Action::Confirm);
	PT_CHECK((s.request() == BoxRequest{BoxAsk::Release, 0, 0, false}));
	s.answer(sim::boxes::Refusal::OnlyMove, shown(2));
	PT_CHECK(!s.message() && s.shown().party.size() == 2);
	// B in the menu closes it.
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	press(s, Action::Cancel);
	PT_CHECK(s.menu().empty() && !s.message() && !s.ended());
}

}  // namespace

int main() {
	deposits();
	withdraws();
	return test::finish("box_screen_test");
}
