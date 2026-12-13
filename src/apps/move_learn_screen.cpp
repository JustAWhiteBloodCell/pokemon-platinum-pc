#include "apps/move_learn_screen.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

// The frames after 548 (tools/harness/menu_move_learn.py; field-menus.md, The move-learning screen): the field until
// the screen goes black, the fade in by two frames a step, the list taking keys once it is done; YES/NO opens this
// long after a question's last letter, and the fade to black starts this long after the press that ends the screen.
constexpr std::uint32_t kBlackFrame = 8, kFadeInFrame = 37, kFadeStepFrames = 2, kAskAfter = 8, kCloseAfter = 9;
constexpr std::array<std::uint8_t, 6> kFadeIn{13, 10, 8, 5, 2, 0};
constexpr std::array<std::uint8_t, 6> kFadeOut{2, 5, 7, 10, 13, 16};
constexpr std::uint32_t kListFrame = kFadeInFrame + kFadeStepFrames * (kFadeIn.size() - 1);
constexpr std::uint8_t kFullBlack = 16;
// The buffers a message fills (the explainer's reading of the screen's routine, `likely`).
constexpr std::size_t kNameBuffer = 0, kMoveBuffer = 1, kPlayerBuffer = 2;

bool pressedAny(const input::Actions &pressed, input::Action a) { return input::has(pressed, a); }

}  // namespace

const std::array<MoveLearnScreen::Answers, 5> MoveLearnScreen::kAnswers{{
	{&MoveLearnScreen::learnYes, &MoveLearnScreen::toList},
	{&MoveLearnScreen::stopYes, &MoveLearnScreen::toList},
	{&MoveLearnScreen::forgetYes, &MoveLearnScreen::forgetNo},
	{&MoveLearnScreen::giveUpYes, &MoveLearnScreen::giveUpNo},
	{&MoveLearnScreen::forgetThatYes, &MoveLearnScreen::forgetYes},
}};

MoveLearnScreen::MoveLearnScreen(MoveLearnSetup setup) : setup_(std::move(setup)) {
	setup_.letterFrames = std::max<std::uint8_t>(setup_.letterFrames, 1);
	fill(LearnMessage::Prompt);
}

std::optional<std::uint16_t> MoveLearnScreen::moveShown() const {
	return row_ < setup_.moves.size() ? std::optional(setup_.moves[row_]) : std::nullopt;
}

const formats::Message &MoveLearnScreen::text() const { return setup_.messages.at(static_cast<std::size_t>(message_)); }

std::size_t MoveLearnScreen::knownCount() const {
	return static_cast<std::size_t>(std::ranges::find(setup_.known, 0) - setup_.known.begin());
}

void MoveLearnScreen::fill(LearnMessage m) {
	buffers_ = {};
	buffers_[kNameBuffer] = setup_.nickname;
	buffers_[kPlayerBuffer] = setup_.player;
	const bool forgotten = m == LearnMessage::Forgot || m == LearnMessage::ForgetThat;
	if (forgotten && slot_ && *slot_ < kKnownMoves) {
		buffers_[m == LearnMessage::ForgetThat ? kNameBuffer : kMoveBuffer] = setup_.knownNames[*slot_];
	} else if (row_ < setup_.moveNames.size()) {
		buffers_[kMoveBuffer] = setup_.moveNames[row_];
	}
}

bool MoveLearnScreen::waiting() const {
	if (phase_ != Phase::Printing || !box_.printed()) {
		return false;
	}
	const auto &tokens = text().tokens;
	const bool endsWaiting = !tokens.empty() && tokens.back().kind == formats::Token::Kind::Layout &&
							 tokens.back().code == formats::text::pageWait;
	return box_.page + 1 < box_.pages || endsWaiting;
}

std::uint8_t MoveLearnScreen::black() const {
	if (phase_ == Phase::Closing) {
		if (frame_ < at_ + kCloseAfter) {
			return 0;
		}
		const std::size_t step = (frame_ - at_ - kCloseAfter) / kFadeStepFrames;
		return kFadeOut[std::min(step, kFadeOut.size() - 1)];
	}
	if (frame_ < kFadeInFrame) {
		return kFullBlack;
	}
	const std::size_t step = (frame_ - kFadeInFrame) / kFadeStepFrames;
	return kFadeIn[std::min(step, kFadeIn.size() - 1)];
}

bool MoveLearnScreen::fieldShown() const { return frame_ < kBlackFrame; }

bool MoveLearnScreen::ended() const {
	return phase_ == Phase::Closing && frame_ >= at_ + kCloseAfter + kFadeStepFrames * (kFadeOut.size() - 1);
}

void MoveLearnScreen::show(LearnMessage m, Then then, LearnQuestion asked) {
	phase_ = Phase::Printing;
	answerCursor_.reset();
	message_ = m;
	then_ = then;
	question_ = asked;
	fill(m);
	box_ = MessageBox{};
	box_.pages = pagesOf(text());
	box_.breaks = lineBreaksOf(text(), 0, buffers_);
	// The first letter prints on the press's frame (tools/harness/menu_move_learn.py: the second follows 2 frames
	// after the first is shown, then one each `letterFrames`).
	printFrame(box_, setup_.letterFrames, false);
	printedAt_ = frame_;
}

void MoveLearnScreen::toList() {
	phase_ = Phase::List;
	message_ = LearnMessage::Prompt;
	answerCursor_.reset();
	fill(LearnMessage::Prompt);
}

void MoveLearnScreen::ask() {
	phase_ = Phase::Asking;
	answerCursor_ = 0;
}

void MoveLearnScreen::close() {
	phase_ = Phase::Closing;
	at_ = frame_;
	answerCursor_.reset();
}

