#include <algorithm>

#include "apps/move_pictures.h"

// What a pass of each of a move's tasks does (docs/design/move-pictures.md).
namespace pt::apps {

namespace {

constexpr std::uint8_t kWholeTint = 16;
constexpr std::int32_t kPeakPasses = 2;	 // a tint keeps its strongest this long past its hold

}  // namespace

bool MovePictures::pass(Tilting &t) {
	constexpr std::int32_t kAbout = 16, kLower = 51;  // dots from its middle, away from the side it leans to, and down
	const Tilt now = tiltAt(++t.done);
	const std::int32_t steps = now.steps * t.side;
	turned_[t.battler] = {steps * kTiltStep, steps == 0 ? 0 : steps > 0 ? -kAbout : kAbout, steps == 0 ? 0 : kLower};
	tilted_[t.battler] = now.down;
	return t.done > kTiltPasses;
}

bool MovePictures::pass(Flailing &t) {
	++t.done;
	if (t.hit) {
		shaken_[t.battler] = {flailedAt(t.done), 0};
		return t.done >= kFlailedPasses;
	}
	constexpr std::int32_t kLower = 100;  // dots under its middle
	const std::int32_t angle = flailAt(t.done);	 // a foe the same way
	turned_[t.battler] = {angle, 0, angle == 0 ? 0 : kLower};
	return t.done >= kFlailPasses;
}

bool MovePictures::pass(Growing &t) {
	const std::uint32_t size = grownAt(++t.done);
	stretched_[t.battler] = {size, size};
	return t.done >= kGrownPasses;
}

bool MovePictures::pass(Shutting &t) {
	constexpr std::uint16_t kWhite = 0x7FFF;
	const Shutter now = shutterAt(++t.done);
	shut_ = now.dots;
	backdrop_ = {kWhite, now.white};
	return t.done >= kShutterPasses;
}

bool MovePictures::pass(Startled &t) {
	const Startle now = startleAt(++t.done);
	stretched_[t.battler] = {now.wide, now.high};
	shaken_[t.battler] = {now.right, 0};
	return t.done >= kStartlePasses;
}

bool MovePictures::pass(Blinking &t) {
	const bool over = ++t.done > 2 * t.times;  // hidden at the even passes, the first a pass late
	hidden_[t.battler] = t.done % 2 == 0;
	return over;
}

bool MovePictures::pass(Ringing &t) {
	const bool over = ++t.done > t.turns * t.passes;
	for (std::size_t b = 0; b < kBattlers; ++b) {
		ringNext_[b] = (t.who >> b & 1) == 0 ? ringNext_[b] : over ? std::array{0, 0} : ringAt(t.done, {.passes = t.passes});
	}
	return over;
}

bool MovePictures::pass(Quaking &t) {
	const Quake now = quakeAt(++t.done);
	constexpr std::uint16_t kWhite = 0x7FFF, kBlack = 0;
	shaken_.fill({now.pokemon, 0});
	ground_ = now.ground;
	backdrop_ = {now.white ? kWhite : kBlack, now.strength};
	return t.done >= kQuakePasses;
}

bool MovePictures::pass(Shake &t) {
	if (t.waits > 0) {
		--t.waits;
		return false;
	}
	// Out, back, out the other way, back.
	constexpr std::array<std::int32_t, 4> kWays{1, 0, -1, 0};
	const std::int32_t way = kWays[static_cast<std::size_t>(t.part % 4)];
	const bool over = t.part >= 4 * t.times;
	for (std::size_t b = 0; b < kBattlers; ++b) {
		shaken_[b] = (t.who >> b & 1) == 0 ? shaken_[b] : over ? std::array{0, 0} : std::array{t.x * way, t.y * way};
	}
	++t.part;
	t.waits = std::max(t.gap - 1, 0);
	return over;
}

bool MovePictures::pass(Slide &t) {
	if (++t.done > t.passes) {
		return true;
	}
	for (std::size_t b = 0; b < kBattlers; ++b) {
		if ((t.who >> b & 1) != 0) {
			const std::int32_t x = t.bySide && foes(static_cast<std::uint8_t>(b)) ? -t.x : t.x;
			slid_[b] = {t.from[b][0] + x * t.done / t.passes, t.from[b][1] + t.y * t.done / t.passes};
		}
	}
	return false;
}

bool MovePictures::pass(Stretch &t) {
	++t.done;
	// Out, a pass and the hold, back, a pass, then its own size again.
	const std::int32_t turned = t.done - t.out - 1 - t.hold;
	const bool over = turned >= t.back + 2;
	if (!over && ((t.done > t.out && turned < 1) || turned > t.back)) {
		return false;
	}
	constexpr std::int32_t kParts = 4096;  // a pass's change is rounded to the nearest of them
	const auto partsOf = [](std::int32_t change, std::int32_t passes) {
		return (change * kParts * 2 + (change < 0 ? -passes : passes)) / (2 * passes);
	};
	const auto at = [&](std::size_t axis) {
		const std::int32_t change = t.to[axis] - kFullStretch;
		const std::int32_t parts = turned < 1 ? kFullStretch * kParts + partsOf(change, t.out) * t.done
											  : t.to[axis] * kParts + partsOf(-change, t.back) * turned;
		return parts;
	};
	std::int32_t wide = at(0), high = at(1);
	if (turned < 1) {
		// The first pass gives the height the width's change; the height's own starts from there.
		high += partsOf(t.to[0] - kFullStretch, t.out) - partsOf(t.to[1] - kFullStretch, t.out);
	}
	if (over) {
		wide = high = kFullStretch * kParts;
	}
	const auto shown = [](std::int32_t parts) { return static_cast<std::uint32_t>(std::max(parts, 0) / kParts); };
	for (std::size_t b = 0; b < kBattlers; ++b) {
		if ((t.who >> b & 1) != 0) {
			stretched_[b] = {shown(wide), shown(high)};
		}
	}
	return over;
}

bool MovePictures::pass(Fade &t) {
	if (t.waits > 0) {
		--t.waits;
		return false;
	}
	const auto show = [&] {
		const MoveTint now{t.colour, static_cast<std::uint8_t>(std::clamp<std::int32_t>(t.at, 0, kWholeTint))};
		if (t.who == 0 && !t.returns) {
			backdrop_ = now;
		}
		for (std::size_t b = 0; b < kBattlers; ++b) {
			if ((t.who >> b & 1) != 0) {
				tints_[b] = now;
			}
		}
	};
	if (t.over) {
		return true;  // one pass after the last change
	}
	const std::int32_t goal = t.back ? t.from : t.to;
	std::int32_t change = 1;
	if (t.who == 0) {
		// The background's goes by frames: one step every gap + 1, or larger ones for a gap under 0.
		const std::int32_t every = std::max(t.gap, 0) + 1;
		t.frames += kTickFrames;
		change = t.frames / every * (t.gap < 0 ? 1 - t.gap : 1);
		t.frames %= every;
	} else {
		t.waits = t.gap;
	}
	t.at += std::clamp(goal - t.at, -change, change);
	show();
	if (t.at != goal) {
		return false;
	}
	if (t.returns && !t.back) {
		t.back = true;
		t.waits += t.hold + kPeakPasses;
		return false;
	}
	t.back = false;
	t.over = --t.times <= 0;
	return false;
}

}  // namespace pt::apps
