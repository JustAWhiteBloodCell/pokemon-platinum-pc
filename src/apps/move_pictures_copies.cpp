#include "apps/move_pictures_copies.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pt::apps {

namespace {

// A curve about a row by the feet, and every other two rows a dot apart. Measured from pictures; the game's rows are
// within two dots of it.
SlantRows slanted(double most, double wave) {
	constexpr double kStill = 58, kApart = 0.9, kRight = 0.2;
	SlantRows out{};
	for (std::size_t row = 0; row < out.size(); ++row) {
		const double curve = most * std::sin((kStill - static_cast<double>(row)) * 2 * std::numbers::pi / wave);
		out[row] = static_cast<std::int8_t>(std::lround(curve + kRight + (row / 2 % 2 == 1 ? kApart : -kApart)));
	}
	return out;
}

// Passes after the start: the copy stands straight, slants to the right, to the left and further to the right, is out of
// sight, and the Pokémon is back.
constexpr std::int32_t kSlantRight = 3, kSlantLeft = 21, kSlantFurther = 39, kSlantGone = 55, kSlantOver = 57;
constexpr std::int32_t kTintLead = 3;  // passes before the first step

}  // namespace

const SlantRows *slantAt(std::int32_t pass) {
	static const SlantRows kRight = slanted(25, 176), kLeft = slanted(-25, 176), kFurther = slanted(43, 188);
	return pass < kSlantRight || pass >= kSlantGone ? nullptr : pass < kSlantLeft ? &kRight : pass < kSlantFurther ? &kLeft : &kFurther;
}

void CopyPlay::show(std::int32_t slot, std::uint8_t battler) {
	putAway(slot);
	copies_.push_back({slot, battler});
}

void CopyPlay::putAway(std::int32_t slot) {
	std::erase_if(copies_, [&](const Copy &c) { return c.slot == slot; });
}

void CopyPlay::slant(std::uint8_t battler) { slanting_ = Slanting{.battler = battler}; }

void CopyPlay::tint(std::uint32_t who, std::int32_t from, std::int32_t to, std::uint16_t colour) {
	tinting_ = Tinting{.who = who, .from = from, .to = to, .colour = colour};
}

void CopyPlay::pass() {
	if (slanting_ && ++slanting_->done >= kSlantOver) {
		slanting_.reset();
	}
	if (!tinting_) {
		return;
	}
	Tinting &t = *tinting_;
	const std::int32_t gone = std::clamp(++t.done - kTintLead, 0, std::abs(t.to - t.from));
	const MoveTint now{t.colour, static_cast<std::uint8_t>(t.from + (t.to < t.from ? -gone : gone))};
	for (std::size_t b = 0; b < tints_.size(); ++b) {
		if ((t.who >> b & 1) != 0) {
			tints_[b] = now;
		}
	}
	if (t.done - kTintLead >= std::abs(t.to - t.from)) {
		tinting_.reset();
	}
}

void CopyPlay::addTo(std::vector<PokemonDouble> &doubles) const {
	for (const Copy &c : copies_) {
		doubles.push_back({.battler = c.battler, .tint = tints_[c.battler % tints_.size()]});
	}
	if (slanting_ && slanting_->done > 0 && slanting_->done < kSlantGone) {
		doubles.push_back({.battler = slanting_->battler, .rows = slantAt(slanting_->done)});
	}
}

}  // namespace pt::apps
