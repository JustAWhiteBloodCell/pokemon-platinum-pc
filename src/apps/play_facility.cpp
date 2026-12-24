// The Battle Frontier's battles in play (frontier-scripts.md, The Frontier's battles): the party's copies and the foes
// the facility built, as battlers, and 135's battle begun and ended.

#include <algorithm>
#include <array>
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

// The battle's weather for the Arcade's condition (frontier-arcade.md, The panels); fog and Trick Room are not played.
struct ConditionWeather {
	std::uint16_t condition;
	sim::battle::Weather weather;
};
constexpr auto conditionOf(frontier::BattleCondition c) {
	return static_cast<std::uint16_t>(c);
}
constexpr std::array<ConditionWeather, 5> kWeathers{{
	{conditionOf(frontier::BattleCondition::None), sim::battle::Weather::None},
	{conditionOf(frontier::BattleCondition::Sun), sim::battle::Weather::Sun},
	{conditionOf(frontier::BattleCondition::Rain), sim::battle::Weather::Rain},
	{conditionOf(frontier::BattleCondition::Sand), sim::battle::Weather::Sand},
	{conditionOf(frontier::BattleCondition::Hail), sim::battle::Weather::Hail},
}};

// Panels 0 and 9: the HP become the most less a fifth of it, rounded down (frontier-arcade.md, The panels).
void cutHp(sim::battle::Battler &b) {
	constexpr std::uint32_t kTwelve = 12, kTen = 10;
	b.hp = static_cast<std::uint16_t>(b.maxHp - (b.maxHp * kTwelve / kTen - b.maxHp));
}

// Panel 17: `levels` more, at most 100, the HP lost staying the same.
rom::Result<void> raise(sim::battle::Battler &b, std::uint8_t levels, const sim::battle::Data &data) {
	constexpr std::uint8_t kMostLevel = 100;
	auto record = recordOf(b.species, data);
	if (!record) {
		return std::unexpected(record.error());
	}
	const int lost = b.maxHp - b.hp;
	b.level = static_cast<std::uint8_t>(std::min<int>(b.level + levels, kMostLevel));
	b.experience = data.growth[(*record)->growthRate][b.level];
	sim::battle::setStats(b, **record);
	b.hp = static_cast<std::uint16_t>(std::max(b.maxHp - lost, 1));
	return {};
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
		if (asked.membersRaised != 0) {
			if (auto raised = raise(*copy, asked.membersRaised, world.battle); !raised) {
				return raised;
			}
		}
		if (asked.membersCut) {
			cutHp(*copy);
		}
		start.party.push_back(*copy);
	}
	for (std::size_t k = 0; k < asked.foes.size(); ++k) {
		const std::uint8_t level = k < asked.foeLevels.size() ? asked.foeLevels[k] : kFacilityLevel;
		auto foe = facilityFoe(asked.foes[k], level, world.battle);
		if (!foe) {
			return std::unexpected(foe.error());
		}
		foe->status = k < asked.foeStatus.size() ? asked.foeStatus[k] : 0;
		if (asked.foesCut) {
			cutHp(*foe);
		}
		start.foes.push_back(*foe);
	}
	if (asked.swapped) {
		std::swap(start.party, start.foes);
	}
	const auto weather = std::ranges::find(kWeathers, asked.condition, &ConditionWeather::condition);
	if (weather == kWeathers.end()) {
		return std::unexpected(rom::Error{std::format("a Frontier battle in condition {:#x} is not played",
													  asked.condition)});
	}
	start.weather = weather->weather;
	if (auto begun = sim::wild::beginFacility(wild, world, start); !begun) {
		return std::unexpected(rom::Error{"135: " + begun.error().message});
	}
	return {};
}

void endFrontierBattle(script::ScriptState &field, sim::wild::Outcome last,
					   frontier::FacilityFought fought) {
	if (!field.frontier || !field.frontier->battle) {
		return;
	}
	field.frontier->battle.reset();
	field.frontier->fought = std::move(fought);
	field.frontier->battleResult =
		last == sim::wild::Outcome::Won ? frontier::BattleResult::Won : frontier::BattleResult::Lost;
}

}  // namespace pt::apps
