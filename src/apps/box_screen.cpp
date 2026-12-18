#include "apps/box_screen.h"

#include <utility>

namespace pt::apps {
namespace {

using input::Action;
using sim::boxes::kBoxCount;
using sim::boxes::kBoxSlots;

constexpr std::uint8_t kPartyColumns = 2, kBoxColumns = 6, kYes = 0, kNo = 1;

bool pressed(const input::Actions &p, Action a) { return input::has(p, a); }

// The message a refusal shows, if any.
std::optional<std::uint8_t> messageOf(sim::boxes::Refusal r) {
	if (r == sim::boxes::Refusal::OnlyMove) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(r);
}

}  // namespace

BoxScreen::BoxScreen(BoxMode mode, BoxesShown shown) : mode_(mode), shown_(std::move(shown)) {}

std::vector<BoxScreen::Entry> BoxScreen::entries() const {
	const Entry first = mode_ == BoxMode::Deposit ? Entry{BoxEntry::Store, &BoxScreen::store}
												  : Entry{BoxEntry::Withdraw, &BoxScreen::withdraw};
	return {first, {BoxEntry::Release, &BoxScreen::release}, {BoxEntry::Cancel, &BoxScreen::cancel}};
}

bool BoxScreen::picked() const {
	if (inParty()) {
		return cursor_ < shown_.party.size();
	}
	return shown_.slots[shown_.box * kBoxSlots + cursor_].has_value();
}

void BoxScreen::step(const input::Actions &p) {
	if (ended_ || waiting_) {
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
	} else if (pressed(p, Action::Confirm) && picked()) {
		openMenu();
	} else if (pressed(p, Action::Cancel)) {
		ask(kContinueMessage, Question::Continue);
	} else {
		moveCursor(p);
	}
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
	} else if (!inParty() && (pressed(p, Action::L) || pressed(p, Action::R))) {
		const std::size_t by = pressed(p, Action::R) ? 1 : kBoxCount - 1;
		shown_.box = static_cast<std::uint8_t>((shown_.box + by) % kBoxCount);
	}
}

void BoxScreen::openMenu() {
	menu_.clear();
	for (const Entry &e : entries()) {
		menu_.push_back(e.entry);
	}
	menuCursor_ = 0;
	message_ = kPickMessage;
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

void BoxScreen::stepChooser(const input::Actions &p) {
	if (pressed(p, Action::Left) || pressed(p, Action::Right)) {
		const std::size_t by = pressed(p, Action::Right) ? 1 : kBoxCount - 1;
		choosing_ = static_cast<std::uint8_t>((*choosing_ + by) % kBoxCount);
	} else if (pressed(p, Action::Cancel)) {
		choosing_.reset();
		message_.reset();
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
	} else if (!no) {
		const auto index = static_cast<std::uint16_t>(inParty() ? cursor_ : shown_.box * kBoxSlots + cursor_);
		request_ = BoxRequest{BoxAsk::Release, index, 0, inParty()};
		waiting_ = true;
	}
}

std::optional<BoxRequest> BoxScreen::request() { return std::exchange(request_, std::nullopt); }

void BoxScreen::answer(std::optional<sim::boxes::Refusal> refused, BoxesShown now) {
	waiting_ = false;
	const std::uint8_t box = shown_.box;
	shown_ = std::move(now);
	shown_.box = box;
	if (refused) {
		message_ = messageOf(*refused);
	}
	if (inParty() && cursor_ >= shown_.party.size()) {
		cursor_ = static_cast<std::uint8_t>(shown_.party.empty() ? 0 : shown_.party.size() - 1);
	}
}

}  // namespace pt::apps
