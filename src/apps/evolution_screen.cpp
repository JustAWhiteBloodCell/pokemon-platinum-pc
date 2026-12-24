#include "apps/evolution_screen.h"

#include <algorithm>
#include <utility>

namespace pt::apps {

namespace {

using input::Action;

// Frames after the first line's page is turned (evolution.md, The scene): the cries, the music, the bars, the sounds
// and B's window. The game waits for the old species' cry; these are for 387's, as the run measured them.
constexpr std::uint32_t kOldCry = 34, kChangeMusic = 68, kBarsClose = 70, kWhitens = 109, kTurns = 188, kStopsFrom = 190,
						kStopsTo = 582, kStays = 590, kColoursBack = 650, kNewCry = 824, kEvolvedLine = 847;
constexpr std::uint16_t kVictoryMusic = 1127, kEvolutionMusic = 1141;
constexpr std::uint16_t kWhitenSound = 1529, kTurnSound = 1530, kStaySound = 1531, kBackSound = 1532;
constexpr std::uint16_t kPickSound = 1501, kForgetSound = 1510;
struct Heard {
	std::uint32_t frame;
	std::uint16_t sound;
};
constexpr std::array kSounds{Heard{kWhitens, kWhitenSound}, Heard{kTurns, kTurnSound}, Heard{kStays, kStaySound},
							 Heard{kColoursBack, kBackSound}};
// The scene moves every second frame.
constexpr std::uint32_t kUpdate = 2;
// The bars: rows an update, and the rows each covers when closed.
constexpr std::uint32_t kBarStep = 2, kBarRows = 40;
// The frames a 16th of white takes: over the two as it comes and goes, and over the backdrop.
constexpr std::uint32_t kWhitenLevel = 10, kColourLevel = 8, kBackLevel = 3;
constexpr std::uint8_t kFull = 16;
// The turns: 256ths an update, doubled each time the old species is back at full size, up to a most.
constexpr std::uint32_t kFirstRate = 8, kMostRate = 64;
// After B: the old species' cry, and the line.
constexpr std::uint32_t kStoppedCry = 48, kStoppedLine = 70;
// A line that waits for no press stays this long; the fades from and to black take a 16th each two frames.
constexpr std::uint32_t kLineStays = 30, kBlackLevel = 2;

std::uint8_t levels(std::uint32_t frames, std::uint32_t each) {
	return static_cast<std::uint8_t>(std::min<std::uint32_t>(frames / each, kFull));
}

// The old species' size after `updates` of the turns.
std::uint16_t turnedSize(std::uint32_t updates) {
	for (std::uint32_t rate = kFirstRate;; rate = std::min(rate * 2, kMostRate)) {
		const std::uint32_t half = kFullSize / rate;
		if (updates < half) {
			return static_cast<std::uint16_t>(kFullSize - updates * rate);
		}
		if (updates < 2 * half) {
			return static_cast<std::uint16_t>((updates - half) * rate);
		}
		updates -= 2 * half;
	}
}

// Whether the message's text ends at a wait for a press.
bool endsAtPress(const formats::Message &message) {
	return !message.tokens.empty() && message.tokens.back().kind == formats::Token::Kind::Layout &&
		   (message.tokens.back().code == formats::text::pageWait || message.tokens.back().code == formats::text::scrollWait);
}

}  // namespace

EvolutionShot evolutionShotAt(std::uint32_t frame) {
	EvolutionShot shot;
	if (frame >= kBarsClose) {
		const std::uint32_t in = (frame - kBarsClose) / kUpdate * kBarStep;
		const std::uint32_t back = frame < kStays ? 0 : (frame - kStays) / kUpdate * kBarStep;
		shot.bars = static_cast<std::uint8_t>(std::min(in, kBarRows) - std::min(back, kBarRows));
	}
	if (frame >= kWhitens) {
		shot.white = levels(frame - kWhitens, kWhitenLevel);
	}
	if (frame >= kTurns) {
		shot.oldSize = turnedSize((frame - kTurns) / kUpdate);
	}
	if (frame >= kStays) {
		shot.oldSize = 0;
		shot.white = kFull;
		shot.backWhite = levels(frame - kStays, kBackLevel);
	}
	if (frame >= kColoursBack) {
		shot.white = static_cast<std::uint8_t>(kFull - levels(frame - kColoursBack, kColourLevel));
		shot.backWhite = static_cast<std::uint8_t>(kFull - levels(frame - kColoursBack, kBackLevel));
	}
	shot.newSize = static_cast<std::uint16_t>(kFullSize - shot.oldSize);
	return shot;
}

bool evolutionStops(std::uint32_t frame) { return frame >= kStopsFrom && frame <= kStopsTo; }

EvolutionScreen::EvolutionScreen(EvolutionSetup setup) : setup_(std::move(setup)) {
	setup_.letterFrames = std::max<std::uint8_t>(setup_.letterFrames, 1);
	buffers_[0] = setup_.name;
	buffers_[1] = setup_.newSpecies;
	if (setup_.changed) {
		// No line of its own: the last one stays while the moves go on.
		line_ = EvolutionLine::Evolved;
		phase_ = Phase::Waiting;
		return;
	}
	music_ = kVictoryMusic;
	show(EvolutionLine::What, Phase::Opening);
}

const formats::Message &EvolutionScreen::textOf(EvolutionLine line) const {
	return setup_.lines.at(static_cast<std::size_t>(std::ranges::find(kEvolutionLines, line) - kEvolutionLines.begin()));
}

void EvolutionScreen::show(EvolutionLine line, Phase phase) {
	line_ = line;
	phase_ = phase;
	since_ = out_ = 0;
	box_ = MessageBox{};
	box_.buffers = buffers_;
	box_.pages = pagesOf(textOf(line));
	box_.breaks = lineBreaksOf(textOf(line), 0, buffers_);
}

bool EvolutionScreen::told(const input::Actions &pressed, const input::Actions &held) {
	const bool press = input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel);
	if (!box_.printed() || box_.scroll > 0) {
		printFrame(box_, setup_.letterFrames, input::has(held, Action::Confirm) || input::has(held, Action::Cancel), press);
		return false;
	}
	if (box_.page + 1 < box_.pages) {
		if (press) {
			sounds_.push_back(kPageSound);
			++box_.page;
			box_.letters = 0;
			box_.first = true;
			box_.wait = 1;
			box_.breaks = lineBreaksOf(text(), box_.page, buffers_);
			box_.scroll = scrollsIn(text(), box_.page) ? kScrollFrames : 0;
		}
		return false;
	}
	if (endsAtPress(text())) {
		if (press) {
			sounds_.push_back(kPageSound);
		}
		return press;
	}
	return ++out_ > kLineStays;
}

