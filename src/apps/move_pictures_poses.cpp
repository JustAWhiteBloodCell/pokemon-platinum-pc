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
	return {.wide = size, .high = size, .white = static_cast<std::uint8_t>(steps(pass - kWhite))};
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
	}
	return {};
}

std::int32_t posePasses(PoseKind kind) {
	switch (kind) {
	case PoseKind::Pecked: return 8;
	case PoseKind::Drills: return 60;
	case PoseKind::Calls: return 34;
	case PoseKind::Splashes: return 67;
	case PoseKind::Sways: return 20;
	case PoseKind::Charges:
	case PoseKind::Charged: return 30;
	}
	return 0;
}

}  // namespace pt::apps
