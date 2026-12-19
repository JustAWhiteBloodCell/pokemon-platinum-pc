// Command 171's box screen (docs/design/boxes.md, The screen): its cursor, menu, chooser and questions on a synthetic
// party and boxes, and what it asks; the keys are those tools/harness/box_deposit.py presses in the game.
#include <cstdio>

#include "apps/box_screen.h"
#include "apps/box_view.h"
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

// The box on screen became `box`: the screen asks play to make it current, and waits for the answer.
bool shows(BoxScreen &s, std::uint8_t box, const apps::BoxesShown &now) {
	const bool asked = s.request() == BoxRequest{.ask = BoxAsk::Show, .box = box} && s.shown().box == box;
	s.answer(std::nullopt, now);
	return asked && s.shown().box == box;
}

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
	PT_CHECK(shows(s, 17, shown(2)));
	press(s, Action::R);
	PT_CHECK(shows(s, 0, shown(2)));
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

// Move (the keys of the harness's move walk, docs/re/boxes.md, Move): five Downs from slot 0 reach PARTY POKéMON,
// Right CLOSE and Left back; A opens the party; A on member 0 and A on MOVE hold it; three Downs reach EXIT and A
// leaves to the box's slot 0; A there opens PLACE (slot 0 of box 1 is empty here), A asks for the place.
void moves() {
	apps::BoxesShown start = shown(2);
	start.slots[0].reset();
	BoxScreen s(apps::BoxMode::Move, start);
	PT_CHECK(!s.inParty() && s.cursor() == 0 && !s.button());
	for (int i = 0; i < 5; ++i) {
		press(s, Action::Down);
	}
	PT_CHECK(s.button() == apps::BoxButton::Party);
	press(s, Action::Right);
	PT_CHECK(s.button() == apps::BoxButton::Close);
	press(s, Action::Left);
	press(s, Action::Confirm);
	PT_CHECK(s.inParty() && s.cursor() == 0);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().size() == 3 && s.menu()[0] == apps::BoxEntry::Move);
	press(s, Action::Confirm);
	PT_CHECK((s.held() == apps::BoxHeld{0, true}) && s.menu().empty());
	for (int i = 0; i < 3; ++i) {
		press(s, Action::Down);
	}
	PT_CHECK(s.button() == apps::BoxButton::Exit);
	press(s, Action::Confirm);
	PT_CHECK(!s.inParty() && s.cursor() == 0);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().size() == 2 && s.menu()[0] == apps::BoxEntry::Place);
	press(s, Action::Confirm);
	PT_CHECK(s.request() == (BoxRequest{BoxAsk::Place, 0, 0, true, 0, false}));
	apps::BoxesShown after = shown(1);
	s.answer(std::nullopt, after);
	PT_CHECK(!s.held() && s.shown() == after);
	// On a full slot the menu offers SHIFT; B puts back what is held; CLOSE asks to continue, and NO closes.
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	PT_CHECK((s.held() == apps::BoxHeld{0, false}));
	press(s, Action::Right);
	press(s, Action::Left);
	press(s, Action::Confirm);
	PT_CHECK(s.menu()[0] == apps::BoxEntry::Shift);
	press(s, Action::Cancel);
	press(s, Action::Cancel);
	PT_CHECK(!s.held() && !s.message());
	for (int i = 0; i < 5; ++i) {
		press(s, Action::Down);
	}
	press(s, Action::Right);
	press(s, Action::Confirm);
	PT_CHECK(s.message() == apps::kContinueMessage);
	press(s, Action::Down);
	press(s, Action::Confirm);
	PT_CHECK(s.ended());
}