void EvolutionScreen::step(const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	ask_.reset();
	oldCries_ = newCries_ = false;
	++frame_;
	switch (phase_) {
	case Phase::Opening:
		if (told(pressed, held)) {
			show(EvolutionLine::Evolving, Phase::Changing);
		}
		return;
	case Phase::Changing: stepChange(pressed, held); return;
	case Phase::Stopping: stepStopping(); return;
	case Phase::Telling:
		if (told(pressed, held)) {
			next();
		}
		return;
	case Phase::Asking: stepAnswer(pressed); return;
	case Phase::Picking: stepPick(pressed); return;
	case Phase::Waiting: nextMove(); return;
	case Phase::Closing:
		if (++since_ == kFull * kBlackLevel) {
			ask_ = EvolutionAsk{.kind = end_};
			music_.reset();
		}
		return;
	}
}

void EvolutionScreen::stepChange(const input::Actions &pressed, const input::Actions &held) {
	++since_;
	(void)told({}, held);
	if (setup_.stoppable && input::has(pressed, Action::Cancel) && evolutionStops(since_)) {
		stopped_ = evolutionShotAt(since_);
		phase_ = Phase::Stopping;
		since_ = 0;
		music_.reset();
		return;
	}
	oldCries_ = since_ == kOldCry;
	newCries_ = since_ == kNewCry;
	if (since_ == kChangeMusic) {
		music_ = kEvolutionMusic;
	}
	for (const Heard &h : kSounds) {
		if (h.frame == since_) {
			sounds_.push_back(h.sound);
		}
	}
	if (since_ == kEvolvedLine) {
		ask_ = EvolutionAsk{.kind = EvolutionAsk::Kind::Change};
		show(EvolutionLine::Evolved, Phase::Telling);
	}
}

void EvolutionScreen::stepStopping() {
	++since_;
	oldCries_ = since_ == kStoppedCry;
	if (since_ == kStoppedLine) {
		stopped_ = EvolutionShot{};
		show(EvolutionLine::Stopped, Phase::Telling);
	}
}

