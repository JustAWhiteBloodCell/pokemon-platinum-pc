#include "apps/move_pictures_flat_signs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace pt::apps {

namespace {

using Dots = std::array<std::int32_t, 2>;
constexpr std::int32_t kFullSize = 256, kMostLight = 15, kFullLight = 16;

FlatLight light(std::int32_t own) {
	const std::int32_t of = std::clamp(own, 0, kMostLight);
	return {static_cast<std::uint8_t>(of), static_cast<std::uint8_t>(kMostLight - of)};
}
FlatLight light(std::int32_t own, std::int32_t under) { return {static_cast<std::uint8_t>(own), static_cast<std::uint8_t>(under)}; }

}  // namespace

// Assist: twelve paws come one after another, each with a beat, and go together to a corner or an edge. The places are
// the screen's, whoever attacks.
std::vector<FlatShown> pawsAt(const FlatAim & /*aim*/, std::int32_t pass) {
	struct Paw {
		Dots at;
		std::int32_t from;
		Dots to;
		std::int32_t steps;
	};
	constexpr std::int32_t kGo = 33, kPartBits = 12, kParts = 1 << kPartBits;
	constexpr std::array<Paw, 12> kPaws{{{{43, 72}, 3, {0, 0}, 11}, {{112, 93}, 7, {0, 170}, 10}, {{117, 78}, 10, {128, 170}, 17},
										 {{194, 98}, 10, {0, 0}, 11}, {{183, 49}, 10, {128, 170}, 10}, {{135, 44}, 11, {128, 0}, 11},
										 {{167, 51}, 12, {0, 170}, 16}, {{89, 83}, 13, {256, 170}, 10}, {{79, 113}, 16, {0, 0}, 15},
										 {{48, 63}, 17, {256, 170}, 12}, {{116, 88}, 20, {0, 0}, 16}, {{197, 111}, 20, {0, 0}, 17}}};
	constexpr std::array<std::uint32_t, 8> kBeat{256, 282, 308, 334, 334, 308, 282, 256};
	const std::int32_t gone = std::max(pass - kGo + 1, 0);
	std::vector<FlatShown> out;
	for (const Paw &p : kPaws) {
		if (pass < p.from || gone > p.steps) {
			continue;
		}
		// A step is rounded to parts of a dot, and its sum cut to a whole one.
		const auto along = [&](std::size_t k) {
			const auto step = static_cast<std::int32_t>(std::lround(static_cast<double>((p.to[k] - p.at[k]) * kParts) / p.steps));
			return (p.at[k] * kParts + step * gone) >> kPartBits;
		};
		out.push_back({.at = {along(0), along(1)}, .size = kBeat[std::min(static_cast<std::size_t>(pass - p.from), kBeat.size() - 1)]});
	}
	return out;
}

// Helping Hand: two hands come to light, clap three times and part. The places are the screen's.
std::vector<FlatShown> handsAt(const FlatAim & /*aim*/, std::int32_t pass) {
	struct Part {
		std::int32_t first, until, moves;  // passes; `moves`: the last one before they move
		std::size_t sequence, second;	   // of the left hand and of the right one
		Dots left, right, leftStep, rightStep;
		bool mirrored, secondMirrored;
	};
	constexpr Dots kLeftMet{120, 80}, kRightMet{135, 80};
	constexpr std::array<Part, 4> kParts{{{0, 21, 15, 0, 1, {80, 50}, {180, 100}, {8, 6}, {-9, -4}, true, true},
										  {22, 28, 22, 0, 1, {180, 50}, {80, 100}, {-12, 6}, {11, -4}, false, false},
										  {29, 35, 29, 2, 2, {80, 75}, {180, 75}, {8, 1}, {-9, 1}, false, true},
										  {36, kHandsOver, 36, 2, 2, kLeftMet, kRightMet, {-11, 0}, {11, 0}, false, true}}};
	constexpr std::int32_t kMostSteps = 5, kParting = 3, kShuts = 7, kShutTime = 22, kFirstLight = 2, kFades = 40;
	const auto part = std::ranges::find_if(kParts, [&](const Part &p) { return pass >= p.first && pass < p.until; });
	if (part == kParts.end()) {
		return {};
	}
	const std::int32_t steps = std::clamp(pass - part->moves, 0, part == kParts.end() - 1 ? kParting : kMostSteps);
	const std::int32_t time = pass < kShuts ? 0 : kShutTime;	// the sequence's second picture
	const FlatLight now = light(pass < kFades ? pass + kFirstLight : kMostLight - 1 - (pass - kFades));
	const auto at = [&](Dots from, Dots step) { return Dots{from[0] + step[0] * steps, from[1] + step[1] * steps}; };
	return {{.sequence = part->sequence, .time = time, .at = at(part->left, part->leftStep), .mirrored = part->mirrored, .light = now},
			{.sequence = part->second, .time = time, .at = at(part->right, part->rightStep), .mirrored = part->secondMirrored, .light = now}};
}

