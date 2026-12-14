#include "sim/contest.h"

#include <algorithm>
#include <format>
#include <vector>

namespace pt::sim::contest {

namespace {

constexpr std::size_t kRankRows = kLinkRank + 1;
// The condition values a Visual score counts, by rank: Normal, Great, Ultra, Master, link.
constexpr std::array<std::array<int, 8>, kRankRows> kConditionSteps{{
	{10, 20, 30, 40, 50, 60, 70, 80},
	{90, 110, 130, 150, 170, 190, 210, 230},
	{170, 200, 230, 260, 290, 320, 350, 380},
	{320, 360, 400, 440, 480, 520, 560, 600},
	{100, 200, 300, 400, 450, 500, 550, 600},
}};
// The dress-up values past which a Visual score counts one more, by rank.
constexpr std::array<std::array<int, 3>, kRankRows> kDressUpSteps{{
	{3, 5, 8},
	{5, 10, 15},
	{7, 15, 23},
	{10, 20, 30},
	{10, 20, 30},
}};
// The scarves are items kFirstScarf + category.
constexpr std::uint16_t kFirstScarf = 260;
constexpr int kOwnScarfPercent = 110, kNeighbourScarfPercent = 105, kNoScarfPercent = 100;

// Each round's weight by mode, in hundredths of a percent, by Round; a round the mode does not have weighs 0.
constexpr std::uint8_t kModes = 9;
constexpr std::array<std::array<int, kRounds>, kModes> kWeights{{
	{6000, 0, 4000},
	{7000, 3000, 0},
	{3333, 3333, 3333},
	{10000, 0, 0},
	{10000, 0, 0},
	{0, 10000, 0},
	{0, 10000, 0},
	{0, 0, 10000},
	{0, 0, 10000},
}};
constexpr int kWeightWhole = 10000, kPointsWhole = 192, kPercent = 100;

int points(int weight) { return (weight * kPointsWhole + kWeightWhole / 2) / kWeightWhole; }

std::uint8_t neighbour(std::uint8_t category, int by) {
	return static_cast<std::uint8_t>((category + kCategories + by) % kCategories);
}

}  // namespace

bool hasRound(std::uint8_t mode, Round round) {
	return mode < kModes && kWeights[mode][static_cast<std::size_t>(round)] != 0;
}

int conditionValue(const Condition &c, std::uint8_t category) {
	category %= kCategories;
	const std::uint8_t before = neighbour(category, -1), after = neighbour(category, 1);
	const int value = c.stats[category] + (c.stats[before] + c.stats[after] + c.sheen) / 2;
	int percent = kNoScarfPercent;
	if (c.heldItem == kFirstScarf + category) {
		percent = kOwnScarfPercent;
	} else if (c.heldItem == kFirstScarf + before || c.heldItem == kFirstScarf + after) {
		percent = kNeighbourScarfPercent;
	}
	return value * percent / kPercent;
}

rom::Result<ThemePoints> readThemePoints(rom::Bytes member) {
	if (member.size() < kAccessories) {
		return std::unexpected(rom::Error{std::format("a contest theme: {} bytes, not {}", member.size(), kAccessories)});
	}
	ThemePoints out{};
	std::copy_n(member.begin(), kAccessories, out.begin());
	return out;
}

rom::Result<int> dressUpValue(const ThemePoints &theme, std::span<const std::uint8_t> worn) {
	if (worn.size() > kWornAtMost) {
		return std::unexpected(rom::Error{std::format("{} accessories worn, more than {}", worn.size(), kWornAtMost)});
	}
	int sum = 0;
	for (const std::uint8_t a : worn) {
		if (a >= theme.size()) {
			return std::unexpected(rom::Error{std::format("accessory {} is past the theme's table", a)});
		}
		sum += theme[a];
	}
	return sum;
}

int visualScore(std::uint8_t rank, int condition, int dressUp) {
	const std::size_t row = std::min<std::size_t>(rank, kLinkRank);
	const auto reached = std::ranges::count_if(kConditionSteps[row], [&](int s) { return condition >= s; });
	if (dressUp == 0) {
		return static_cast<int>(reached);
	}
	const auto passed = std::ranges::count_if(kDressUpSteps[row], [&](int s) { return dressUp > s; });
	return static_cast<int>(reached + 1 + passed);
}

std::array<int, kEntrants> totals(std::uint8_t mode, const Scores &scores) {
	std::array<int, kEntrants> out{};
	if (mode >= kModes) {
		return out;
	}
	for (std::size_t r = 0; r < kRounds; ++r) {
		const int weight = kWeights[mode][r];
		if (weight == 0) {
			continue;
		}
		// A round where the best is 0 gives every entrant 0 (a guess: the game divides by it).
		const int best = *std::ranges::max_element(scores[r]);
		if (best <= 0) {
			continue;
		}
		const int factor = weight / best;
		std::array<int, kEntrants> roundPoints{};
		for (std::size_t k = 0; k < kEntrants; ++k) {
			roundPoints[k] = (scores[r][k] * factor + kPercent / 2) / kPercent;
		}
		const int bestPoints = *std::ranges::max_element(roundPoints);
		for (std::size_t k = 0; k < kEntrants; ++k) {
			const int percent = bestPoints > 0 ? kPercent * roundPoints[k] / bestPoints : 0;
			out[k] += percent * points(weight) / kPercent;
		}
	}
	return out;
}

std::array<std::uint8_t, kEntrants> places(const std::array<int, kEntrants> &totals,
										   const std::array<std::uint16_t, kEntrants> &ties) {
	std::array<std::uint8_t, kEntrants> order{0, 1, 2, 3};
	const auto ahead = [&](std::uint8_t a, std::uint8_t b) {
		return totals[a] > totals[b] || (totals[a] == totals[b] && ties[a] > ties[b]);
	};
	std::ranges::stable_sort(order, ahead);
	std::array<std::uint8_t, kEntrants> out{};
	for (std::uint8_t p = 0; p < kEntrants; ++p) {
		out[order[p]] = p;
	}
	return out;
}

std::array<std::uint8_t, kEntrants> Draws::positions() {
	std::vector<std::uint8_t> left{0, 1, 2, 3};
	std::array<std::uint8_t, kEntrants> out{};
	for (auto &p : out) {
		const auto at = field_.next() % left.size();
		p = left[at];
		left.erase(left.begin() + static_cast<std::ptrdiff_t>(at));
	}
	return out;
}

Draws::ChoiceDraws Draws::choice() {
	ChoiceDraws out;
	for (auto &d : out.moves) {
		d = field_.next();
	}
	for (auto &d : out.judges) {
		d = field_.next();
	}
	return out;
}

std::uint8_t Draws::avoidance() { return static_cast<std::uint8_t>(field_.next() & 0xFF); }

std::array<std::uint16_t, kEntrants> Draws::danceSeeds(std::uint8_t humans) {
	std::array<std::uint16_t, kEntrants> out{};
	for (std::size_t k = humans; k < out.size(); ++k) {
		out[k] = field_.next();
	}
	return out;
}

std::array<std::uint16_t, kEntrants> Draws::ties() {
	std::array<std::uint16_t, kEntrants> out{};
	for (auto &t : out) {
		t = field_.next();
	}
	return out;
}

}  // namespace pt::sim::contest
