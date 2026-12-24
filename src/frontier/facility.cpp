#include "frontier/facility.h"

#include <algorithm>
#include <format>
#include <vector>

#include "script/tower_team.h"

namespace pt::frontier {

namespace {

// The trainers' range for a round (frontier-factory.md, A new set): [lo, hi), the last battle's (positions 6 and 13)
// from its own row. Rounds past the last row use it. Round 0's are `confirmed` for both facilities
// (tools/harness/frontier_factory_set.py, frontier_castle_set.py); the others `likely` (frontier-castle.md, A new
// set).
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

// The IVs of a trainer's team, by its index (frontier-castle.md, A new set: 3 below 100 `confirmed`, the rest
// `likely`).
struct IvStep {
	std::uint16_t below;
	std::uint8_t ivs;
};
constexpr std::array<IvStep, 7> kIvs{{{100, 3}, {120, 6}, {140, 9}, {160, 12}, {180, 15}, {200, 18}, {220, 21}}};
constexpr std::uint8_t kTopIvs = 31;
constexpr unsigned kRejections = 50;

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

Result<Flow> showFoeLine(Machine &m, std::span<const std::uint16_t> trainers, std::uint8_t battle, std::uint8_t k) {
	constexpr std::size_t kSetBattles = 7;
	const std::size_t at = battle + kSetBattles * k;
	if (k > 1 || at >= trainers.size()) {
		return std::unexpected(Error{std::format("{}: foe {} at battle {}", m.command(), k, battle)});
	}
	m.state().boxOpen = true;
	m.state().text = BoxText{static_cast<std::uint16_t>(kLinesPerTrainer * trainers[at]), Printing::AtSpeed,
							 kTrainerLines};
	return Flow::Yield;
}

std::uint32_t facilityAi(std::uint16_t setsCleared, bool leader) {
	constexpr std::uint16_t kFirstFlag = 2, kEveryFlag = 4;
	constexpr std::uint32_t kEvery = 7;
	return leader || setsCleared >= kEveryFlag ? kEvery : setsCleared >= kFirstFlag ? 1 : 0;
}

std::uint8_t facilityIvs(std::uint16_t trainer) {
	const auto step = std::ranges::find_if(kIvs, [&](const IvStep &v) { return trainer < v.below; });
	return step == kIvs.end() ? kTopIvs : step->ivs;
}

Result<void> drawFacilityTeam(std::uint16_t trainer, std::span<std::uint16_t> foes,
							  std::span<script::TowerFoeMon> mons, std::uint32_t &seed,
							  const script::Input::FacilitySets &data) {
	if (trainer >= data.trainers.size() || data.trainers[trainer].sets.empty()) {
		return fail(std::format("trainer {} has no sets", trainer));
	}
	const std::vector<std::uint16_t> &list = data.trainers[trainer].sets;
	std::vector<std::uint16_t> species, items;
	unsigned rejected = 0;
	for (std::size_t k = 0; k < foes.size();) {
		const std::uint16_t s = list[fieldDraw(seed) % list.size()];
		if (s >= data.sets.size()) {
			return fail(std::format("trainer {} names set {}, past the sets", trainer, s));
		}
		const formats::frontier::FacilitySet &set = data.sets[s];
		if (rejected < kRejections &&
			(std::ranges::contains(species, set.species) || std::ranges::contains(items, set.item))) {
			++rejected;
			continue;
		}
		foes[k++] = s;
		species.push_back(set.species);
		items.push_back(set.item);
	}
	for (std::size_t k = 0; k < foes.size() && k < mons.size(); ++k) {
		mons[k] = facilityMember(foes[k], facilityIvs(trainer), seed, data);
	}
	return {};
}

Result<void> copyFacilityParty(std::span<script::FacilityMember> out, std::span<const std::uint8_t> slots,
							   const script::Input &in, std::string_view who) {
	if (!in.facilityParty) {
		return fail(std::format("{} needs the party", who));
	}
	for (std::size_t k = 0; k < out.size() && k < slots.size(); ++k) {
		const std::uint8_t slot = slots[k];
		if (slot >= in.facilityParty->size() || (*in.facilityParty)[slot].egg) {
			return fail(std::format("{}: party slot {} has no Pokémon that can enter", who, slot));
		}
		out[k] = (*in.facilityParty)[slot];
		out[k].item = 0;
	}
	return {};
}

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
