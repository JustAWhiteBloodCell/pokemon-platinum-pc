#include "apps/scratch_screen.h"

#include <algorithm>

namespace pt::apps {

namespace {

namespace cards = sim::scratch;
using input::Action;
using input::has;

struct Box {
	std::int32_t left, right, top, bottom;  // the first in, the last out
	[[nodiscard]] constexpr bool holds(ScratchPoint p) const {
		return p.x >= left && p.x < right && p.y >= top && p.y < bottom;
	}
};
constexpr std::array<Box, kStripCards> kStrip{{{0, 80, 42, 154}, {88, 138, 42, 154}, {144, 195, 42, 154}, {204, 254, 42, 154}}};
constexpr Box kNextButton{76, 180, 164, 191}, kLastButton{94, 164, 164, 191};
constexpr std::array<Box, 2> kAnswers{{{192, 240, 64, 96}, {192, 240, 104, 136}}};

constexpr std::uint8_t kSpotColumns = 3;
// Confirm held rubs the spot's middle as the harness's pen did: 3 pixels a frame along it, then 5 down.
constexpr std::int32_t kSweepAcross = 3, kSweepDown = 5, kSweepTop = 2;

std::uint8_t moved(std::uint8_t at, bool back, bool on, std::uint8_t count) {
	if (back && at > 0) {
		return static_cast<std::uint8_t>(at - 1);
	}
	return on && at + 1 < count ? static_cast<std::uint8_t>(at + 1) : at;
}

}  // namespace

std::uint32_t scratchFrames(ScratchStage stage) {
	switch (stage) {
	case ScratchStage::FadeIn:
		return 40;
	case ScratchStage::StripIn:
		return 70;
	case ScratchStage::Picked:
		return 52;
	case ScratchStage::CardIn:
		return 40;
	case ScratchStage::Panel:
		return 64;
	case ScratchStage::Won:
		return 128;
	case ScratchStage::Lost:
		return 186;
	case ScratchStage::CardOut:
		return 38;
	case ScratchStage::FadeOut:
		return 42;
	case ScratchStage::Picking:
	case ScratchStage::Scratching:
	case ScratchStage::Asking:
	case ScratchStage::Closed:
		return 0;
	}
	return 0;
}

std::optional<std::uint8_t> stripCardAt(ScratchPoint at) {
	const auto found = std::ranges::find_if(kStrip, [at](const Box &b) { return b.holds(at); });
	return found == kStrip.end() ? std::nullopt : std::optional(static_cast<std::uint8_t>(found - kStrip.begin()));
}

bool onScratchButton(ScratchPoint at, bool last) { return (last ? kLastButton : kNextButton).holds(at); }

std::optional<std::uint8_t> scratchAnswerAt(ScratchPoint at) {
	const auto found = std::ranges::find_if(kAnswers, [at](const Box &b) { return b.holds(at); });
	return found == kAnswers.end() ? std::nullopt : std::optional(static_cast<std::uint8_t>(found - kAnswers.begin()));
}

ScratchScreen::ScratchScreen(const cards::Items &items, std::uint32_t seed) : items_(items), rng_{seed} {}

void ScratchScreen::to(ScratchStage stage) {
	stage_ = stage;
	frames_ = 0;
}

void ScratchScreen::step(const input::Actions &pressed, const input::Actions &held, std::optional<ScratchPoint> pen,
						 bool tapped) {
	sounds_.clear();
	++frames_;
	released_ = released_ || !pen;
	padUsed_ = pressed.any() || (padUsed_ && !pen);
	switch (stage_) {
	case ScratchStage::Picking:
		pick(pressed, pen);
		return;
	case ScratchStage::Scratching:
		scratch(pressed, held, pen, tapped);
		return;
	case ScratchStage::Asking:
		ask(pressed, pen, tapped);
		return;
	case ScratchStage::Closed:
		return;
	default:
		timed();
		return;
	}
}

// The stages that last their time, and what each leads to.
void ScratchScreen::timed() {
	if (stage_ == ScratchStage::StripIn && frames_ == 1) {
		sounds_.push_back(kScratchSlideSound);
	}
	if (stage_ == ScratchStage::CardIn && frames_ == 1) {
		drawCard();
		sounds_.push_back(kScratchSlideSound);
	}
	if (stage_ == ScratchStage::Panel && frames_ == 1) {
		sounds_.push_back(kScratchPanelSound);
	}
	if (stage_ == ScratchStage::CardOut && frames_ == 1) {
		sounds_.push_back(kScratchSlideSound);
	}
	if (frames_ < scratchFrames(stage_)) {
		return;
	}
	switch (stage_) {
	case ScratchStage::FadeIn:
		to(ScratchStage::StripIn);
		return;
	case ScratchStage::StripIn:
		to(ScratchStage::Picking);
		return;
	case ScratchStage::Picked:
		if (++number_ < kScratchCards) {
			to(ScratchStage::StripIn);
		} else {
			number_ = 0;
			to(ScratchStage::CardIn);
		}
		return;
	case ScratchStage::CardIn:
		to(ScratchStage::Panel);
		return;
	case ScratchStage::Panel:
		to(ScratchStage::Scratching);
		return;
	case ScratchStage::Won:
	case ScratchStage::Lost:
		nextCard();
		return;
	case ScratchStage::CardOut:
		++number_;
		to(ScratchStage::CardIn);
		return;
	default:
		to(ScratchStage::Closed);
		return;
	}
}

void ScratchScreen::pick(const input::Actions &pressed, std::optional<ScratchPoint> pen) {
	stripCursor_ = moved(stripCursor_, has(pressed, Action::Left), has(pressed, Action::Right), kStripCards);
	std::optional<std::uint8_t> picked = pen ? stripCardAt(*pen) : std::nullopt;
	if (frames_ <= kScratchPass) {
		return;  // the game's first pass reads nothing
	}
	if (!picked && has(pressed, Action::Confirm)) {
		picked = stripCursor_;
	}
	if (picked) {
		stripCursor_ = picks_[number_] = *picked;
		sounds_.push_back(kScratchButtonSound);
		to(ScratchStage::Picked);
	}
}

void ScratchScreen::drawCard() {
	film_ = {};
	card_ = cards::make(items_, rng_);
	spotCursor_ = cards::kSpots / 2;
	swept_ = glowing_ = 0;
	released_ = true;
}

void ScratchScreen::scratch(const input::Actions &pressed, const input::Actions &held, std::optional<ScratchPoint> pen,
							bool tapped) {
	glowing_ += film_.count() + 1 == cards::kPicks ? 1U : 0U;
	const std::uint8_t before = spotCursor_;
	const auto column = moved(spotCursor_ % kSpotColumns, has(pressed, Action::Left), has(pressed, Action::Right), kSpotColumns);
	const auto row = moved(spotCursor_ / kSpotColumns, has(pressed, Action::Up), has(pressed, Action::Down), kSpotColumns);
	spotCursor_ = static_cast<std::uint8_t>(row * kSpotColumns + column);
	if (spotCursor_ != before) {
		swept_ = 0;
	}
	if (pen && released_) {
		rub(*pen);
	} else if (has(held, Action::Confirm)) {
		const cards::Area middle = cards::middleOf(spotCursor_);
		const std::int32_t along = static_cast<std::int32_t>(swept_) * kSweepAcross, across = middle.width - 1;
		rub({middle.x + along % across, middle.y + kSweepTop + along / across * kSweepDown % middle.height});
		++swept_;
	}
	if (stage_ != ScratchStage::Scratching) {
		return;  // the third spot ended the card
	}
	const bool button = tapped && pen && onScratchButton(*pen, number_ + 1 == kScratchCards);
	if (button || has(pressed, Action::Cancel)) {
		sounds_.push_back(kScratchButtonSound);
		answerCursor_ = 0;
		to(ScratchStage::Asking);
	}
}

void ScratchScreen::rub(ScratchPoint at) {
	const std::size_t counted = film_.count(), spot = cards::spotAt(at.x, at.y);
	(void)film_.rub(at.x, at.y);
	if (spot < cards::kSpots && film_.open(spot)) {
		sounds_.push_back(kScratchRubSound);
	}
	if (film_.count() == counted) {
		return;
	}
	sounds_.push_back(kScratchSpotSound);
	if (film_.count() < cards::kPicks) {
		return;
	}
	prizes_[number_] = cards::won(card_, film_.shown());
	const bool won = prizes_[number_].count > 0;
	sounds_.push_back(won ? kScratchWonSound : kScratchLostSound);
	to(won ? ScratchStage::Won : ScratchStage::Lost);
}

void ScratchScreen::ask(const input::Actions &pressed, std::optional<ScratchPoint> pen, bool tapped) {
	answerCursor_ = moved(answerCursor_, has(pressed, Action::Up), has(pressed, Action::Down), 2);
	std::optional<std::uint8_t> answer = tapped && pen ? scratchAnswerAt(*pen) : std::nullopt;
	if (!answer && has(pressed, Action::Confirm)) {
		answer = answerCursor_;
	} else if (!answer && has(pressed, Action::Cancel)) {
		answer = 1;
	}
	if (!answer) {
		return;
	}
	sounds_.push_back(kScratchButtonSound);
	if (*answer == 0) {
		nextCard();
		return;
	}
	released_ = false;
	to(ScratchStage::Scratching);
}

void ScratchScreen::nextCard() {
	to(number_ + 1 < kScratchCards ? ScratchStage::CardOut : ScratchStage::FadeOut);
}

}  // namespace pt::apps
