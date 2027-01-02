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
constexpr std::int32_t kHauntOver = 86, kMeltOver = 73;

}  // namespace

const SlantRows *slantAt(std::int32_t pass) {
	static const SlantRows kRight = slanted(25, 176), kLeft = slanted(-25, 176), kFurther = slanted(43, 188);
	return pass < kSlantRight || pass >= kSlantGone ? nullptr : pass < kSlantLeft ? &kRight : pass < kSlantFurther ? &kLeft : &kFurther;
}

// The rows are the screen's: five degrees more a row, and a pass.
std::optional<Haunt> hauntAt(std::int32_t pass, std::int32_t top) {
	constexpr std::int32_t kFirst = 2, kPassesAStep = 3, kMost = 7, kBack = 60, kLights = 15, kDegrees = 5;
	constexpr double kWide = 5;
	if (pass < kFirst || pass >= kHauntOver) {
		return std::nullopt;
	}
	const std::int32_t own = pass < kBack ? std::min((pass - kFirst) / kPassesAStep, kMost) : std::max(kMost - (pass - kBack) / kPassesAStep, 0);
	Haunt out{.own = static_cast<std::uint8_t>(own), .under = static_cast<std::uint8_t>(kLights - own)};
	for (std::size_t row = 0; row < out.rows.size(); ++row) {
		const double angle = (top + static_cast<std::int32_t>(row) + pass) * kDegrees * std::numbers::pi / 180;
		out.rows[row] = static_cast<std::int8_t>(std::lround(kWide * std::sin(angle)));
	}
	return out;
}

// The rows and the height are read from pictures at some passes; between them they go evenly.
std::optional<Melt> meltAt(std::int32_t pass) {
	constexpr std::int32_t kHides = 5, kShows = 72, kFades = 28, kGone = 44, kReturns = 55, kLights = 31, kFull = 16, kWhole = 256;
	constexpr std::int32_t kFirstRow = 16, kApart = 11, kUnderMiddle = 53;	// the rows read; and where it melts to
	struct Shape {
		std::int32_t pass, high;			// of 256
		std::array<std::int32_t, 6> right;	// of every eleventh row from the sixteenth, dots
	};
	constexpr std::array<Shape, 10> kShapes{{{7, 256, {0, 0, 0, 0, 0, 0}}, {8, 246, {-7, -4, 3, 8, 6, 0}}, {10, 239, {-5, -1, 4, 7, 4, -5}},
											 {14, 220, {1, 3, 6, 5, -3, -12}}, {16, 216, {3, 6, 6, 2, -7, -16}}, {18, 209, {5, 7, 6, 1, -11, -20}},
											 {22, 199, {9, 8, 1, -6, -18, -28}}, {24, 194, {9, 7, -1, -8, -22, -31}}, {28, 183, {9, 3, -7, -14, -28, -36}},
											 {32, 179, {8, 0, -11, -20, -30, -38}}}};
	if (pass < kHides || pass >= kShows) {
		return std::nullopt;
	}
	Melt out;
	const std::int32_t own = pass < kReturns ? kLights - 2 * std::clamp(pass - kFades, 0, kFull) : std::min(2 * (pass - kReturns) + 1, kLights);
	out.own = static_cast<std::uint8_t>(std::clamp(own, 0, kFull));
	out.under = static_cast<std::uint8_t>(std::clamp(kLights - 1 - own, 0, kFull));
	if (pass >= kGone) {
		return out;
	}
	const auto later = std::ranges::find_if(kShapes, [&](const Shape &s) { return s.pass > pass; });
	const Shape &to = later != kShapes.end() ? *later : kShapes.back(), &from = later == kShapes.begin() ? to : *std::prev(later);
	const double part = to.pass == from.pass ? 0 : std::clamp(static_cast<double>(pass - from.pass) / (to.pass - from.pass), 0.0, 1.0);
	const double high = from.high + part * (to.high - from.high);
	out.high = static_cast<std::uint32_t>(std::lround(high));
	out.down = static_cast<std::int32_t>(std::lround(kUnderMiddle * (kWhole - high) / kWhole));
	for (std::size_t row = 0; row < out.rows.size(); ++row) {
		const double of = static_cast<double>(row) * kWhole / high;	 // the picture's own row that is drawn there
		const double at = std::clamp((of - kFirstRow) / kApart, 0.0, static_cast<double>(from.right.size() - 1));
		const auto above = std::min(static_cast<std::size_t>(at), from.right.size() - 2);
		const auto right = [&](const Shape &s) { return s.right[above] + (at - static_cast<double>(above)) * (s.right[above + 1] - s.right[above]); };
		out.rows[row] = static_cast<std::int8_t>(std::lround(right(from) + part * (right(to) - right(from))));
	}
	return out;
}

void CopyPlay::show(std::int32_t slot, std::uint8_t battler) {
	putAway(slot);
	copies_.push_back({slot, battler});
}

void CopyPlay::putAway(std::int32_t slot) {
	std::erase_if(copies_, [&](const Copy &c) { return c.slot == slot; });
}

void CopyPlay::slant(std::uint8_t battler) { slanting_ = Slanting{.battler = battler}; }

void CopyPlay::haunt(std::uint8_t battler, std::int32_t top) { haunting_ = Haunting{.battler = battler, .top = top}; }

void CopyPlay::tint(std::uint32_t who, std::int32_t from, std::int32_t to, std::uint16_t colour) {
	tinting_ = Tinting{.who = who, .from = from, .to = to, .colour = colour};
}

void CopyPlay::pass() {
	if (slanting_ && ++slanting_->done >= kSlantOver) {
		slanting_.reset();
	}
	if (haunting_) {
		haunting_->now = hauntAt(++haunting_->done, haunting_->top);
		if (haunting_->done >= kHauntOver) {
			haunting_.reset();
		}
	}
	if (melting_) {
		melting_->now = meltAt(++melting_->done);
		if (melting_->done >= kMeltOver) {
			melting_.reset();
		}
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
	if (haunting_ && haunting_->now) {
		const Haunt &now = *haunting_->now;
		doubles.push_back({.battler = haunting_->battler, .own = now.own, .under = now.under, .rows = &now.rows});
	}
	if (melting_ && melting_->now) {
		const Melt &now = *melting_->now;
		doubles.push_back({.battler = melting_->battler, .at = {0, now.down}, .high = now.high, .own = now.own, .under = now.under, .rows = &now.rows});
	}
}

}  // namespace pt::apps
