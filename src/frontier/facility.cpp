#include "frontier/facility.h"

#include <algorithm>
#include <format>

#include "script/tower_team.h"

namespace pt::frontier {

namespace {

// The trainers' range for a round (frontier-factory.md, A new set): [lo, hi), the last battle's (positions 6 and 13)
// from its own row. Rounds past the last row use it. Round 0's are `confirmed` for both facilities
// (tools/harness/frontier_factory_set.py, frontier_castle_set.py); the others are the explainer's reading
// (factory-battle-setup.txt part 2, castle-battle-setup.txt part 3).
struct Range {
	std::uint16_t lo, hi;
};
constexpr std::array<Range, 8> kNormalTrainers{
	{{0, 99}, {80, 119}, {100, 139}, {120, 159}, {140, 179}, {160, 199}, {180, 219}, {200, 299}}};
constexpr std::array<Range, 8> kLastTrainers{
	{{100, 119}, {120, 139}, {140, 159}, {160, 179}, {180, 199}, {200, 219}, {220, 239}, {200, 299}}};
constexpr std::array<std::size_t, 2> kLastPositions{6, 13};
constexpr std::uint8_t kSetBattles = 7;

std::uint16_t trainerAt(const FacilityRule &rule, std::uint8_t mode, std::uint16_t setsCleared, std::size_t position,
						std::uint16_t draw) {
	const std::size_t round = std::min<std::size_t>(setsCleared, kNormalTrainers.size() - 1);
	const unsigned number = static_cast<unsigned>(kSetBattles * round + position + 1);
	if (mode < rule.leaderModes) {
		if (const auto leader = std::ranges::find(rule.leaders, number, &Leader::number);
			leader != rule.leaders.end()) {
			return leader->trainer;
		}
	}
	const Range r = std::ranges::contains(kLastPositions, position) ? kLastTrainers[round] : kNormalTrainers[round];
	return static_cast<std::uint16_t>(r.lo + draw % (r.hi - r.lo));
}

}  // namespace

Result<std::uint32_t *> fieldSeedOf(Machine &m) {
	if (!m.input() || !m.input()->towerSets) {
		return std::unexpected(Error{std::format("{} needs the Frontier's sets", m.command())});
	}
	std::optional<std::uint32_t> &kept = m.field().fieldSeed;
	if (!kept && m.input()->fieldSeed) {
		kept = m.input()->fieldSeed;
	}
	if (!kept) {
		return std::unexpected(Error{std::format("{} needs the field generator's state", m.command())});
	}
	return &*kept;
}

std::uint16_t fieldDraw(std::uint32_t &seed) {
	constexpr std::uint32_t kMultiplier = 0x41C64E6Du, kIncrement = 0x6073u, kHighShift = 16;
	seed = seed * kMultiplier + kIncrement;
	return static_cast<std::uint16_t>(seed >> kHighShift);
}

void drawTrainers(std::span<std::uint16_t> trainers, const FacilityRule &rule, std::uint8_t mode,
				  std::uint16_t setsCleared, std::uint32_t &seed) {
	for (std::size_t p = 0; p < trainers.size(); ++p) {
		do {
			trainers[p] = trainerAt(rule, mode, setsCleared, p, fieldDraw(seed));
		} while (std::ranges::contains(trainers.first(p), trainers[p]));
	}
}

script::TowerFoeMon facilityMember(std::uint16_t s, std::uint8_t ivs, std::uint32_t &seed,
								   const script::Input::FacilitySets &data) {
	constexpr unsigned kHalf = 16;
	const std::uint32_t low = fieldDraw(seed);
	const std::uint32_t trainerId = low | std::uint32_t{fieldDraw(seed)} << kHalf;
	return script::facilityMember(data.sets[s], trainerId, ivs, [&seed] { return fieldDraw(seed); });
}

}  // namespace pt::frontier
