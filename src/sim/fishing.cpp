#include "sim/fishing.h"

#include <algorithm>

namespace pt::sim::fishing {
namespace {

// A draw's bucket: its value / 656, 0-99 (encounters.md).
constexpr std::uint32_t kBucket = 656;

struct RodRule {
	std::uint16_t item;
	const formats::WaterTable formats::EncounterRecord::*table;
	std::array<std::uint8_t, 4> slotStarts;  // the first bucket of slots 1 to 4
	std::uint16_t window;                    // the frames the "!" takes a press
};
constexpr std::array<RodRule, kRods> kRules{{
	{445, &formats::EncounterRecord::oldRod, {60, 90, 95, 99}, 87},
	{446, &formats::EncounterRecord::goodRod, {40, 80, 95, 99}, 57},
	{447, &formats::EncounterRecord::superRod, {40, 80, 95, 99}, 27},
}};

const RodRule &ruleOf(Rod rod) {
	return kRules[static_cast<std::size_t>(rod)];
}

constexpr std::uint16_t kThrown = 20, kWaitDrawn = 68, kNothingTold = 306;  // frames of Casting
constexpr std::uint16_t kShortestWait = 58, kWaitStep = 60, kWaits = 4;
constexpr std::uint16_t kReelFrames = 34, kPackFrames = 41, kBattleFrames = 11;

void enter(Cast &cast, Stage stage) {
	cast.stage = stage;
	cast.frames = 0;
}

Event tell(Cast &cast, End end) {
	cast.end = end;
	enter(cast, Stage::Telling);
	return Event::Told;
}

Event casting(Cast &cast, Lcg &field, bool) {
	if (cast.hooked && cast.frames == kWaitDrawn) {
		cast.wait = static_cast<std::uint16_t>(kShortestWait + kWaitStep * (field.next() % kWaits));
		enter(cast, Stage::Waiting);
		return Event::None;
	}
	if (!cast.hooked && cast.frames == kNothingTold) {
		return tell(cast, End::Nothing);
	}
	return cast.frames == kThrown ? Event::Thrown : Event::None;
}

Event waiting(Cast &cast, Lcg &, bool press) {
	if (press) {
		return tell(cast, End::Early);
	}
	if (cast.frames < cast.wait) {
		return Event::None;
	}
	enter(cast, Stage::Biting);
	return Event::Bitten;
}

Event biting(Cast &cast, Lcg &, bool press) {
	if (cast.frames > ruleOf(cast.rod).window) {
		return tell(cast, End::Late);
	}
	if (press) {
		enter(cast, Stage::Reeling);
	}
	return Event::None;
}

Event reeling(Cast &cast, Lcg &, bool) {
	return cast.frames < kReelFrames ? Event::None : tell(cast, End::Landed);
}

Event telling(Cast &, Lcg &, bool) {
	return Event::None;
}

Event packing(Cast &cast, Lcg &, bool) {
	return cast.frames < (cast.end == End::Landed ? kBattleFrames : kPackFrames) ? Event::None : Event::Over;
}

constexpr std::array kStages{casting, waiting, biting, reeling, telling, packing};

}  // namespace

std::optional<Rod> rodOf(std::uint16_t item) {
	const auto rule = std::ranges::find(kRules, item, &RodRule::item);
	return rule == kRules.end() ? std::nullopt : std::optional(static_cast<Rod>(rule - kRules.begin()));
}

std::optional<WildEncounter> bite(Lcg &field, const formats::EncounterRecord &record, Rod rod) {
	const RodRule &rule = ruleOf(rod);
	const formats::WaterTable &table = record.*rule.table;
	if (table.rate == 0 || field.next() / kBucket >= table.rate) {
		return std::nullopt;
	}
	const std::uint32_t at = field.next() / kBucket;
	const auto slot = static_cast<std::uint8_t>(std::ranges::upper_bound(rule.slotStarts, at) - rule.slotStarts.begin());
	const formats::WaterSlot &fish = table.slots[slot];
	const auto [low, high] = std::minmax(fish.minLevel, fish.maxLevel);
	const auto level = static_cast<std::uint8_t>(low + field.next() % (high - low + 1u));
	return WildEncounter{.slot = slot, .species = fish.species, .level = level};
}

Event step(Cast &cast, Lcg &field, bool press) {
	if (cast.stage != Stage::Telling) {
		++cast.frames;
	}
	return kStages[static_cast<std::size_t>(cast.stage)](cast, field, press);
}

void closed(Cast &cast) {
	enter(cast, Stage::Packing);
}

std::optional<std::uint32_t> marked(const Cast &cast) {
	if (cast.stage == Stage::Biting) {
		return cast.frames;
	}
	return cast.stage == Stage::Telling && cast.end == End::Late ? std::optional<std::uint32_t>(ruleOf(cast.rod).window)
																  : std::nullopt;
}

}  // namespace pt::sim::fishing