// Move items, as tools/harness/box_items.py presses: PARTY POKéMON, A on member 0 holding a Potion shows the item
// and TAKE; A asks to take it. With it in hand, EXIT and B ask to put it away; YES asks, and put away the message says
// so. With an item in hand on a Pokémon holding none, GIVE; an egg shows its message and no menu.
void items() {
	constexpr std::uint16_t kPotion = 17;
	using sim::boxes::ItemAsk;
	apps::BoxesShown start = shown(2);
	start.party[0].item = kPotion;
	start.slots[1] = apps::Shown{175, 0, true};
	BoxScreen s(apps::BoxMode::Items, start);
	PT_CHECK(!s.inParty() && s.cursor() == 0);
	for (int i = 0; i < 5; ++i) {
		press(s, Action::Down);
	}
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	PT_CHECK(s.message() == apps::kItemMessage && s.menu().size() == 3 && s.menu()[0] == apps::BoxEntry::Take &&
			 s.menu()[1] == apps::BoxEntry::Bag);
	press(s, Action::Confirm);
	PT_CHECK(s.request() == (BoxRequest{.ask = BoxAsk::Item, .index = 0, .fromParty = true, .item = ItemAsk::Take}));
	apps::BoxesShown taken = shown(2);
	taken.slots[1] = start.slots[1];
	taken.hand = kPotion;
	s.answer(std::nullopt, taken);
	PT_CHECK(!s.message() && s.shown().hand == kPotion);
	press(s, Action::Right);
	press(s, Action::Confirm);
	PT_CHECK(s.message() == apps::kItemMessage && s.menu()[0] == apps::BoxEntry::Give);
	press(s, Action::Cancel);
	for (int i = 0; i < 3; ++i) {
		press(s, Action::Down);
	}
	press(s, Action::Confirm);
	PT_CHECK(!s.inParty() && s.cursor() == 0);
	press(s, Action::Right);
	press(s, Action::Confirm);
	PT_CHECK(s.message() == apps::kEggItemMessage && s.menu().empty());
	press(s, Action::Confirm);
	press(s, Action::Cancel);
	PT_CHECK(s.message() == apps::kStowAskMessage && s.answerCursor() == 0);
	press(s, Action::Confirm);
	PT_CHECK(s.request() == (BoxRequest{.ask = BoxAsk::StowHand}));
	apps::BoxesShown stowed = taken;
	stowed.hand = 0;
	s.answer(std::nullopt, stowed);
	PT_CHECK(s.message() == apps::kStowedMessage && !s.ended());
	press(s, Action::Confirm);
	press(s, Action::Cancel);
	PT_CHECK(s.message() == apps::kContinueMessage);
}

// Compare, as tools/harness/box_compare.py presses: it opens on the box's title; Up, A opens the party and side 0
// takes member 0; A, A (SET ON LEFT) turns to side 1, which takes member 0 and then follows the cursor to member 1; A,
// A (SET ON RIGHT) turns back to side 0, which takes member 1. Menu shows the panel, turns its page and hides it; on
// the title Right changes the box.
void compares() {
	const apps::BoxesShown start = shown(2);
	const apps::Shown first = start.party[0], second = start.party[1];
	BoxScreen s(apps::BoxMode::Compare, start);
	PT_CHECK(s.button() == apps::BoxButton::Title && !s.compared()[0] && !s.compared()[1] && !s.page());
	press(s, Action::Right);
	PT_CHECK(shows(s, 1, start) && s.button() == apps::BoxButton::Title);
	press(s, Action::Up);
	PT_CHECK(s.button() == apps::BoxButton::Party);
	press(s, Action::Confirm);
	PT_CHECK(s.inParty() && s.side() == 0 && s.compared()[0] == first);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().size() == 3 && s.menu()[0] == apps::BoxEntry::SetLeft && s.menu()[1] == apps::BoxEntry::Store);
	press(s, Action::Confirm);
	PT_CHECK(s.side() == 1 && s.compared()[1] == first);
	press(s, Action::Right);
	PT_CHECK(s.compared()[1] == second && s.compared()[0] == first);
	press(s, Action::Confirm);
	PT_CHECK(s.menu()[0] == apps::BoxEntry::SetRight);
	press(s, Action::Confirm);
	PT_CHECK(s.side() == 0 && s.compared()[0] == second && s.compared()[1] == second);
	press(s, Action::Menu);
	PT_CHECK(s.page() == apps::ComparePage::Stats);
	press(s, Action::Menu);
	PT_CHECK(s.page() == apps::ComparePage::Moves);
	press(s, Action::Menu);
	PT_CHECK(!s.page());
}

