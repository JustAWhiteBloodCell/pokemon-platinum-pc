#include <algorithm>

#include "apps/move_pictures.h"

// What a pass of each of a move's tasks does (docs/design/move-pictures.md).
namespace pt::apps {

namespace {

constexpr std::uint8_t kWholeTint = 16;
constexpr std::int32_t kPeakPasses = 2;	 // a tint keeps its strongest this long past its hold
constexpr std::uint32_t kFixedBattlers = 0x800;	 // in a task's WHO

}  // namespace

std::uint32_t MovePictures::whoOf(std::uint32_t word) const {
	const auto bit = [](std::uint8_t b) { return 1u << b; };
	const std::uint32_t there = use_.doubles ? 0xF : 0x3, attacker = bit(use_.attacker), target = bit(use_.target);
	if ((word & kFixedBattlers) != 0) {	 // the sides' first and second, whoever attacks
		return ((word & 2) >> 1 | (word & 4) | (word & 8) >> 2 | (word & 16) >> 1) & there;
	}
	std::uint32_t out = 0;
	out |= (word & 2) != 0 ? attacker : 0;
	out |= (word & 4) != 0 ? bit(use_.attacker ^ 2) : 0;
	out |= (word & 8) != 0 ? target : 0;
	out |= (word & 16) != 0 ? bit(use_.target ^ 2) : 0;
	out |= (word & 32) != 0 ? ~attacker : 0;
	out |= (word & 64) != 0 ? ~0u : 0;
	return out & there;
}

std::vector<PokemonDouble> MovePictures::doubles() const {
	std::vector<PokemonDouble> out;
	copies_.addTo(out);
	const std::vector<PokemonDouble> own = doubles_.doubles();
	out.insert(out.end(), own.begin(), own.end());
	return out;
}

std::array<std::int32_t, 2> MovePictures::moved(std::size_t battler) const {
	const auto of = [&](std::size_t axis) { return slid_[battler][axis] + shaken_[battler][axis] + ringed_[battler][axis] + doubles_.moved(battler)[axis]; };
	return {of(0), of(1) + tilted_[battler] - (battler == use_.attacker ? flat_.user().up : 0)};
}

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

// To the side at once, and it stays there.
bool MovePictures::pass(Nudging &t) {
	constexpr std::int32_t kMoves = 4, kPasses = 6;
	++t.done;
	for (std::uint8_t b = 0; t.done == kMoves && b < kBattlers; ++b) {
		slid_[b][0] += (t.who >> b & 1) == 0 ? 0 : foes(b) ? -t.x : t.x;
	}
	return t.done >= kPasses;
}

// Eight dots a step, ten steps: more than a Pokémon's frame has over its feet.
bool MovePictures::pass(Sinking &t) {
	constexpr std::int32_t kFirst = 2, kSteps = 10, kDots = 8;
	const std::int32_t step = std::clamp((++t.done - kFirst) / t.gap, 0, kSteps);
	const bool over = t.done > kFirst + kSteps * t.gap;
	sunk_[t.battler] = over || t.rises ? 0 : kDots * step;
	risen_[t.battler] = over || !t.rises ? std::nullopt : std::optional(kDots * step);
	return over;
}

bool MovePictures::pass(Ringing &t) {
	const bool over = ++t.done > t.turns * t.passes;
	for (std::size_t b = 0; b < kBattlers; ++b) {
		ringNext_[b] = (t.who >> b & 1) == 0 ? ringNext_[b] : over ? std::array{0, 0} : ringAt(t.done, {.passes = t.passes});
	}
	return over;
}

bool MovePictures::pass(Circling &t) {
	constexpr std::int32_t kFirst = 2, kWide = 32, kHigh = 8, kDown = 8;
	const std::int32_t step = ++t.done - kFirst;
	const bool over = step > t.turns * t.passes;
	for (std::size_t b = 0; b < kBattlers; ++b) {
		if ((t.who >> b & 1) != 0) {  // the player's to the left first, a foe to the right
			const Ring ring{.passes = t.passes, .wide = foes(static_cast<std::uint8_t>(b)) ? kWide : -kWide, .high = kHigh, .down = kDown};
			shaken_[b] = over ? std::array{0, 0} : ringAt(step, ring);
		}
	}
	return over;
}

bool MovePictures::pass(Darkening &t) {
	const Darkened now = darkenedAt(++t.done);
	tints_[t.battler] = {0, now.strength};
	shaken_[t.battler] = {now.right, 0};
	return t.done >= kDarkenedPasses;
}

bool MovePictures::pass(Posing &t) {
	const bool over = ++t.done >= posePasses(t.kind);
	const Pose now = over ? Pose{} : poseAt(t.kind, t.done);
	const std::int32_t way = foes(use_.attacker) && !now.onFoot ? -1 : 1;
	shaken_[t.battler] = {now.at[0] * way, now.at[1]};
	stretched_[t.battler] = {now.wide, now.high};
	aboutMiddle_[t.battler] = !over && !now.onFoot;
	turned_[t.battler] = {now.angle * way, now.about * way, now.lower};
	if (poseTints(t.kind)) {
		tints_[t.battler] = {now.colour, now.strength};
	}
	if (over && t.kind == PoseKind::Vanishes) {
		hidden_[t.battler] = true;
	}
	return over;
}

bool MovePictures::pass(Throwing &t) {
	const Thrown now = thrownAt(++t.done);
	const std::int32_t way = foes(use_.attacker) ? -1 : 1;
	const std::int32_t user = now.ring > 0 ? 0 : now.user * way;
	const auto round = ringAt(now.ring, {.passes = kThrowRing, .wide = 32 * way, .high = 8, .down = 8});
	shaken_[use_.attacker % kBattlers] = {user + round[0], round[1]};
	shaken_[use_.target % kBattlers] = {now.target * way, 0};
	return t.done >= kThrownPasses;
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
			const std::int32_t across = t.inParts ? (x * kDotParts / t.passes * t.done) >> kDotBits : x * t.done / t.passes;
			slid_[b] = {t.from[b][0] + across, t.from[b][1] + t.y * t.done / t.passes};
		}
	}
	return false;
}

bool MovePictures::pass(Stretch &t) {
	++t.done;
	// Out, a pass and the hold, back, a pass, then its own size again. A pass's change is rounded to the nearest part.
	const std::int32_t turned = t.done - t.out - 1 - t.hold;
	const bool over = turned >= t.back + 2;
	if (!over && ((t.done > t.out && turned < 1) || turned > t.back)) {
		return false;
	}
	const auto partsOf = [](std::int32_t change, std::int32_t passes) {
		return (change * kDotParts * 2 + (change < 0 ? -passes : passes)) / (2 * passes);
	};
	const auto at = [&](std::size_t axis) {
		const std::int32_t change = t.to[axis] - kFullStretch;
		const std::int32_t parts = turned < 1 ? kFullStretch * kDotParts + partsOf(change, t.out) * t.done
											  : t.to[axis] * kDotParts + partsOf(-change, t.back) * turned;
		return parts;
	};
	std::int32_t wide = at(0), high = at(1);
	if (turned < 1) {
		// The first pass gives the height the width's change; the height's own starts from there.
		high += partsOf(t.to[0] - kFullStretch, t.out) - partsOf(t.to[1] - kFullStretch, t.out);
	}
	if (over) {
		wide = high = kFullStretch * kDotParts;
	}
	const auto shown = [](std::int32_t parts) { return static_cast<std::uint32_t>(std::max(parts, 0) / kDotParts); };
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
			(t.overOwn ? ownBackdrop_ : backdrop_) = now;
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
