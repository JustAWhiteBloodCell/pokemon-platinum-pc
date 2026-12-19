#include "script/tower_team.h"

#include <algorithm>
#include <bit>
#include <format>
#include <vector>

#include "script/command_parts.h"

namespace pt::script {

TowerFoeMon facilityMember(const formats::frontier::FacilitySet &set, std::uint32_t trainerId, std::uint8_t ivs,
						   const std::function<std::uint16_t()> &draw) {
	constexpr std::uint8_t kFullFriendship = 255;
	constexpr unsigned kEffortTotal = 510, kEffortMost = 255, kNatures = 25, kShinyBelow = 8, kHalf = 16;
	constexpr std::uint16_t kFrustration = 218;
	TowerFoeMon p;
	p.species = set.species;
	p.form = set.form;
	p.item = set.item;
	p.moves = set.moves;
	p.trainerId = trainerId;
	const auto shiny = [&](std::uint32_t pid) {
		return ((trainerId >> kHalf ^ (trainerId & 0xFFFF) ^ pid >> kHalf ^ (pid & 0xFFFF)) & 0xFFFF) < kShinyBelow;
	};
	do {
		const std::uint32_t lo = draw();
		p.personality = lo | std::uint32_t{draw()} << kHalf;
	} while (p.personality % kNatures != set.nature || shiny(p.personality));
	p.ivs = ivs;
	const unsigned flagged = static_cast<unsigned>(std::popcount(set.effortStats));
	for (std::size_t stat = 0; stat < kTowerStats; ++stat) {
		p.effort[stat] = static_cast<std::uint8_t>(
			(set.effortStats >> stat & 1) != 0 ? std::min(kEffortTotal / flagged, kEffortMost) : 0);
	}
	p.friendship = std::ranges::contains(set.moves, kFrustration) ? 0 : kFullFriendship;
	return p;
}

Result<TowerFoe> buildTowerTeam(std::uint32_t &random, const Input::FacilitySets &data, std::uint16_t trainer,
								std::uint8_t size, std::span<const std::uint16_t> takenSpecies,
								std::span<const std::uint16_t> takenItems, std::string_view who) {
	struct IvStep {
		std::uint16_t below;
		std::uint8_t ivs;
	};
	constexpr std::array<IvStep, 7> kIvs{{{100, 3}, {120, 6}, {140, 9}, {160, 12}, {180, 15}, {200, 18}, {220, 21}}};
	constexpr std::uint8_t kTopIvs = 31;
	constexpr std::array<std::uint16_t, kTowerTeam> kReplacedItems{213, 157, 234, 217};
	constexpr unsigned kItemTries = 50, kHalf = 16;
	if (size > kTowerTeam) {
		return fail(std::format("{}: a team of {}", who, size));
	}
	if (trainer >= data.trainers.size() || data.trainers[trainer].sets.empty()) {
		return fail(std::format("{}: trainer {} has no sets", who, trainer));
	}
	const formats::frontier::FacilityTrainer &list = data.trainers[trainer];
	std::vector<const formats::frontier::FacilitySet *> picked;
	std::vector<std::uint16_t> species(takenSpecies.begin(), takenSpecies.end());
	std::vector<std::uint16_t> items(takenItems.begin(), takenItems.end());
	unsigned itemTries = 0;
	while (picked.size() < size) {
		const std::uint16_t s = list.sets[towerDraw(random) % list.sets.size()];
		if (s >= data.sets.size()) {
			return fail(std::format("{}: trainer {} names set {}, past the sets", who, trainer, s));
		}
		const formats::frontier::FacilitySet &set = data.sets[s];
		if (std::ranges::contains(species, set.species)) {
			continue;
		}
		if (itemTries < kItemTries && set.item != 0 && std::ranges::contains(items, set.item)) {
			++itemTries;
			continue;
		}
		picked.push_back(&set);
		species.push_back(set.species);
		items.push_back(set.item);
	}
	TowerFoe team{trainer, list.trainerClass, {}};
	const std::uint32_t low = towerDraw(random);
	const std::uint32_t trainerId = low | std::uint32_t{towerDraw(random)} << kHalf;
	const auto ivStep = std::ranges::find_if(kIvs, [&](const IvStep &v) { return trainer < v.below; });
	const std::uint8_t ivs = ivStep == kIvs.end() ? kTopIvs : ivStep->ivs;
	for (std::size_t k = 0; k < picked.size(); ++k) {
		TowerFoeMon &p = team.team[k];
		p = facilityMember(*picked[k], trainerId, ivs, [&random] { return towerDraw(random); });
		if (itemTries >= kItemTries) {
			p.item = kReplacedItems[k];
		}
	}
	return team;
}

}  // namespace pt::script