// The title's menu, as tools/harness/box_title.py presses in compare: R shows box 1; A opens JUMP and CANCEL with
// message 7; A on JUMP opens the chooser (message 8) on the box shown; Right twice and A show box 3. JUMP again, Left
// four times wraps past box 0, and B keeps box 3; A on the box already shown asks nothing. L shows box 2.
void jumps() {
	const apps::BoxesShown start = shown(1);
	BoxScreen s(apps::BoxMode::Compare, start);
	press(s, Action::R);
	PT_CHECK(shows(s, 1, start));
	press(s, Action::Confirm);
	PT_CHECK((s.menu() == std::vector{apps::BoxEntry::Jump, apps::BoxEntry::TitleCancel}) &&
			 s.message() == apps::kTitleMessage);
	press(s, Action::Confirm);
	PT_CHECK(s.jumping() && s.choosing() == 1 && s.message() == apps::kJumpMessage);
	press(s, Action::Right);
	press(s, Action::R);
	PT_CHECK(s.choosing() == 3 && !s.request());
	press(s, Action::Confirm);
	PT_CHECK(!s.jumping() && !s.choosing() && !s.message() && shows(s, 3, start));
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	for (int i = 0; i < 4; ++i) {
		press(s, Action::Left);
	}
	PT_CHECK(s.choosing() == 17);
	press(s, Action::Cancel);
	PT_CHECK(!s.jumping() && !s.choosing() && s.shown().box == 3 && !s.request());
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	press(s, Action::Confirm);
	PT_CHECK(!s.choosing() && !s.request() && s.shown().box == 3);
	press(s, Action::Confirm);  // CANCEL closes the title's menu
	press(s, Action::Down);
	press(s, Action::Confirm);
	PT_CHECK(s.menu().empty() && !s.message());
	press(s, Action::L);
	PT_CHECK(shows(s, 2, start));
}

// The mouse, as boxSpotAt finds it on the picture and the screen turns it into presses: deposit by clicks on party
// member 1 (column 2), STORE, the chooser's right part and its middle; withdraw by moving over slot 0 and clicking
// it, then WITHDRAW. Moving over the menu moves its cursor without choosing.
void points() {
	const auto at = [](int x, int y, bool clicked) {
		return input::Pointer{std::array<float, 2>{(static_cast<float>(x) + 0.5f) / 256.0f,
												   (static_cast<float>(y) + 0.5f) / 192.0f},
							  true, clicked, clicked};
	};
	const auto mouse = [&](BoxScreen &s, int x, int y, bool clicked = true) {
		const input::Pointer p = at(x, y, clicked);
		s.step(s.pointed({}, apps::boxSpotAt(s, p), p));
	};
	BoxScreen s(apps::BoxMode::Deposit, shown(2));
	mouse(s, 24 + 112 + 10, 32 + 8);  // member 1
	PT_CHECK(s.cursor() == 1 && s.menu().size() == 3);
	mouse(s, 200, 104 + 8 + 16 + 4, false);  // over WITHDRAW's row: the cursor only
	PT_CHECK(s.menuCursor() == 1 && s.menu().size() == 3);
	mouse(s, 200, 104 + 8 + 4);  // STORE
	PT_CHECK(s.choosing() == 0);
	mouse(s, 176 + 75, 110);  // the chooser's right part
	PT_CHECK(s.choosing() == 1);
	mouse(s, 176 + 40, 110);
	PT_CHECK((s.request() == BoxRequest{BoxAsk::Deposit, 1, 1, true}));

	BoxScreen w(apps::BoxMode::Withdraw, shown(1));
	mouse(w, 40 + 26 + 5, 28 + 5, false);
	PT_CHECK(w.cursor() == 1 && w.menu().empty());
	mouse(w, 40 + 5, 28 + 5);
	PT_CHECK(w.cursor() == 0 && w.menu()[0] == apps::BoxEntry::Withdraw);
	mouse(w, 200, 104 + 8 + 4);
	PT_CHECK((w.request() == BoxRequest{BoxAsk::Withdraw, 0, 0, false}));
}

int main() {
	points();
	deposits();
	withdraws();
	moves();
	items();
	compares();
	jumps();
	return test::finish("box_screen_test");
}