// Baton Pass: a ball opens over the user, which goes into it; the ball shuts and leaves over the top.
std::vector<FlatShown> ballAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kShuts = 43, kLeaves = 88, kUp = 14;
	const bool shuts = pass >= kShuts;
	return {{.sequence = shuts ? std::size_t{1} : std::size_t{0}, .time = shuts ? pass - kShuts : 2 * pass,
			 .at = {aim.user[0], aim.user[1] - kUp * std::max(pass - kLeaves + 1, 0)}}};
}
FlatUser ballsUserAt(std::int32_t pass) {
	constexpr std::int32_t kFirst = 35, kSteps = 8;
	const std::int32_t step = std::clamp(pass - kFirst + 1, 0, kSteps);
	const auto size = static_cast<std::uint32_t>(kFullSize * (kSteps - step) / kSteps);
	return {.wide = size, .high = size, .up = step, .gone = step == kSteps};
}

// String Shot: a band of threads under the target's middle, in three places that flicker; all three stay, draw in and fade.
std::vector<FlatShown> stringAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kFirst = 8, kLower = 32, kApart = 4, kStay = 36, kDraws = 38, kDrawSteps = 10, kDrawn = 104, kFades = 92;
	const std::int32_t since = pass - kFirst, draws = std::clamp(since - kDraws + 1, 0, kDrawSteps);
	constexpr std::int32_t kSecondFrom = 4, kThirdFrom = 11, kThirdAround = 6;
	const std::array<bool, 3> there{since % 4 < 2, since >= kSecondFrom && since % 2 == 0,
									since >= kThirdFrom && (since + 1) % kThirdAround < 3};
	std::vector<FlatShown> out;
	for (std::int32_t n = 0; n < static_cast<std::int32_t>(there.size()); ++n) {
		if (since >= 0 && (since >= kStay || there[static_cast<std::size_t>(n)])) {
			out.push_back({.at = {aim.target[0], aim.target[1] + kLower - kApart * n},
						   .size = static_cast<std::uint32_t>(kFullSize - kDrawn * draws / kDrawSteps), .high = kFullSize,
						   .light = light(kMostLight - std::max(since - kFades + 1, 0))});
		}
	}
	return out;
}

// Follow Me: a finger goes about the user, behind it from right to left, and wags about its foot.
std::vector<FlatShown> pointsAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::array<std::int32_t, 10> kOut{5, 10, 15, 20, 24, 28, 32, 35, 38, 41};
	constexpr std::int32_t kWay = static_cast<std::int32_t>(kOut.size()), kHalf = 2 * kWay + 1, kLower = 12;
	constexpr std::array<std::int32_t, 28> kDegrees{5,	10, 15,	 20,  20,  10,	0, -10, -20, -20, -10, 0, 10, 20,
													20, 10, 0, -10, -20, -20, -10, 0, 10,  20,	20,	 10, 0, 0};
	constexpr std::int32_t kWags = 42;
	constexpr double kFootAside = -8, kFootLower = 15, kRound = 65536;
	const std::int32_t at = pass % kHalf, side = pass < kHalf ? 1 : -1;	 // the last pass of each half is the middle
	const std::int32_t right = pass >= 2 * kHalf || at == 2 * kWay ? 0 : side * kOut[static_cast<std::size_t>(at < kWay ? at : 2 * kWay - 1 - at)];
	const std::int32_t degrees = pass <= kWags ? 0 : kDegrees[std::min(static_cast<std::size_t>(pass - kWags - 1), kDegrees.size() - 1)];
	const double angle = degrees * std::numbers::pi / 180, c = std::cos(angle), s = std::sin(angle);
	const double across = kFootAside - kFootAside * c + kFootLower * s, down = kFootLower - kFootAside * s - kFootLower * c;
	return {{.sequence = aim.foe ? std::size_t{1} : std::size_t{0},
			 .at = {aim.user[0] + right + static_cast<std::int32_t>(std::lround(across)), aim.user[1] + kLower + static_cast<std::int32_t>(std::lround(down))},
			 .behind = pass >= kWay && pass < kHalf + kWay,
			 .turn = static_cast<std::int32_t>(std::lround(degrees * kRound / 360))}};
}

