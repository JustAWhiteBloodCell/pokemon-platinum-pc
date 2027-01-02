#include "apps/move_pictures_motion.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "apps/game_audio.h"

namespace pt::apps {

namespace {

constexpr std::int32_t kParts = 4096, kUnitsADot = 172;

std::int32_t floorParts(std::int64_t parts) { return static_cast<std::int32_t>(parts >> 12); }

// The arc's height in dots `pass` passes on. Half a turn is shared out in whole 4096ths of a radian, and the sine is read
// from 4096 steps of a turn.
std::int32_t arcAt(const PathShape &shape, std::int32_t pass) {
	constexpr std::int32_t kHalfTurn = 12868, kSines = 4096;
	const double radians = static_cast<double>(std::int64_t{kHalfTurn / shape.passes} * pass) / kParts;
	const double step = std::floor(radians / (2 * std::numbers::pi) * kSines);
	const auto sine = std::lround(std::sin(step * 2 * std::numbers::pi / kSines) * kParts);
	return floorParts(std::int64_t{shape.height} * sine);
}

// Psywave's, in the places' own units: a turn in twenty passes, its sine read from 4096 steps of a turn.
std::int32_t waveAt(std::int32_t pass) {
	constexpr std::int32_t kTurn = 65536, kPassesATurn = 20, kAngleBits = 4, kSines = 4096;
	const std::int32_t step = pass * kTurn / kPassesATurn >> kAngleBits;
	return static_cast<std::int32_t>(std::lround(std::sin(step * 2 * std::numbers::pi / kSines) * kParts));
}

}  // namespace

EmitterPath emitterPath(const PathShape &shape) {
	// A pass's share of the way, to the nearest 4096th of a dot.
	const auto share = [&](std::size_t axis) {
		const std::int64_t way = std::int64_t{shape.to[axis] - shape.from[axis]} * kParts, half = shape.passes;
		return (2 * way + (way < 0 ? -half : half)) / (2 * half);
	};
	const std::array<std::int64_t, 2> step{share(0), share(1)};
	EmitterPath out;
	for (std::int32_t pass = shape.first; pass <= shape.last; ++pass) {
		const auto at = [&](std::size_t axis) { return floorParts(std::int64_t{shape.from[axis]} * kParts + step[axis] * std::min(pass, shape.passes)); };
		out.push_back({at(0) * kUnitsADot, (at(1) + arcAt(shape, pass)) * kUnitsADot + (shape.waves ? waveAt(pass) : 0)});
	}
	return out;
}

std::int32_t flailAt(std::int32_t pass) {
	struct Lean {
		std::int32_t degrees, passes;  // from one side to the other, and then one held
	};
	constexpr std::array<Lean, 4> kLeans{{{20, 3}, {15, 3}, {10, 2}, {5, 2}}};
	constexpr std::int32_t kTurn = 65536, kDegrees = 360;
	std::int32_t step = pass;
	for (const Lean &lean : kLeans) {
		for (const std::int32_t way : {1, -1}) {
			if (step >= 1 && step <= lean.passes + 1) {
				const std::int32_t gone = std::min(step, lean.passes);
				return way * lean.degrees * kTurn * (2 * gone - lean.passes) / (kDegrees * lean.passes);
			}
			step -= lean.passes + 1;
		}
	}
	return 0;
}

std::int32_t flailedAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 2, kHeld = 2, kTimes = 5, kDots = 2;
	const std::int32_t step = pass - kFirst;
	return step >= 0 && step < 2 * kHeld * kTimes && step / kHeld % 2 == 0 ? kDots : 0;
}

std::uint32_t grownAt(std::int32_t pass) {
	constexpr std::int32_t kOwn = 256, kAPass = 16, kSteps = 8, kHeld = 6;
	const std::int32_t back = std::max(pass - kSteps - kHeld, 0);
	return static_cast<std::uint32_t>(kOwn + kAPass * std::clamp(std::min(pass, kSteps) - back, 0, kSteps));
}

