#include "apps/move_pictures_poses.h"

#include <algorithm>
#include <cstddef>

namespace pt::apps {

namespace {

constexpr std::int32_t kFull = 256;
constexpr std::int32_t kAbout = -40, kLower = 40;  // the frame's corner that a peck turns about

Pose turned(std::int32_t angle, std::int32_t right = 0) {
	return {.at = {right, 0}, .angle = angle, .about = angle == 0 ? 0 : kAbout, .lower = angle == 0 ? 0 : kLower};
}

// Tipped by ten degrees in two passes, held for one, and back.
Pose peckedAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 3, kStep = 910;
	constexpr std::array<std::int32_t, 4> kSteps{1, 2, 2, 1};
	const std::int32_t step = pass - kFirst;
	return step < 0 || step >= static_cast<std::int32_t>(kSteps.size()) ? Pose{} : turned(kSteps[static_cast<std::size_t>(step)] * kStep);
}

// Back, tipped forward by twenty degrees, to its place again, and upright after the last peck.
Pose drillsAt(std::int32_t pass) {
	constexpr std::int32_t kBack = 3, kBacks = 3, kBackDots = 11, kTips = 7, kTip = 455, kTipSteps = 8;
	constexpr std::int32_t kReturns = 19, kHalfWay = -17, kRights = 55, kRight = 910;
	const std::int32_t right = pass < kReturns ? -kBackDots * std::clamp(pass - kBack + 1, 0, kBacks) : pass == kReturns ? kHalfWay : 0;
	const std::int32_t angle = kTip * std::clamp(pass - kTips + 1, 0, kTipSteps) - kRight * std::clamp(pass - kRights + 1, 0, kTipSteps / 2);
	return turned(angle, right);
}

// White and larger, and back, twice.
Pose callsAt(std::int32_t pass) {
	constexpr std::int32_t kWhite = 3, kAround = 16, kTimes = 2, kSteps = 6, kBack = 8;
	constexpr std::array<std::uint32_t, 7> kSizes{256, 262, 268, 274, 281, 287, 293};
	const auto steps = [&](std::int32_t since) {
		const std::int32_t at = since % kAround;
		return since < 0 || since >= kTimes * kAround ? 0 : at < kBack ? std::min(at + 1, kSteps) : std::max(kSteps - 1 - (at - kBack), 0);
	};
	// The size is a pass behind the white.
	const std::uint32_t size = kSizes[static_cast<std::size_t>(steps(pass - kWhite - 1))];
	return {.wide = size, .high = size, .strength = static_cast<std::uint8_t>(steps(pass - kWhite))};
}

// Flat and wide, up and narrow, and back, three times: five steps each, and two passes held after each.
constexpr std::int32_t kSplashFirst = 4, kSplashStep = 7, kSplashes = 3;
Pose splashesAt(std::int32_t pass) {
	struct Step {
		std::uint32_t wide, high;
		std::int32_t down;
	};
	constexpr std::size_t kSteps = 5;
	constexpr std::array<std::array<Step, kSteps>, 3> kParts{{{{{266, 245, 4}, {276, 235, 8}, {286, 224, 13}, {296, 214, 17}, {306, 204, 21}}},
															  {{{296, 224, 16}, {286, 245, 10}, {276, 265, 5}, {266, 286, -1}, {256, 307, -6}}},
															  {{{256, 296, -5}, {256, 286, -4}, {256, 276, -2}, {256, 266, -1}, {256, 256, 0}}}}};
	constexpr std::int32_t kAround = 22;
	const std::int32_t since = pass - kSplashFirst, at = since % kAround;
	if (since < 0 || since >= kSplashes * kAround || at >= kSplashStep * static_cast<std::int32_t>(kParts.size())) {
		return {};
	}
	const Step &now = kParts[static_cast<std::size_t>(at / kSplashStep)][std::min(static_cast<std::size_t>(at % kSplashStep), kSteps - 1)];
	return {.at = {0, now.down}, .wide = now.wide, .high = now.high};
}

Pose swaysAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 4, kTimes = 4;
	constexpr std::array<std::int32_t, 4> kDots{4, 0, -4, 0};
	const std::int32_t step = pass - kFirst;
	return {.at = {step < 0 || step >= kTimes * 4 ? 0 : kDots[static_cast<std::size_t>(step) % kDots.size()], 0}};
}

// Ten dots a pass to the other side and up a little, and back.
std::array<std::int32_t, 2> chargedTo(std::int32_t steps, std::int32_t most, std::int32_t up) {
	constexpr std::int32_t kDots = 10;
	return {kDots * steps, -up * steps / most};
}
Pose chargesAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 2, kBack = 16, kSteps = 4, kUp = 7;
	return {.at = chargedTo(std::clamp(pass - kFirst + 1, 0, kSteps) - std::clamp(pass - kBack + 1, 0, kSteps), kSteps, kUp)};
}
// The one that is hit is thrown as far, shakes there, and comes back.
Pose chargedAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 4, kSteps = 4, kUp = 16, kShakes = 9, kShakesOver = 25, kHeld = 2, kFurther = 4, kBack = 26;
	Pose out{.at = chargedTo(std::clamp(pass - kFirst + 1, 0, kSteps) - std::clamp(pass - kBack + 1, 0, kSteps), kSteps, kUp)};
	if (pass >= kShakes && pass < kShakesOver && (pass - kShakes) / kHeld % 2 == 0) {
		out.at[0] += kFurther;
	}
	return out;
}