void MoveLearnScreen::printed() {
	switch (then_) {
	case Then::Ask:
		ask();
		break;
	case Then::Learn:
		learnt_ = slot_;
		close();
		break;
	case Then::ShowLearntAfter:
		show(LearnMessage::LearntAfter, Then::Learn);
		break;
	case Then::Close:
		close();
		break;
	}
}

void MoveLearnScreen::learnYes() {
	slot_ = static_cast<std::uint8_t>(knownCount());
	show(LearnMessage::Learnt, Then::Learn);
}

void MoveLearnScreen::stopYes() { close(); }

void MoveLearnScreen::forgetYes() {
	phase_ = Phase::Forgetting;
	answerCursor_.reset();
}

void MoveLearnScreen::forgetNo() { show(LearnMessage::GiveUp, Then::Ask, LearnQuestion::GiveUp); }

void MoveLearnScreen::giveUpYes() { show(LearnMessage::NotLearnt, Then::Close); }

void MoveLearnScreen::giveUpNo() { show(LearnMessage::Full, Then::Ask, LearnQuestion::Forget); }

void MoveLearnScreen::forgetThatYes() { show(LearnMessage::Forgot, Then::ShowLearntAfter); }

void MoveLearnScreen::forget(std::optional<std::uint8_t> slot) {
	if (phase_ != Phase::Forgetting) {
		return;
	}
	if (slot && *slot < kKnownMoves) {
		slot_ = slot;
		show(LearnMessage::ForgetThat, Then::Ask, LearnQuestion::ForgetThat);
	} else {
		slot_.reset();
		show(LearnMessage::GiveUp, Then::Ask, LearnQuestion::GiveUp);
	}
}

void MoveLearnScreen::stepList(const input::Actions &pressed) {
	using input::Action;
	const std::size_t rows = setup_.moves.size() + 1;
	if (pressedAny(pressed, Action::Left) || pressedAny(pressed, Action::Right)) {
		page_ = page_ == MoveLearnPage::Battle ? MoveLearnPage::Contest : MoveLearnPage::Battle;
		sounds_.push_back(kMoveLearnSound);
		return;
	}
	const std::size_t before = row_;
	if (pressedAny(pressed, Action::Up) && row_ > 0) {
		--row_;
	} else if (pressedAny(pressed, Action::Down) && row_ + 1 < rows) {
		++row_;
	}
	if (row_ != before) {
		scroll_ = std::clamp(scroll_, row_ + 1 > kMoveLearnRows ? row_ + 1 - kMoveLearnRows : 0, row_);
		sounds_.push_back(kMoveLearnSound);
		return;
	}
	const bool cancel = pressedAny(pressed, Action::Cancel) || (pressedAny(pressed, Action::Confirm) && !moveShown());
	if (cancel) {
		sounds_.push_back(kMoveLearnSound);
		show(LearnMessage::StopTeaching, Then::Ask, LearnQuestion::Stop);
	} else if (pressedAny(pressed, Action::Confirm)) {
		sounds_.push_back(kMoveLearnSound);
		if (knownCount() < kKnownMoves) {
			show(LearnMessage::TeachIt, Then::Ask, LearnQuestion::Learn);
		} else {
			show(LearnMessage::Full, Then::Ask, LearnQuestion::Forget);
		}
	}
}

void MoveLearnScreen::stepAsking(const input::Actions &pressed) {
	using input::Action;
	if (pressedAny(pressed, Action::Up) || pressedAny(pressed, Action::Down)) {
		answerCursor_ = static_cast<std::uint8_t>(*answerCursor_ ^ 1);
	}
	const bool no = pressedAny(pressed, Action::Cancel);
	if (no || pressedAny(pressed, Action::Confirm)) {
		sounds_.push_back(kMoveLearnAnswerSound);
		const Answers &a = kAnswers[static_cast<std::size_t>(question_)];
		(this->*(!no && *answerCursor_ == 0 ? a.yes : a.no))();
	}
}

void MoveLearnScreen::stepPrinting(const input::Actions &pressed, const input::Actions &held) {
	using input::Action;
	const bool press = pressedAny(pressed, Action::Confirm) || pressedAny(pressed, Action::Cancel);
	if (!box_.printed()) {
		if (box_.held) {
			box_.sped = 0;
		}
		printFrame(box_, setup_.letterFrames, input::has(held, Action::Confirm) || input::has(held, Action::Cancel));
		printedAt_ = frame_;
		return;
	}
	if (waiting()) {
		if (!press) {
			return;
		}
		sounds_.push_back(kMoveLearnAnswerSound);
		if (box_.page + 1 < box_.pages) {
			++box_.page;
			box_.letters = 0;
			box_.first = true;
			box_.wait = 1;
			box_.breaks = lineBreaksOf(text(), box_.page, buffers_);
			return;
		}
		printed();
		return;
	}
	if (then_ != Then::Ask || frame_ >= printedAt_ + kAskAfter) {
		printed();
	}
}

void MoveLearnScreen::step(const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	++frame_;
	spritesBrowsing_ = std::exchange(browsing_, phase_ == Phase::Opening || phase_ == Phase::List);
	switch (phase_) {
	case Phase::Opening:
		if (frame_ >= kListFrame) {
			phase_ = Phase::List;
		}
		break;
	case Phase::List:
		stepList(pressed);
		break;
	case Phase::Printing:
		stepPrinting(pressed, held);
		break;
	case Phase::Asking:
		stepAsking(pressed);
		break;
	case Phase::Forgetting:
	case Phase::Closing:
		break;
	}
}

}  // namespace pt::apps
