#include "sim/day_care.h"

#include <algorithm>
#include <format>

#include "sim/battle/party.h"

namespace pt::sim::day_care {
namespace {

Error fail(std::string why) { return Error{"the Day Care: " + std::move(why)}; }

bool inGroup(const formats::SpeciesRecord &r, std::uint8_t group) {
	return r.eggGroups[0] == group || r.eggGroups[1] == group;
}

// The level `experience` reaches on `table`, from 1, at most 100.
std::uint8_t levelAt(const formats::ExperienceTable &table, std::uint32_t experience) {
	std::uint8_t level = 1;
	while (level < 100 && experience >= table[level + 1u]) {
		++level;
	}
	return level;
}

}  // namespace

std::uint8_t compatibility(const DayCare &d, const battle::Data &data) {
	if (!d.slots[0] || !d.slots[1]) {
		return 0;
	}
	const battle::Battler &a = d.slots[0]->pokemon, &b = d.slots[1]->pokemon;
	if (a.species >= data.species.size() || b.species >= data.species.size()) {
		return 0;
	}
	const formats::SpeciesRecord &ra = data.species[a.species], &rb = data.species[b.species];
	const bool sameTrainer = a.trainerId == b.trainerId;
	if (inGroup(ra, kNoEggsGroup) || inGroup(rb, kNoEggsGroup)) {
		return 0;
	}
	const bool dittoA = inGroup(ra, kDittoGroup), dittoB = inGroup(rb, kDittoGroup);
	if (dittoA && dittoB) {
		return 0;
	}
	if (dittoA || dittoB) {
		return sameTrainer ? kOneDittoSameTrainer : kOneDittoOtherTrainer;
	}
	const std::uint8_t ga = battle::genderOf(a, data), gb = battle::genderOf(b, data);
	if (ga == gb || ga == formats::kGenderless || gb == formats::kGenderless) {
		return 0;
	}
	const bool shared = inGroup(rb, ra.eggGroups[0]) || inGroup(rb, ra.eggGroups[1]);
	if (!shared) {
		return 0;
	}
	if (a.species == b.species) {
		return sameTrainer ? kSameSpeciesSameTrainer : kSameSpeciesOtherTrainer;
	}
	return sameTrainer ? kOtherSpeciesSameTrainer : kOtherSpeciesOtherTrainer;
}

std::uint16_t compatibilityMessage(std::uint8_t compatibility) {
	switch (compatibility) {
	case kSameSpeciesOtherTrainer: return 0;
	case kSameSpeciesSameTrainer: return 1;
	case kOtherSpeciesSameTrainer: return 2;
	case 0: return 3;
	default: return 0;
	}
}

std::uint16_t count(const DayCare &d) {
	if (d.egg != 0) {
		return 1;
	}
	const auto left = static_cast<std::uint16_t>(std::ranges::count_if(d.slots, [](const auto &s) { return s.has_value(); }));
	return left == 0 ? 0 : static_cast<std::uint16_t>(left + 1);
}

std::optional<std::uint8_t> levelWithGain(const Slot &s, const battle::Data &data) {
	const battle::Battler &b = s.pokemon;
	if (b.species >= data.species.size() || data.species[b.species].growthRate >= data.growth.size()) {
		return std::nullopt;
	}
	const formats::ExperienceTable &table = data.growth[data.species[b.species].growthRate];
	return levelAt(table, std::min(b.experience + s.gained, table[100]));
}

std::optional<std::uint8_t> levelsGained(const Slot &s, const battle::Data &data) {
	const auto level = levelWithGain(s, data);
	if (!level) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(*level > s.pokemon.level ? *level - s.pokemon.level : 0);
}

void step(DayCare &d, Lcg &field, Twister &twister, const battle::Data &data) {
	for (auto &slot : d.slots) {
		if (slot) {
			++slot->gained;
		}
	}
	if (d.egg != 0 || !d.slots[0] || !d.slots[1] || (d.slots[1]->gained & 0xFF) != kRollByte) {
		return;
	}
	constexpr std::uint32_t kPercent = 100, kDrawMax = 0xFFFF;
	const std::uint8_t chance = compatibility(d, data);
	if (chance <= field.next() * kPercent / kDrawMax) {
		return;
	}
	const battle::Battler &a = d.slots[0]->pokemon, &b = d.slots[1]->pokemon;
	const bool eitherDitto = a.species == kDitto || b.species == kDitto;
	const bool bMother = eitherDitto ? b.species == kDitto : battle::genderOf(b, data) == formats::kFemale;
	const battle::Battler &mother = bMother ? b : a;
	if (mother.item == kEverstone && field.next() < kEverstoneDraw) {
		std::uint32_t personality = 0;
		for (std::size_t i = 0; i < kEverstoneTries; ++i) {
			personality = twister.next();
			if (personality % kNatures == mother.personality % kNatures && personality != 0) {
				break;
			}
		}
		d.egg = personality;
		return;
	}
	d.egg = twister.next();
}

Result<void> leave(DayCare &d, std::vector<battle::Battler> &party, std::size_t member) {
	if (member >= party.size()) {
		return std::unexpected(fail(std::format("no party member {} to leave", member)));
	}
	const auto empty = std::ranges::find_if(d.slots, [](const auto &s) { return !s.has_value(); });
	if (empty == d.slots.end()) {
		return std::unexpected(fail("both slots are filled"));
	}
	*empty = Slot{party[member], 0};
	party.erase(party.begin() + static_cast<std::ptrdiff_t>(member));
	return {};
}

Result<std::uint16_t> takeBack(DayCare &d, std::vector<battle::Battler> &party, std::size_t slot,
							   const battle::Data &data) {
	constexpr std::size_t kPartyMost = 6;
	if (slot >= kSlots || !d.slots[slot]) {
		return std::unexpected(fail(std::format("slot {} is empty", slot)));
	}
	if (party.size() >= kPartyMost) {
		return std::unexpected(fail("the party is full"));
	}
	const auto level = levelWithGain(*d.slots[slot], data);
	if (!level || d.slots[slot]->pokemon.species >= data.learnsets.size()) {
		return std::unexpected(fail(std::format("no species {} or growth rate", d.slots[slot]->pokemon.species)));
	}
	battle::Battler b = d.slots[slot]->pokemon;
	const formats::SpeciesRecord &record = data.species[b.species];
	if (b.level < 100) {
		const formats::ExperienceTable &table = data.growth[record.growthRate];
		b.experience = std::min(b.experience + d.slots[slot]->gained, table[100]);
		for (std::uint8_t at = static_cast<std::uint8_t>(b.level + 1); at <= *level; ++at) {
			for (const formats::LearnedMove &m : data.learnsets[b.species]) {
				if (m.level != at || std::ranges::find(b.moves, m.move) != b.moves.end()) {
					continue;
				}
				if (m.move >= data.moves.size()) {
					return std::unexpected(fail(std::format("no move {}", m.move)));
				}
				auto empty = std::ranges::find(b.moves, std::uint16_t{0});
				if (empty == b.moves.end()) {
					// All four known: the first is pushed out and the rest move up.
					std::shift_left(b.moves.begin(), b.moves.end(), 1);
					std::shift_left(b.pp.begin(), b.pp.end(), 1);
					empty = b.moves.end() - 1;
				}
				*empty = m.move;
				b.pp[static_cast<std::size_t>(empty - b.moves.begin())] = data.moves[m.move].pp;
			}
		}
		b.level = *level;
	}
	battle::setStats(b, record);
	b.hp = b.maxHp;
	b.status = 0;
	const std::uint16_t species = b.species;
	party.push_back(b);
	d.slots[slot].reset();
	if (!d.slots[0] && d.slots[1]) {
		d.slots[0] = std::exchange(d.slots[1], std::nullopt);
	}
	return species;
}

}  // namespace pt::sim::day_care
