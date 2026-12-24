// The Battle Frontier's battles in play (frontier-scripts.md, The Frontier's battles): the party's copies and the foes
// the facility built, as battlers, and 135's battle begun and ended.

#include <algorithm>
#include <format>
#include <utility>

#include "apps/play_frontier.h"
#include "sim/battle/party.h"

namespace pt::apps {

namespace {

constexpr std::uint8_t kFacilityLevel = 50;
constexpr unsigned kIvBits = 5;

rom::Result<const formats::SpeciesRecord *> recordOf(std::uint16_t species, const sim::battle::Data &data) {
	if (species == 0 || species >= data.species.size() || data.species[species].growthRate >= data.growth.size()) {
		return std::unexpected(rom::Error{std::format("no species {} or its growth rate", species)});
	}
	return &data.species[species];
}

}  // namespace

rom::Result<sim::battle::Battler> facilityCopy(sim::battle::Battler b, const sim::battle::Data &data) {
	if (b.egg || b.level <= kFacilityLevel) {
		return b;
	}
	auto record = recordOf(b.species, data);
	if (!record) {
		return std::unexpected(record.error());
	}
	const std::uint16_t hp = b.hp, lost = static_cast<std::uint16_t>(b.maxHp - std::min(b.hp, b.maxHp));
	b.level = kFacilityLevel;
	b.experience = data.growth[(*record)->growthRate][kFacilityLevel];
	sim::battle::setStats(b, **record);
	b.hp = hp == 0 ? 0 : static_cast<std::uint16_t>(b.maxHp > lost ? b.maxHp - lost : 1);
	return b;
}

rom::Result<sim::battle::Battler> facilityFoe(const script::TowerFoeMon &mon, std::uint8_t level,
											  const sim::battle::Data &data) {
	if (mon.form != 0) {
		return std::unexpected(rom::Error{std::format("a Frontier foe {} of form {} is not played", mon.species,
													  mon.form)});
	}
	auto record = recordOf(mon.species, data);
	if (!record) {
		return std::unexpected(record.error());
	}
	sim::battle::Battler b;
	b.species = mon.species;
	b.types = (*record)->types;
	b.level = level;
	b.moves = mon.moves;
	for (std::size_t k = 0; k < b.moves.size(); ++k) {
		b.pp[k] = b.moves[k] != 0 && b.moves[k] < data.moves.size() ? data.moves[b.moves[k]].pp : 0;
	}
	b.personality = mon.personality;
	for (unsigned stat = 0; stat < script::kTowerStats; ++stat) {
		b.ivs |= std::uint32_t{mon.ivs} << (kIvBits * stat);
	}
	b.effort = mon.effort;
	b.item = mon.item;
	b.ability = sim::battle::abilityOf(**record, mon.personality);
	b.friendship = mon.friendship;
	sim::battle::setStats(b, **record);
	b.hp = b.maxHp;
	return b;
}

rom::Result<void> beginFrontierBattle(sim::wild::State &wild, const sim::wild::World &world,
									  const script::ScriptState &field) {
	if (!field.frontier || !field.frontier->battle || wild.battle || wild.doubles) {
		return {};
	}
	const frontier::FacilityBattle &asked = *field.frontier->battle;
	sim::wild::FacilityStart start;
	start.aiFlags = asked.aiFlags;
	if (!asked.copies.empty() && asked.copies.size() != asked.members.size()) {
		return std::unexpected(rom::Error{std::format("a Frontier battle of {} members and {} copies",
													  asked.members.size(), asked.copies.size())});
	}
	for (std::size_t k = 0; k < asked.members.size(); ++k) {
		const std::uint8_t slot = asked.members[k];
		if (slot >= wild.party.size()) {
			return std::unexpected(rom::Error{std::format("135: no party member {}", slot)});
		}
		auto copy = facilityCopy(wild.party[slot], world.battle);
		if (!copy) {
			return std::unexpected(copy.error());
		}
		if (!asked.copies.empty()) {
			const script::FacilityMember &kept = asked.copies[k];
			copy->hp = std::min(kept.hp, copy->maxHp);
			copy->pp = kept.pp;
			copy->status = kept.status;
			copy->item = kept.item;
		}
		start.party.push_back(*copy);
	}
	for (std::size_t k = 0; k < asked.foes.size(); ++k) {
		const std::uint8_t level = k < asked.foeLevels.size() ? asked.foeLevels[k] : kFacilityLevel;
		auto foe = facilityFoe(asked.foes[k], level, world.battle);
		if (!foe) {
			return std::unexpected(foe.error());
		}
		start.foes.push_back(*foe);
	}
	if (auto begun = sim::wild::beginFacility(wild, world, start); !begun) {
		return std::unexpected(rom::Error{"135: " + begun.error().message});
	}
	return {};
}

void endFrontierBattle(script::ScriptState &field, sim::wild::Outcome last,
					   std::vector<script::FacilityMember> fought) {
	if (!field.frontier || !field.frontier->battle) {
		return;
	}
	field.frontier->battle.reset();
	field.frontier->fought = std::move(fought);
	field.frontier->battleResult =
		last == sim::wild::Outcome::Won ? frontier::BattleResult::Won : frontier::BattleResult::Lost;
}

}  // namespace pt::apps