Shutter shutterAt(std::int32_t pass) {
	constexpr std::int32_t kBefore = 10, kAPass = 16, kHalf = 128, kWhite = 16, kWhiter = 2, kOpens = 21;	// passes, dots
	const std::int32_t closes = kAPass * std::max(pass - kBefore, 0);
	const std::int32_t white = std::clamp(kWhiter * (pass - kBefore - 1), 0, kWhite) - kWhiter * std::max(pass - kOpens, 0);
	return {closes > kHalf ? 0 : closes, static_cast<std::uint8_t>(std::max(white, 0))};
}

Startle startleAt(std::int32_t pass) {
	constexpr std::int32_t kOwn = 256, kOut = 4, kHeld = 1, kBack = 3, kThin = 30, kTall = 200, kWhole = 100;  // passes; hundredths
	constexpr std::array<std::int32_t, 4> kSways{2, 0, -2, 0};
	const std::int32_t step = pass - 2;	 // the first two show nothing
	if (step < 1 || step > kOut + kHeld + kBack) {
		return {};
	}
	const std::int32_t out = std::min(step, kOut), back = std::max(step - kOut - kHeld, 0);
	const auto of = [&](std::int32_t share) { return kOwn * share * (out * kBack - back * kOut) / (kWhole * kOut * kBack); };
	const auto thinner = (kOwn * kThin * (out * kBack - back * kOut) + kWhole * kOut * kBack - 1) / (kWhole * kOut * kBack);	// rounded up
	const std::int32_t right = kSways[static_cast<std::size_t>(step - 1) % kSways.size()];
	return {static_cast<std::uint32_t>(kOwn - thinner), static_cast<std::uint32_t>(kOwn + of(kTall)), right};
}

Darkened darkenedAt(std::int32_t pass) {
	constexpr std::int32_t kLead = 1, kWhole = 16, kFirstBack = 18, kShakes = 17, kOver = 35;
	constexpr std::array<std::int32_t, 4> kSways{4, 1, -4, -1};
	const std::int32_t step = pass - kLead;
	if (step < 1 || step >= kOver) {
		return {};
	}
	const std::int32_t strength = step < kFirstBack ? std::min(step, kWhole) : std::max(kWhole - 1 - (step - kFirstBack), 0);
	// It stays where the last shake left it until the end.
	const std::int32_t right = step < 2 ? 0 : kSways[static_cast<std::size_t>(std::min(step, kShakes) - 2) % kSways.size()];
	return {static_cast<std::uint8_t>(strength), right};
}

Thrown thrownAt(std::int32_t pass) {
	constexpr std::int32_t kRingLead = 3, kFar = 32, kPushes = 2, kBack = 4;
	constexpr std::int32_t kUserGoes = 68, kUserBack = 74, kTargetGoes = 71, kTargetBack = 83;	// the first pass of each
	const auto at = [&](std::int32_t goes, std::int32_t back) {
		const std::int32_t out = std::clamp(pass - goes + 1, 0, kPushes) * (kFar / kPushes);
		return out - std::clamp((pass - back + 1) * kBack, 0, kFar);
	};
	const std::int32_t ring = pass - kRingLead;
	return {ring >= 1 && ring <= kThrowRing ? ring : 0, at(kUserGoes, kUserBack), at(kTargetGoes, kTargetBack)};
}

Tilt tiltAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 3, kHalf = 8, kTimes = 2;  // passes to one side and back
	constexpr std::array<std::int32_t, kHalf> kSteps{1, 2, 3, 3, 2, 1, 0, 0};
	const std::int32_t at = pass - kFirst;
	if (at < 0 || at >= 2 * kHalf * kTimes) {
		return {};
	}
	const std::int32_t steps = kSteps[static_cast<std::size_t>(at % kHalf)];
	return {at / kHalf % 2 == 0 ? steps : -steps, std::max(steps - 1, 0)};
}