// Meditate: flat and wide, high and narrow, and back; its feet stay.
Pose bendsAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 4, kUp = 14, kBack = 24, kSteps = 8, kSlow = 16, kFast = 32, kPerDot = 8;
	const std::int32_t by = kSlow * std::clamp(pass - kFirst + 1, 0, kSteps) - kFast * std::clamp(pass - kUp + 1, 0, kSteps) +
							kSlow * std::clamp(pass - kBack + 1, 0, kSteps);
	return {.at = {0, by / kPerDot}, .wide = static_cast<std::uint32_t>(kFull + by), .high = static_cast<std::uint32_t>(kFull - by)};
}

// Teleport: thin and high, up, and to a line at the top; after its last pass it is gone.
constexpr std::int32_t kVanished = 29;
Pose vanishesAt(std::int32_t pass) {
	struct Step {
		std::int32_t first;
		std::uint32_t wide, high;
		std::int32_t down;
	};
	constexpr std::array<Step, 20> kSteps{{{4, 232, 276, -2}, {5, 209, 296, -5}, {6, 186, 317, -7}, {7, 163, 337, -10}, {8, 140, 357, -12},
										   {9, 117, 378, -15}, {10, 94, 398, -18}, {11, 71, 419, -20}, {12, 48, 439, -23}, {13, 24, 459, -25},
										   {16, 24, 459, -44}, {17, 24, 459, -63}, {18, 24, 459, -82}, {19, 24, 459, -101}, {20, 24, 459, -120},
										   {23, 25, 368, -114}, {24, 25, 276, -126}, {25, 25, 184, -137}, {26, 25, 92, -148}, {27, 25, 0, -160}}};
	Pose out;
	for (const Step &s : kSteps) {
		if (pass >= s.first) {
			out.at[1] = s.down;
			out.wide = s.wide;
			out.high = s.high;
		}
	}
	return out;
}

// Smaller, trembling; from `swells` on it swells, and is as it was but for the tremble's last dots.
Pose squeezedAt(std::int32_t pass, std::int32_t swells) {
	constexpr std::int32_t kFirst = 3, kShakes = 2, kShakesOver = 11, kDots = 2;
	constexpr std::array<std::uint32_t, 11> kSizes{256, 248, 240, 232, 225, 217, 209, 202, 194, 186, 179};
	constexpr std::array<std::uint32_t, 5> kSwell{204, 230, 255, 281, 307};
	if (pass > swells + static_cast<std::int32_t>(kSwell.size())) {
		return {.at = {kDots, 0}, .onFoot = true};
	}
	const auto step = static_cast<std::size_t>(std::clamp(pass - kFirst + 1, 0, static_cast<std::int32_t>(kSizes.size()) - 1));
	const std::uint32_t size = pass >= swells ? kSwell[std::min(static_cast<std::size_t>(pass - swells), kSwell.size() - 1)] : kSizes[step];
	const bool right = pass >= kFirst && (pass >= kShakesOver || (pass - kFirst) / kShakes % 2 == 0);
	return {.at = {right ? kDots : 0, 0}, .wide = size, .high = size, .onFoot = true};
}

// Strength: the same, and red three times over before it swells.
Pose strainsAt(std::int32_t pass) {
	constexpr std::int32_t kSwells = 83, kReddens = 14, kAround = 23, kTimes = 3, kMost = 10, kHeld = 11;
	constexpr std::uint16_t kRed = 0x001F;
	Pose out = squeezedAt(pass, kSwells);
	out.colour = kRed;
	if (const std::int32_t since = pass - kReddens; since >= 0 && since < kTimes * kAround) {
		const std::int32_t at = since % kAround;
		out.strength = static_cast<std::uint8_t>(at < kHeld ? std::min(at + 1, kMost) : std::max(kMost - 1 - (at - kHeld), 0));
	}
	return out;
}

// Spit Up.
Pose squeezesAt(std::int32_t pass) {
	constexpr std::int32_t kSwells = 30;
	return squeezedAt(pass, kSwells);
}

// Skull Bash: its head goes down about its foot by fifteen degrees, a pass held, and up.
Pose buttsAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 3, kSteps = 10, kStep = 273, kLast = 23, kFoot = 64;
	const std::int32_t step = pass < kFirst || pass >= kLast ? 0 : std::min({pass - kFirst + 1, kSteps, kLast - pass});
	return step == 0 ? Pose{} : Pose{.angle = kStep * step - 1, .lower = kFoot};
}

}  // namespace

Pose poseAt(PoseKind kind, std::int32_t pass) {
	switch (kind) {
	case PoseKind::Pecked: return peckedAt(pass);
	case PoseKind::Drills: return drillsAt(pass);
	case PoseKind::Calls: return callsAt(pass);
	case PoseKind::Splashes: return splashesAt(pass);
	case PoseKind::Sways: return swaysAt(pass);
	case PoseKind::Charges: return chargesAt(pass);
	case PoseKind::Charged: return chargedAt(pass);
	case PoseKind::Bends: return bendsAt(pass);
	case PoseKind::Vanishes: return vanishesAt(pass);
	case PoseKind::Strains: return strainsAt(pass);
	case PoseKind::Squeezes: return squeezesAt(pass);
	case PoseKind::Butts: return buttsAt(pass);
	}
	return {};
}

bool poseTints(PoseKind kind) { return kind == PoseKind::Calls || kind == PoseKind::Strains; }

std::int32_t posePasses(PoseKind kind) {
	switch (kind) {
	case PoseKind::Pecked: return 8;
	case PoseKind::Drills: return 60;
	case PoseKind::Calls: return 34;
	case PoseKind::Splashes: return 67;
	case PoseKind::Sways: return 20;
	case PoseKind::Charges:
	case PoseKind::Charged: return 30;
	case PoseKind::Bends: return 33;
	case PoseKind::Vanishes: return kVanished;
	case PoseKind::Strains: return 90;
	case PoseKind::Squeezes: return 37;
	case PoseKind::Butts: return 25;
	}
	return 0;
}

}  // namespace pt::apps
