#include "apps/move_pictures_background.h"

#include <algorithm>
#include <utility>

#include "rom/rom.h"

namespace pt::apps {

namespace {

// Five words a background: tiles, colours and three screens, the third one never seen used.
constexpr rom::CodeTable kList{12, 0x18D08};
constexpr std::size_t kWord = 4, kWords = 5;
constexpr std::int32_t kAround = 1 << 16;	 // dots, more than a screen's and a multiple of every one's

// The passes of a change as they are seen: the fade begins after the third, is full at the eleventh, and goes back after
// the swap.
constexpr std::int32_t kFadeAfter = 3, kSwap = 12, kStep = 2, kFull = 16;
constexpr std::uint16_t kWhite = 0x7FFF, kBlack = 0;

}  // namespace

rom::Result<MoveBackgrounds> readMoveBackgrounds(rom::Bytes overlay) {
	if (!rom::fits(overlay, kList.offset, kMoveBackgrounds * kWords * kWord)) {
		return std::unexpected(rom::Error{"the list of the moves' backgrounds lies outside overlay 12"});
	}
	MoveBackgrounds out;
	for (std::size_t n = 0; n < out.size(); ++n) {
		const auto word = [&](std::size_t k) { return rom::le32(overlay, kList.offset + (n * kWords + k) * kWord); };
		for (std::size_t k = 0; k < kWords; ++k) {
			if (word(k) > 0xFFFF) {
				return std::unexpected(rom::Error{"a move's background names a member past any archive"});
			}
		}
		const auto member = [&](std::size_t k) { return static_cast<std::uint16_t>(word(k)); };
		out[n] = {member(0), member(1), {member(2), member(3)}};
	}
	return out;
}

void BackgroundPlay::start(Picture next, bool white) {
	next_ = std::move(next);
	white_ = white;
	done_ = 0;
}

void BackgroundPlay::show(Picture picture, std::array<std::int32_t, 2> speed, bool white) {
	nextSpeed_ = speed;
	start(std::move(picture), white);
}

void BackgroundPlay::leave(bool white) { start(nullptr, white); }

void BackgroundPlay::shake(std::array<std::int32_t, 2> by, std::int32_t times) {
	by_ = by;
	times_ = times;
	shaken_ = -kShakeLead;
}

std::array<std::int32_t, 2> BackgroundPlay::at() const {
	if (shaken_ < 0 || shaken_ >= kPassesAShake * times_) {
		return at_;
	}
	const std::int32_t way = shaken_ % kPassesAShake < kPassesAShake / 2 ? 1 : -1;
	return {at_[0] + by_[0] * way, at_[1] + by_[1] * way};
}

void BackgroundPlay::pass() {
	shaken_ += shakes() ? 1 : 0;
	if (busy() && ++done_ == kSwap) {
		picture_ = std::exchange(next_, nullptr);
		speed_ = nextSpeed_;
		at_ = {};
	}
	for (std::size_t k = 0; picture_ && k < at_.size(); ++k) {
		at_[k] = (at_[k] + speed_[k]) % kAround;
	}
}

MoveTint BackgroundPlay::tint() const {
	const std::int32_t strength = done_ < kSwap ? (done_ - kFadeAfter) * kStep : kFull - (done_ - kSwap) * kStep;
	return {white_ ? kWhite : kBlack, static_cast<std::uint8_t>(std::clamp(strength, 0, kFull))};
}

}  // namespace pt::apps
