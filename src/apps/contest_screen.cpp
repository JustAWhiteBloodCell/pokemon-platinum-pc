#include "apps/contest_screen.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace pt::apps {

namespace {

namespace sc = sim::contest;
using input::Action;

constexpr std::uint8_t kPlayer = 0;
// A step's direction by the action pressed (contest_dance.h: 1-4 up, down, left, right).
constexpr std::array<std::pair<Action, std::uint8_t>, 4> kDirections{
	{{Action::Up, 1}, {Action::Down, 2}, {Action::Left, 3}, {Action::Right, 4}}};
constexpr std::uint8_t kMoveSlots = 4;

}  // namespace

ContestScreen::ContestScreen(sc::Stage stage) : stage_(std::move(stage)) {}

std::optional<ContestPlayed> ContestScreen::played() const {
	if (part_ != ContestPart::Over) {
		return std::nullopt;
	}
	return ContestPlayed{.play = play_};
}

// After Visual or a round's last step: the next round's first part, or the results.
void ContestScreen::afterRound() {
	switch (stage_.phase()) {
	case sc::StagePhase::Dance:
		part_ = ContestPart::DanceReady;
		break;
	case sc::StagePhase::Acting:
		part_ = ContestPart::ActingMove;
		moveSlot_ = 0;
		break;
	case sc::StagePhase::Done:
		part_ = ContestPart::Results;
		break;
	}
}

rom::Result<void> ContestScreen::step(const input::Actions &pressed) {
	const bool confirm = input::has(pressed, Action::Confirm);
	switch (part_) {
	case ContestPart::Visual:
	case ContestPart::DanceSeen:
	case ContestPart::ActingSeen:
		if (confirm) {
			afterRound();
		}
		break;
	case ContestPart::DanceReady:
		if (confirm) {
			return startPass();
		}
		break;
	case ContestPart::Dance:
		stepDance(pressed);
		if (passFrame_ >= stage_.tempo().roundFrames) {
			return endPass();
		}
		break;
	case ContestPart::ActingMove:
		stepMove(pressed);
		break;
	case ContestPart::ActingJudge:
		if (confirm) {
			return playTurn();
		}
		stepJudge(pressed);
		break;
	case ContestPart::Results:
		if (confirm) {
			part_ = ContestPart::Over;
		}
		break;
	case ContestPart::Over:
		break;
	}
	return {};
}

rom::Result<void> ContestScreen::startPass() {
	part_ = ContestPart::Dance;
	passFrame_ = 0;
	presses_.clear();
	computerSteps_.clear();
	if (stage_.lead() == kPlayer) {
		return {};
	}
	sc::Stage preview = stage_;
	auto steps = preview.playDancePass({});
	if (!steps) {
		return std::unexpected(steps.error());
	}
	std::ranges::copy_if(*steps, std::back_inserter(computerSteps_), [](const sc::dance::Step &s) { return s.entrant != kPlayer; });
	return {};
}

void ContestScreen::stepDance(const input::Actions &pressed) {
	for (const auto &[action, direction] : kDirections) {
		if (input::has(pressed, action)) {
			presses_.push_back({.entrant = kPlayer, .frame = passFrame_, .direction = direction});
			break;
		}
	}
	++passFrame_;
}

rom::Result<void> ContestScreen::endPass() {
	const std::uint8_t pass = stage_.dancePass();
	auto steps = stage_.playDancePass(presses_);
	if (!steps) {
		return std::unexpected(steps.error());
	}
	play_.dance[pass] = presses_;
	steps_ = std::move(*steps);
	part_ = ContestPart::DanceSeen;
	return {};
}

void ContestScreen::stepMove(const input::Actions &pressed) {
	const auto &moves = stage_.entrants()[kPlayer].moves;
	if (input::has(pressed, Action::Up) && moveSlot_ > 0) {
		--moveSlot_;
	} else if (input::has(pressed, Action::Down) && moveSlot_ + 1 < kMoveSlots && moves[moveSlot_ + 1].move != 0) {
		++moveSlot_;
	} else if (input::has(pressed, Action::Confirm) && moves[moveSlot_].move != 0 &&
			   stage_.mayShow(moves[moveSlot_].move)) {
		part_ = ContestPart::ActingJudge;
	}
}

void ContestScreen::stepJudge(const input::Actions &pressed) {
	if (input::has(pressed, Action::Cancel)) {
		part_ = ContestPart::ActingMove;
	} else if (input::has(pressed, Action::Left) && judge_ > 0) {
		--judge_;
	} else if (input::has(pressed, Action::Right) && judge_ + 1 < sc::acting::kJudges) {
		++judge_;
	}
}

rom::Result<void> ContestScreen::playTurn() {
	const sc::acting::Known &known = stage_.entrants()[kPlayer].moves[moveSlot_];
	const sc::acting::Choice choice{.move = known.move, .effect = known.effect, .kind = known.kind, .judge = judge_};
	const std::uint8_t turn = stage_.acting().turn;
	auto played = stage_.playActingTurn(choice);
	if (!played) {
		return std::unexpected(played.error());
	}
	play_.acting[turn] = choice;
	turn_ = std::move(*played);
	part_ = ContestPart::ActingSeen;
	return {};
}

}  // namespace pt::apps
