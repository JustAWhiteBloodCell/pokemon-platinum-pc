#include "apps/box_screen.h"

#include <algorithm>
#include <utility>

#include "apps/pointing.h"

namespace pt::apps {
namespace {

using input::Action;
using sim::boxes::kBoxCount;
using sim::boxes::kBoxSlots;
using sim::boxes::kPartyLimit;

constexpr std::uint8_t kPartyColumns = 2, kBoxColumns = 6, kYes = 0, kNo = 1;
// The cursor on the buttons under the box, PARTY POKéMON and CLOSE, and on compare's box title.
constexpr std::uint8_t kPartyButton = kBoxSlots, kCloseButton = kBoxSlots + 1, kTitle = kBoxSlots + 2;

bool pressed(const input::Actions &p, Action a) { return input::has(p, a); }

// The message a refusal shows, if any.
std::optional<std::uint8_t> messageOf(sim::boxes::Refusal r) {
	if (r == sim::boxes::Refusal::OnlyMove) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(r);
}

}  // namespace

BoxScreen::BoxScreen(BoxMode mode, BoxesShown shown)
	: mode_(mode), shown_(std::move(shown)), inParty_(mode == BoxMode::Deposit),
	  cursor_(mode == BoxMode::Compare ? kTitle : 0) {}

std::vector<BoxScreen::Entry> BoxScreen::entries() const {
	const Entry cancelling{BoxEntry::Cancel, &BoxScreen::cancel};
	if (button() == BoxButton::Title) {
		return {{BoxEntry::Jump, &BoxScreen::jump}, {BoxEntry::TitleCancel, &BoxScreen::cancel}};
	}
	if (held_) {
		return {{picked() ? BoxEntry::Shift : BoxEntry::Place, &BoxScreen::place}, cancelling};
	}
	const Entry release{BoxEntry::Release, &BoxScreen::release};
	switch (mode_) {
	case BoxMode::Deposit:
		return {{BoxEntry::Store, &BoxScreen::store}, release, cancelling};
	case BoxMode::Withdraw:
		return {{BoxEntry::Withdraw, &BoxScreen::withdraw}, release, cancelling};
	case BoxMode::Move:
		return {{BoxEntry::Move, &BoxScreen::hold}, release, cancelling};
	case BoxMode::Compare:
		return {{side_ == 0 ? BoxEntry::SetLeft : BoxEntry::SetRight, &BoxScreen::set},
				inParty_ ? Entry{BoxEntry::Store, &BoxScreen::store} : Entry{BoxEntry::Withdraw, &BoxScreen::withdraw},
				cancelling};
	case BoxMode::Items: {
		// docs/re/boxes.md, Move items: with an item in hand SWITCH or GIVE, then BAG; with none TAKE and BAG for a
		// Pokémon holding one (GIVE from the Bag is not made).
		const Entry bag{BoxEntry::Bag, &BoxScreen::stow};
		const bool holds = pokemon() != nullptr && pokemon()->item != 0;
		if (shown_.hand != 0) {
			return {holds ? Entry{BoxEntry::Switch, &BoxScreen::swap} : Entry{BoxEntry::Give, &BoxScreen::give}, bag,
					cancelling};
		}
		if (holds) {
			return {{BoxEntry::Take, &BoxScreen::take}, bag, cancelling};
		}
		return {cancelling};
	}
	}
	return {cancelling};
}

std::optional<BoxButton> BoxScreen::button() const {
	if (!buttons()) {
		return std::nullopt;
	}
	if (inParty_) {
		return cursor_ == kPartyLimit ? std::optional{BoxButton::Exit} : std::nullopt;
	}
	if (cursor_ < kBoxSlots) {
		return std::nullopt;
	}
	return cursor_ == kPartyButton ? BoxButton::Party : cursor_ == kCloseButton ? BoxButton::Close : BoxButton::Title;
}

std::uint16_t BoxScreen::index() const {
	return static_cast<std::uint16_t>(inParty_ ? cursor_ : shown_.box * kBoxSlots + cursor_);
}

bool BoxScreen::picked() const { return pokemon() != nullptr; }

const Shown *BoxScreen::pokemon() const {
	if (button()) {
		return nullptr;
	}
	if (inParty()) {
		return cursor_ < shown_.party.size() ? &shown_.party[cursor_] : nullptr;
	}
	const auto &slot = shown_.slots[index()];
	return slot ? &*slot : nullptr;
}

input::Actions BoxScreen::pointed(input::Actions p, const std::optional<BoxSpot> &spot, const input::Pointer &pointer) {
	if (ended_ || waiting_) {
		return p;
	}
	const auto confirmed = [&](input::Actions keys) { return pointer.clicked ? pointing::with(keys, Action::Confirm) : keys; };
	const bool over = pointer.moved || pointer.clicked;
	using Kind = BoxSpot::Kind;
	if (answerCursor_) {
		if (spot && spot->kind == Kind::Answer) {
			answerCursor_ = over ? spot->at : *answerCursor_;
			return confirmed(p);
		}
		return p;
	}
	if (choosing_) {
		if (!pointer.clicked || !spot) {
			return p;
		}
		return spot->kind == Kind::ChooserLeft	   ? pointing::with(p, Action::Left)
			   : spot->kind == Kind::ChooserRight  ? pointing::with(p, Action::Right)
			   : spot->kind == Kind::ChooserMiddle ? pointing::with(p, Action::Confirm)
												   : p;
	}
	if (!menu_.empty()) {
		if (spot && spot->kind == Kind::MenuRow && spot->at < menu_.size()) {
			menuCursor_ = over ? spot->at : menuCursor_;
			return confirmed(p);
		}
		return p;
	}
	if (message_) {
		return pointer.clicked && pointer.at ? pointing::with(p, Action::Confirm) : p;
	}
	if (spot && spot->kind == Kind::Cursor) {
		cursor_ = over ? spot->at : cursor_;
		return confirmed(p);
	}
	return p;
}

void BoxScreen::step(const input::Actions &p) {
	if (ended_ || waiting_) {
		return;
	}
	if (mode_ == BoxMode::Compare && pressed(p, Action::Menu)) {
		page_ = !page_ ? std::optional{ComparePage::Stats}
					   : *page_ == ComparePage::Stats ? std::optional{ComparePage::Moves} : std::nullopt;
		return;
	}
	// The menu and the chooser show their message beside them; any other message waits for A or B.
	if (answerCursor_) {
		stepAsking(p);
	} else if (choosing_) {
		stepChooser(p);
	} else if (!menu_.empty()) {
		stepMenu(p);
	} else if (message_) {
		if (pressed(p, Action::Confirm) || pressed(p, Action::Cancel)) {
			message_.reset();
		}
	} else if (pressed(p, Action::Confirm) && button()) {
		press(*button());
	} else if (pressed(p, Action::Confirm) && mode_ == BoxMode::Items && picked() && pokemon()->egg) {
		message_ = kEggItemMessage;
	} else if (pressed(p, Action::Confirm) && (picked() || held_)) {
		openMenu();
	} else if (pressed(p, Action::Cancel) && held_) {
		held_.reset();  // a guess: B puts back what is held (docs/design/boxes.md, Move)
	} else if (pressed(p, Action::Cancel)) {
		leave();
	} else if (button()) {
		moveOnButtons(p);
	} else {
		moveCursor(p);
	}
	follow();
}

void BoxScreen::follow() {
	if (mode_ == BoxMode::Compare && menu_.empty() && !waiting_ && picked()) {
		compared_[side_] = *pokemon();
	}
}

void BoxScreen::set() {
	side_ ^= 1u;
	follow();
}

void BoxScreen::moveCursor(const input::Actions &p) {
	const std::uint8_t columns = inParty() ? kPartyColumns : kBoxColumns;
	const std::uint8_t count = inParty() ? static_cast<std::uint8_t>(sim::boxes::kPartyLimit) : kBoxSlots;
	const auto col = static_cast<std::uint8_t>(cursor_ % columns), row = static_cast<std::uint8_t>(cursor_ / columns);
	if (pressed(p, Action::Left) && col > 0) {
		--cursor_;
	} else if (pressed(p, Action::Right) && col + 1 < columns) {
		++cursor_;
	} else if (pressed(p, Action::Up) && row > 0) {
		cursor_ = static_cast<std::uint8_t>(cursor_ - columns);
	} else if (pressed(p, Action::Down) && cursor_ + columns < count) {
		cursor_ = static_cast<std::uint8_t>(cursor_ + columns);
	} else if (pressed(p, Action::Down) && buttons()) {
		// Under the last row: EXIT under the party; PARTY POKéMON under the box's left half, CLOSE under its right.
		cursor_ = inParty() ? static_cast<std::uint8_t>(kPartyLimit)
							: static_cast<std::uint8_t>(col < kBoxColumns / 2 ? kPartyButton : kCloseButton);
	} else if (!inParty() && (pressed(p, Action::L) || pressed(p, Action::R))) {
		const std::size_t by = pressed(p, Action::R) ? 1 : kBoxCount - 1;
		showBox(static_cast<std::uint8_t>((shown_.box + by) % kBoxCount));
	}
}

void BoxScreen::moveOnButtons(const input::Actions &p) {
	const BoxButton b = *button();
	if (pressed(p, Action::Up) && b == BoxButton::Title) {
		cursor_ = kPartyButton;
	} else if (pressed(p, Action::Up)) {
		cursor_ = static_cast<std::uint8_t>(b == BoxButton::Exit	? kPartyLimit - kPartyColumns
											: b == BoxButton::Party ? kBoxSlots - kBoxColumns
																	: kBoxSlots - 1);
	} else if (pressed(p, Action::Down) && mode_ == BoxMode::Compare && b != BoxButton::Exit) {
		cursor_ = kTitle;
	} else if (b == BoxButton::Title && (pressed(p, Action::Left) || pressed(p, Action::Right) ||
										  pressed(p, Action::L) || pressed(p, Action::R))) {
		const bool on = pressed(p, Action::Right) || pressed(p, Action::R);
		showBox(static_cast<std::uint8_t>((shown_.box + (on ? 1 : kBoxCount - 1)) % kBoxCount));
	} else if ((b == BoxButton::Party || b == BoxButton::Close) &&
			   (pressed(p, Action::Left) || pressed(p, Action::Right))) {
		cursor_ = b == BoxButton::Party ? kCloseButton : kPartyButton;
	}
}

void BoxScreen::press(BoxButton b) {
	switch (b) {
	case BoxButton::Party:
		inParty_ = true;
		cursor_ = 0;
		break;
	case BoxButton::Exit:
		inParty_ = false;
		cursor_ = 0;
		break;
	case BoxButton::Close:
		leave();
		break;
	case BoxButton::Title:
		openMenu();
		break;
	}
}

void BoxScreen::leave() {
	if (shown_.hand != 0) {
		ask(kStowAskMessage, Question::StowHand);
	} else {
		ask(kContinueMessage, Question::Continue);
	}
}

void BoxScreen::askItem(sim::boxes::ItemAsk a) {
	request_ = BoxRequest{.ask = BoxAsk::Item, .index = index(), .fromParty = inParty_, .item = a};
	waiting_ = true;
}

void BoxScreen::take() { askItem(sim::boxes::ItemAsk::Take); }
void BoxScreen::give() { askItem(sim::boxes::ItemAsk::Give); }
void BoxScreen::swap() { askItem(sim::boxes::ItemAsk::Switch); }
void BoxScreen::stow() { ask(kStowAskMessage, Question::Stow); }

void BoxScreen::hold() { held_ = BoxHeld{index(), inParty_}; }

void BoxScreen::place() {
	const std::uint16_t to =
		inParty_ ? static_cast<std::uint16_t>(std::min<std::size_t>(cursor_, shown_.party.size())) : index();
	request_ = BoxRequest{BoxAsk::Place, held_->index, 0, held_->fromParty, to, inParty_};
	waiting_ = true;
}

void BoxScreen::openMenu() {
	menu_.clear();
	for (const Entry &e : entries()) {
		menu_.push_back(e.entry);
	}
	menuCursor_ = 0;
	if (button() == BoxButton::Title) {
		message_ = kTitleMessage;
	} else if (mode_ != BoxMode::Items) {
		message_ = kPickMessage;
	} else {
		message_ = shown_.hand != 0 || pokemon()->item != 0 ? kItemMessage : kNoItemMessage;
	}
}

void BoxScreen::stepMenu(const input::Actions &p) {
	if (pressed(p, Action::Up) && menuCursor_ > 0) {
		--menuCursor_;
	} else if (pressed(p, Action::Down) && menuCursor_ + 1u < menu_.size()) {
		++menuCursor_;
	} else if (pressed(p, Action::Cancel)) {
		cancel();
	} else if (pressed(p, Action::Confirm)) {
		const auto pick = entries().at(menuCursor_).pick;
		menu_.clear();
		message_.reset();
		(this->*pick)();
	}
}

void BoxScreen::store() {
	choosing_ = shown_.box;
	message_ = kChooseBoxMessage;
}

void BoxScreen::jump() {
	jumping_ = true;
	choosing_ = shown_.box;
	message_ = kJumpMessage;
}

void BoxScreen::showBox(std::uint8_t box) {
	shown_.box = box;
	request_ = BoxRequest{.ask = BoxAsk::Show, .box = box};
	waiting_ = true;
}

void BoxScreen::stepChooser(const input::Actions &p) {
	// JUMP's chooser also takes L and R (tools/harness/box_title.py, the explainer's reading of the pad).
	const bool right = pressed(p, Action::Right) || (jumping_ && pressed(p, Action::R));
	const bool left = pressed(p, Action::Left) || (jumping_ && pressed(p, Action::L));
	if (left || right) {
		const std::size_t by = right ? 1 : kBoxCount - 1;
		choosing_ = static_cast<std::uint8_t>((*choosing_ + by) % kBoxCount);
	} else if (pressed(p, Action::Cancel)) {
		choosing_.reset();
		message_.reset();
		jumping_ = false;
	} else if (jumping_ && pressed(p, Action::Confirm)) {
		const std::uint8_t box = *choosing_;
		choosing_.reset();
		message_.reset();
		jumping_ = false;
		if (box != shown_.box) {
			showBox(box);  // the box already shown only closes the chooser
		}
	} else if (pressed(p, Action::Confirm)) {
		request_ = BoxRequest{BoxAsk::Deposit, cursor_, *choosing_, true};
		choosing_.reset();
		message_.reset();
		waiting_ = true;
	}
}

void BoxScreen::withdraw() {
	request_ = BoxRequest{BoxAsk::Withdraw, static_cast<std::uint16_t>(shown_.box * kBoxSlots + cursor_), 0, false};
	waiting_ = true;
}

void BoxScreen::release() { ask(kReleaseAskMessage, Question::Release); }

void BoxScreen::cancel() {
	menu_.clear();
	message_.reset();
}

void BoxScreen::ask(std::uint8_t message, Question q) {
	message_ = message;
	question_ = q;
	answerCursor_ = kYes;
}

void BoxScreen::stepAsking(const input::Actions &p) {
	if (pressed(p, Action::Up) || pressed(p, Action::Down)) {
		answerCursor_ = *answerCursor_ == kYes ? kNo : kYes;
		return;
	}
	const bool no = pressed(p, Action::Cancel) || (pressed(p, Action::Confirm) && *answerCursor_ == kNo);
	if (!no && !pressed(p, Action::Confirm)) {
		return;
	}
	answerCursor_.reset();
	message_.reset();
	if (question_ == Question::Continue) {
		ended_ = no;  // YES goes on, NO closes the app
	} else if (no) {
		return;
	} else if (question_ == Question::Release) {
		request_ = BoxRequest{BoxAsk::Release, index(), 0, inParty()};
		waiting_ = true;
	} else if (question_ == Question::Stow) {
		askItem(sim::boxes::ItemAsk::Stow);
	} else {
		request_ = BoxRequest{.ask = BoxAsk::StowHand};
		waiting_ = true;
	}
}

std::optional<BoxRequest> BoxScreen::request() {
	asked_ = request_;
	return std::exchange(request_, std::nullopt);
}

void BoxScreen::answer(std::optional<sim::boxes::Refusal> refused, BoxesShown now) {
	waiting_ = false;
	held_.reset();  // placed, or refused and put back
	const std::uint8_t box = shown_.box;
	shown_ = std::move(now);
	shown_.box = box;
	const bool stowed = asked_ && (asked_->ask == BoxAsk::StowHand ||
								   (asked_->ask == BoxAsk::Item && asked_->item == sim::boxes::ItemAsk::Stow));
	if (refused) {
		message_ = messageOf(*refused);
	} else if (stowed) {
		message_ = kStowedMessage;
	}
	if (inParty() && !button() && cursor_ >= shown_.party.size() && !buttons()) {
		cursor_ = static_cast<std::uint8_t>(shown_.party.empty() ? 0 : shown_.party.size() - 1);
	}
}

}  // namespace pt::apps