struct Bubble {
	Dots at;
	std::int32_t from;
};
constexpr std::array<Bubble, 6> kBubbles{{{{48, 8}, 0}, {{-48, 8}, 19}, {{41, -15}, 38}, {{-41, -15}, 49}, {{24, -33}, 60}, {{-24, -33}, 71}}};

// Torment: six speech bubbles come up about the user, one after another, and all burst together.
std::vector<FlatShown> bubblesAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kFoeLower = 14, kOpens = 55, kShown = 9, kBursts = 82;	// the sequence's time as it opens; passes
	std::vector<FlatShown> out;
	for (const Bubble &b : kBubbles) {
		const std::int32_t since = pass - (pass >= kBursts ? kBursts : b.from);
		if (pass >= b.from) {
			const bool shown = since >= kShown;
			out.push_back({.sequence = shown ? std::size_t{1} : std::size_t{0}, .time = shown ? 2 * (since - kShown) : kOpens + 2 * since,
						   .at = {aim.user[0] + b.at[0], aim.user[1] + b.at[1] + (aim.foe ? kFoeLower : 0)}, .mirrored = b.at[0] > 0});
		}
	}
	return out;
}

// The user is flat, and high, and itself again at each bubble.
FlatUser bubblesUserAt(std::int32_t pass) {
	constexpr std::array<Dots, 9> kSizes{{{256, 256}, {243, 230}, {230, 204}, {230, 204}, {255, 294}, {281, 384}, {281, 384}, {268, 320}, {256, 256}}};
	const auto last = std::ranges::find_if(kBubbles.rbegin(), kBubbles.rend(), [&](const Bubble &b) { return pass >= b.from; });
	if (last == kBubbles.rend() || pass - last->from >= static_cast<std::int32_t>(kSizes.size()) - 1) {
		return {};
	}
	const Dots &size = kSizes[static_cast<std::size_t>(pass - last->from)];
	return {.wide = static_cast<std::uint32_t>(size[0]), .high = static_cast<std::uint32_t>(size[1]), .onFoot = true};
}

// Grudge: six flames go round the user on a wavy ring, and stand as they fade.
std::vector<FlatShown> flamesAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kFlames = 6, kAround = 96, kFirst = 9, kStands = 47, kWaves = 5;	 // steps of 96 a turn
	const std::int32_t lower = aim.foe ? 22 : 8, way = aim.foe ? -1 : 1;
	const auto dots = [](double of) { return static_cast<std::int32_t>(std::floor(of + 1e-9)); };	 // down to a whole one
	constexpr double kWide = 50, kHigh = 10;
	constexpr std::array<FlatLight, 10> kLights{{{2, 13}, {4, 12}, {5, 10}, {7, 9}, {8, 7}, {10, 6}, {11, 4}, {13, 3}, {14, 1}, {16, 0}}};
	constexpr std::array<FlatLight, 10> kFades{{{14, 1}, {13, 3}, {11, 4}, {10, 6}, {8, 7}, {7, 9}, {5, 10}, {4, 12}, {2, 13}, {1, 15}}};
	constexpr std::int32_t kFadesFrom = 40, kLast = static_cast<std::int32_t>(kFades.size()) - 1;
	const FlatLight now = pass < kFadesFrom ? kLights[static_cast<std::size_t>(std::min(pass, kLast))] : kFades[static_cast<std::size_t>(std::min(pass - kFadesFrom, kLast))];
	std::vector<FlatShown> out;
	for (std::int32_t n = 0; n < kFlames; ++n) {
		const std::int32_t step = (kFirst + n * kAround / kFlames + std::min(pass, kStands)) % kAround;
		const double angle = 2 * std::numbers::pi * step / kAround;
		out.push_back({.time = 2 * pass,
					   .at = {aim.user[0] + dots(way * kWide * std::cos(angle)),
							  aim.user[1] + lower + dots(kHigh * std::cos(kWaves * angle))},
					   .behind = step > kAround / 2, .light = now});
	}
	return out;
}

// Fissure: the ground opens behind the target, as the sequence has it.
std::vector<FlatShown> crackAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kHigher = 16;
	return {{.time = pass, .at = {aim.target[0], aim.target[1] - kHigher}, .behind = true}};
}