std::optional<Shine> shineAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 3, kAPass = 6, kWhole = 16, kOwn = 12, kFadesFrom = 25;	 // passes, dots, and of 16
	const std::int32_t step = pass - 1;
	const std::int32_t own = kOwn - std::max(step - kFadesFrom + 1, 0);
	if (pass < kFirst || own <= 0) {
		return std::nullopt;
	}
	return Shine{-kAPass * step, static_cast<std::uint8_t>(own), static_cast<std::uint8_t>(kWhole - own)};
}

std::array<std::int32_t, 2> ringAt(std::int32_t pass, const Ring &ring) {
	constexpr std::int32_t kTurn = 65535, kShareOfTurn = 4, kSines = 4096;
	if (pass <= 0) {
		return {};
	}
	// A pass turns by a whole part of a turn, and the sines are read from 4096 steps of one.
	const std::int32_t step = (kTurn / ring.passes * pass % (kTurn + 1)) >> kShareOfTurn;
	const double angle = step * 2 * std::numbers::pi / kSines;
	const auto parts = [](double sine) { return static_cast<std::int64_t>(std::lround(sine * kParts)); };
	return {floorParts(ring.wide * parts(std::sin(angle))), floorParts(std::int64_t{ring.down} * kParts - ring.high * parts(std::cos(angle)))};
}

Quake quakeAt(std::int32_t pass) {
	constexpr std::array<std::int32_t, 7> kDots{12, 10, 8, 6, 4, 2, 1};
	constexpr std::array<std::int32_t, 4> kWays{1, 0, -1, 0};  // a pass each
	constexpr std::int32_t kFirst = 13, kTimes = 5, kShakes = 4 * kTimes, kStage = kShakes + 1, kFlash = 2;
	constexpr std::int32_t kDarkens = 4, kEvery = 2;  // the first pass of the darkening, and the passes to its next step
	constexpr std::uint8_t kStrength = 10, kStep = 2;
	const auto shaken = [&](std::int32_t at) {
		if (at < 0 || at / kStage >= std::int32_t{kDots.size()} || at % kStage >= kShakes) {
			return 0;
		}
		return kDots[static_cast<std::size_t>(at / kStage)] * kWays[static_cast<std::size_t>(at % kStage % 4)];
	};
	const std::int32_t at = pass - kFirst;
	// The screen shows the ground's move a pass before the Pokémon's.
	Quake out{.pokemon = shaken(at), .ground = -shaken(at + 1)};
	if (at < 0) {
		out.strength = pass < kDarkens ? std::uint8_t{0}
									   : static_cast<std::uint8_t>(std::min<std::int32_t>(((pass - kDarkens) / kEvery + 1) * kStep, kStrength));
	} else if (at / kStage < std::int32_t{kDots.size()} && at % kStage < kFlash) {
		out.strength = kStrength;
		out.white = at / kStage % 2 == 1;
	}
	return out;
}

// Past the wave's end by kCryOver, the first mode's cut off; a mode's own cut counts in ticks here (Roar's first).
std::uint32_t cryHold(double frames, std::uint8_t mode) {
	constexpr std::uint32_t kCryHold = 28, kTickFrames = 2;	 // of most species, for a length not known
	constexpr double kCryOver = 3.0;
	constexpr std::uint8_t kFirstCryMode = 9;
	if (frames <= 0) {
		return kCryHold;
	}
	const CryMode plays = mode < kCryModes.size() ? kCryModes[mode] : CryMode{};
	constexpr double kOctave = 768;	 // of a mode's pitch
	frames *= std::exp2(-plays.pitch / kOctave);
	auto hold = kTickFrames * static_cast<std::uint32_t>(std::ceil((frames + kCryOver) / kTickFrames));
	if (plays.cutOff != 0) {
		hold = std::min(hold, kTickFrames * (plays.cutOff + 1u));
	}
	return mode == kFirstCryMode ? std::min(hold, kCryHold) : hold;
}

}  // namespace pt::apps
