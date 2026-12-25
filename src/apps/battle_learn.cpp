#include "apps/battle_learn.h"

#include <utility>

namespace pt::apps {

namespace {

using input::Action;

void show(MoveQuestion &q, LearnLine line) {
	q.line = line;
	q.page = 0;
	q.frame = 0;
}

// What follows a line that has been read.
void next(MoveQuestion &q) {
	using enum LearnLine;
	switch (q.line) {
	case WantsMove: show(q, KnowsFour); return;
	case KnowsFour: show(q, DeleteAsk); return;
	case DeleteAsk:
	case GiveUpAsk: q.answer = 0; return;
	case Which: q.row = 0; return;
	case StopTrying: show(q, GiveUpAsk); return;
	case Poof: show(q, Forgot); return;
	case Forgot: show(q, And); return;
	case And:
		q.answered = q.slot;
		show(q, Learnt);
		return;
	case NotLearnt:
	case Learnt: q.done = true; return;
	}
}

void stepAnswer(MoveQuestion &q, const input::Actions &pressed) {
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		q.answer = static_cast<std::uint8_t>(*q.answer ^ 1);
	}
	const bool cancelled = input::has(pressed, Action::Cancel);
	if (!cancelled && !input::has(pressed, Action::Confirm)) {
		return;
	}
	const bool yes = !cancelled && *q.answer == 0;
	q.answer.reset();
	if (q.line == LearnLine::DeleteAsk) {
		show(q, yes ? LearnLine::Which : LearnLine::StopTrying);
	} else if (yes) {
		q.answered = std::optional<std::uint8_t>{};
		show(q, LearnLine::NotLearnt);
	} else {
		show(q, LearnLine::WantsMove);
	}
}

void stepPick(MoveQuestion &q, const input::Actions &pressed) {
	std::uint8_t &row = *q.row;
	if (input::has(pressed, Action::Up) && row > 0) {
		--row;
	} else if (input::has(pressed, Action::Down) && row + 1u < kLearnRows) {
		++row;
	}
	const bool cancelled = input::has(pressed, Action::Cancel);
	if (!cancelled && (!input::has(pressed, Action::Confirm) || q.hidden[row])) {
		return;
	}
	const std::uint8_t picked = *std::exchange(q.row, std::nullopt);
	if (cancelled || picked == kLearnMoves) {
		show(q, LearnLine::StopTrying);
	} else {
		q.slot = picked;
		show(q, LearnLine::Poof);
	}
}

}  // namespace

void stepLearn(MoveQuestion &question, const input::Actions &pressed, std::uint16_t pages, LearnTime time) {
	question.answered.reset();
	if (question.answer) {
		stepAnswer(question, pressed);
		return;
	}
	if (question.row) {
		stepPick(question, pressed);
		return;
	}
	const bool press = input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel);
	const bool read = (press && question.frame >= time.out) || ++question.frame >= time.frames;
	if (!read) {
		return;
	}
	question.frame = 0;
	if (question.page + 1 < pages) {
		++question.page;
	} else {
		next(question);
	}
}

MessageBuffers learnBuffers(const MoveQuestion &question) {
	MessageBuffers out;
	out[0] = question.name;
	out[1] = question.line == LearnLine::Forgot && question.slot ? question.known.at(*question.slot) : question.move;
	return out;
}

MessageBuffers learnButtonBuffers(const MoveQuestion &question) {
	MessageBuffers out;
	out[0] = question.move;
	return out;
}

}  // namespace pt::apps