// Kinesis: a spoon comes to light beside its user, goes half round it and back to its middle, bends there and fades; two
// white ones come after it.
std::vector<FlatShown> spoonsAt(const FlatAim &aim, std::int32_t pass) {
	// From the middle of the player's own, as the game had it in memory.
	constexpr std::array<Dots, 30> kWay{{{-32, 1}, {-31, 2}, {-28, 3}, {-25, 4}, {-21, 5}, {-17, 6}, {-12, 7}, {-6, 7}, {-1, 7}, {5, 7},
										 {10, 7}, {15, 7}, {20, 6}, {24, 5}, {27, 4}, {30, 3}, {31, 2}, {32, 1}, {31, 0}, {31, 0},
										 {32, 0}, {31, 1}, {30, 2}, {27, 4}, {24, 5}, {20, 6}, {16, 6}, {11, 7}, {5, 7}, {0, 8}}};
	constexpr std::int32_t kWhole = 32, kGoes = 32, kBends = 80, kFades = 175, kLights = 31, kLastSeen = kWay.size();
	constexpr std::array<std::int32_t, 2> kAfter{9, 17};
	const auto at = [&](std::int32_t step) {
		const Dots from = kWay[static_cast<std::size_t>(std::clamp(step, 0, kLastSeen - 1))];
		const std::int32_t turned = from[0] == kWhole ? -kWhole : -from[0] - 1;	 // a foe's is turned round before it is rounded down
		return Dots{aim.user[0] + (aim.foe ? turned : from[0]), aim.user[1] + from[1]};
	};
	std::vector<FlatShown> out;
	for (const std::int32_t later : kAfter) {
		if (const std::int32_t step = pass - kGoes - later; step >= 0 && step <= kLastSeen) {
			out.push_back({.at = at(step), .light = light(kFullLight, kFullLight)});
		}
	}
	const std::int32_t own = std::min(pass + 1, kLights) - std::max(pass - kFades, 0);
	out.push_back({.time = std::max(pass - kBends, 0), .at = at(pass - kGoes),
				   .light = light(std::min(own, kFullLight), std::min(kLights - own, kFullLight))});
	return out;
}

// Trick: two cups come down, change places five times, each half round the other, and fade. They start from where the one
// before ended.
std::vector<FlatShown> cupsAt(const FlatAim &aim, std::int32_t pass) {
	constexpr std::int32_t kFirst = 47, kTurns = 5, kTurn = 12, kSteps = 10, kStarts = 50, kFades = 108, kHigh = 40, kParts = 4096, kFaded = 2;
	constexpr Dots kByUser{36, -6}, kByTarget{-12, 43};
	constexpr std::array<std::int32_t, kTurns> kAbove{0, 1, 0, 0, 0};	// which of the two goes over the other
	if (pass < kFirst) {
		return {};
	}
	std::array<Dots, 2> at{Dots{aim.user[0] + kByUser[0], aim.user[1] + kByUser[1]}, Dots{aim.target[0] + kByTarget[0], aim.target[1] + kByTarget[1]}};
	for (std::int32_t turn = 0; turn < kTurns; ++turn) {
		const std::int32_t step = std::clamp(pass - kStarts - turn * kTurn, 0, kSteps);
		const std::array<Dots, 2> from = at;
		for (std::size_t n = 0; n < at.size() && step > 0; ++n) {
			const auto arc = std::lround(std::sin(static_cast<double>(step * 18 * 65535 / 360 >> 4) * 2 * std::numbers::pi / kParts) * kParts);
			for (std::size_t k = 0; k < 2; ++k) {
				const auto share = std::lround(static_cast<double>((from[n ^ 1][k] - from[n][k]) * kParts) / kSteps);
				at[n][k] = static_cast<std::int32_t>((from[n][k] * kParts + share * step) >> 12);
			}
			const bool above = static_cast<std::int32_t>(n) == kAbove[static_cast<std::size_t>(turn)];
			at[n][1] += static_cast<std::int32_t>((above ? -kHigh : kHigh) * arc >> 12);
		}
	}
	const std::int32_t gone = std::min(kFaded * std::max(pass - kFades, 0), kFullLight);
	std::vector<FlatShown> out;
	for (const Dots &cup : at) {
		out.push_back({.time = pass - kFirst + 1, .at = cup, .light = light(kFullLight - gone, gone)});
	}
	return out;
}

// Its user goes down on its feet, up, and back to its size.
FlatUser cupsUserAt(std::int32_t pass) {
	constexpr std::array<std::uint32_t, 18> kHigh{246, 236, 227, 217, 207, 198, 188, 179, 179, 179, 221, 264, 307, 307, 307, 290, 273, 256};
	return pass < 1 || pass > static_cast<std::int32_t>(kHigh.size())
			   ? FlatUser{}
			   : FlatUser{.high = kHigh[static_cast<std::size_t>(pass - 1)], .onFoot = true};
}

}  // namespace pt::apps