// What follows each line that has been read.
void EvolutionScreen::next() {
	using enum EvolutionLine;
	switch (line_) {
	case Stopped: close(EvolutionAsk::Kind::Stop); return;
	case WantsMove: show(KnowsFour, Phase::Telling); return;
	case KnowsFour: show(DeleteAsk, Phase::Telling); return;
	case DeleteAsk:
	case GiveUpAsk:
		answer_ = 0;
		phase_ = Phase::Asking;
		return;
	case Which:
		row_ = 0;
		phase_ = Phase::Picking;
		return;
	case Poof:
		buffers_[1] = move_->known.at(*slot_);
		show(Forgot, Phase::Telling);
		return;
	case Forgot: show(And, Phase::Telling); return;
	case And:
		buffers_[1] = move_->name;
		ask_ = EvolutionAsk{.kind = EvolutionAsk::Kind::Answer, .slot = slot_};
		show(LearntAfter, Phase::Telling);
		return;
	case What:
	case Evolving:
	case Evolved:
	case Learnt:
	case NotLearnt:
	case LearntAfter: nextMove(); return;
	}
}

void EvolutionScreen::nextMove() {
	phase_ = Phase::Waiting;
	ask_ = EvolutionAsk{.kind = EvolutionAsk::Kind::Move};
}

void EvolutionScreen::offered(std::optional<EvolutionMove> move) {
	move_ = std::move(move);
	if (!move_) {
		close(EvolutionAsk::Kind::End);
		return;
	}
	buffers_[1] = move_->name;
	show(move_->learnt ? EvolutionLine::Learnt : EvolutionLine::WantsMove, Phase::Telling);
}

void EvolutionScreen::stepAnswer(const input::Actions &pressed) {
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		answer_ = static_cast<std::uint8_t>(*answer_ ^ 1);
		sounds_.push_back(kPageSound);
	}
	const bool cancelled = input::has(pressed, Action::Cancel);
	if (!cancelled && !input::has(pressed, Action::Confirm)) {
		return;
	}
	const bool yes = !cancelled && *answer_ == 0;
	sounds_.push_back(kPageSound);
	answer_.reset();
	if (line_ == EvolutionLine::DeleteAsk) {
		show(yes ? EvolutionLine::Which : EvolutionLine::GiveUpAsk, Phase::Telling);
	} else if (yes) {
		ask_ = EvolutionAsk{.kind = EvolutionAsk::Kind::Answer};
		show(EvolutionLine::NotLearnt, Phase::Telling);
	} else {
		show(EvolutionLine::WantsMove, Phase::Telling);
	}
}

void EvolutionScreen::stepPick(const input::Actions &pressed) {
	const std::uint8_t before = *row_;
	if (input::has(pressed, Action::Up) && before > 0) {
		row_ = static_cast<std::uint8_t>(before - 1);
	} else if (input::has(pressed, Action::Down) && before + 1u < kEvolutionRows) {
		row_ = static_cast<std::uint8_t>(before + 1);
	}
	if (row_ != before) {
		sounds_.push_back(kPageSound);
	}
	const bool cancelled = input::has(pressed, Action::Cancel);
	if (!cancelled && !input::has(pressed, Action::Confirm)) {
		return;
	}
	sounds_.push_back(kPickSound);
	if (cancelled || *row_ == kEvolutionMoves) {
		row_.reset();
		show(EvolutionLine::GiveUpAsk, Phase::Telling);
	} else if (!move_->hidden.at(*row_)) {
		slot_ = std::exchange(row_, std::nullopt);
		sounds_.push_back(kForgetSound);
		show(EvolutionLine::Poof, Phase::Telling);
	}
}

void EvolutionScreen::close(EvolutionAsk::Kind end) {
	end_ = end;
	phase_ = Phase::Closing;
	since_ = 0;
}

EvolutionShot EvolutionScreen::shot() const {
	EvolutionShot shot;
	switch (phase_) {
	case Phase::Opening: break;
	case Phase::Changing: shot = evolutionShotAt(since_); break;
	case Phase::Stopping:
		// The old species at once, its white and the backdrop's going.
		shot.white = static_cast<std::uint8_t>(stopped_.white - std::min(stopped_.white, levels(since_, kBackLevel)));
		break;
	default:
		if (line_ != EvolutionLine::Stopped) {
			shot.oldSize = 0;
			shot.newSize = kFullSize;
		}
	}
	const std::uint8_t in = static_cast<std::uint8_t>(kFull - levels(frame_, kBlackLevel));
	shot.black = phase_ == Phase::Closing ? levels(since_, kBlackLevel) : in;
	return shot;
}

}  // namespace pt::apps
