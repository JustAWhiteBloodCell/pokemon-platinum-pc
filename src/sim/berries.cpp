#include "sim/berries.h"

#include <algorithm>

namespace pt::sim::berries {

namespace {

constexpr std::uint32_t kHourMinutes = 60;
constexpr std::uint32_t kRipeStages = 4, kStableRipeStages = 6;
// Growth Mulch makes a stage 3/4 as long and drying 3/2 as fast; Damp Mulch a stage 3/2 as long and drying half.
struct Ratio {
	std::uint32_t times, over;
	std::uint32_t of(std::uint32_t v) const { return v * times / over; }
};
constexpr Ratio kGrowthStage{3, 4}, kGrowthDrying{3, 2}, kDampStage{3, 2}, kDampDrying{1, 2};
constexpr std::uint8_t kRegrowLimit = 10, kGooeyRegrowLimit = 15;
// A lifespan, in stage lengths: the four growing stages less one, the ripe hold, each regrowth's, and one more.
constexpr std::uint32_t kLifespanGrowingStages = 3;
constexpr std::uint16_t kLeastBerries = 2;

const Growth &growthOf(const GrowthTable &table, const Patch &p) { return table[p.berry - 1u]; }

// The moisture the patch loses over `minutes` with its leftover minutes, whole hours only; the hours it spends dry cost
// a yield point each. Ripe berries do not dry.
void dry(Patch &p, const Growth &g, std::uint32_t minutes) {
	if (p.stage == kStageBerries) {
		return;
	}
	const std::uint32_t total = p.leftoverMinutes + minutes;
	std::uint32_t hours = total / kHourMinutes;
	p.leftoverMinutes = static_cast<std::uint16_t>(total % kHourMinutes);
	if (hours == 0) {
		return;
	}
	const std::uint32_t perHour = dryingPerHour(g, p.mulch);
	if (p.moisture >= perHour * hours) {
		p.moisture = static_cast<std::uint8_t>(p.moisture - perHour * hours);
		return;
	}
	if (p.moisture > 0) {
		hours -= (p.moisture + perHour - 1) / perHour;
		p.moisture = 0;
	}
	p.points = static_cast<std::uint8_t>(p.points > hours ? p.points - hours : 0);
}

// The next stage: the berries counted as they ripen, and after the ripe hold the plant grows again from a sprout, or
// is gone at its limit.
void advance(Patch &p, const Growth &g) {
	if (p.stage < formats::berries::kLastStage - 1u) {
		++p.stage;
		return;
	}
	if (p.stage == formats::berries::kLastStage - 1u) {
		p.stage = kStageBerries;
		p.berries = std::max<std::uint16_t>(static_cast<std::uint16_t>(g.yield * p.points), kLeastBerries);
		return;
	}
	p.berries = 0;
	p.stage = kStageSprouted;
	p.points = formats::berries::kMostPoints;
	++p.regrows;
	if (p.regrows == regrowLimit(p.mulch)) {
		p = Patch{};
	}
}

}  // namespace

std::optional<std::uint16_t> plantLook(const Patch &p) {
	constexpr std::uint8_t kFirstGrown = kStageSprouted + 1, kGrownStages = kStageBerries - kStageSprouted;
	if (p.berry == 0 || p.stage < kStageSprouted) {
		return std::nullopt;
	}
	if (p.stage == kStageSprouted) {
		return kSproutLook;
	}
	return static_cast<std::uint16_t>(kSproutLook + 1 + kGrownStages * (p.berry - 1) + (p.stage - kFirstGrown));
}

bool isPlant(std::uint16_t look) {
	constexpr std::uint16_t kGrownLooks = formats::berries::kBerries * (kStageBerries - kStageSprouted);
	return look >= kSproutLook && look <= kSproutLook + kGrownLooks;
}

std::optional<Soil> soilOf(const Patch &p) {
	constexpr std::uint8_t kMostDamp = 50;
	if (p.berry == 0 || p.stage < kStagePlanted) {
		return std::nullopt;
	}
	return p.moisture == 0 ? Soil::Dry : p.moisture <= kMostDamp ? Soil::Damp : Soil::Wet;
}

std::uint32_t stageMinutes(const Growth &g, std::uint8_t mulch) {
	const std::uint32_t base = g.hours * kHourMinutes;
	return mulch == kGrowthMulch ? kGrowthStage.of(base) : mulch == kDampMulch ? kDampStage.of(base) : base;
}

std::uint32_t dryingPerHour(const Growth &g, std::uint8_t mulch) {
	return mulch == kGrowthMulch ? kGrowthDrying.of(g.drying) : mulch == kDampMulch ? kDampDrying.of(g.drying) : g.drying;
}

std::uint32_t ripeStages(std::uint8_t mulch) { return mulch == kStableMulch ? kStableRipeStages : kRipeStages; }

std::uint8_t regrowLimit(std::uint8_t mulch) { return mulch == kGooeyMulch ? kGooeyRegrowLimit : kRegrowLimit; }

void grow(Patches &patches, const GrowthTable &table, std::uint32_t minutes) {
	for (Patch &p : patches) {
		if (p.berry == 0 || p.stage == 0 || !p.active) {
			continue;
		}
		const Growth &g = growthOf(table, p);
		const std::uint32_t stage = stageMinutes(g, p.mulch);
		const std::uint64_t lifespan =
			std::uint64_t{stage} * ((ripeStages(p.mulch) + kLifespanGrowingStages) * regrowLimit(p.mulch) + 1);
		if (minutes >= lifespan) {
			p = Patch{};
			continue;
		}
		std::uint32_t rest = minutes;
		while (p.stage != 0 && rest > 0) {
			if (p.minutesLeft > rest) {
				dry(p, g, rest);
				p.minutesLeft = static_cast<std::uint16_t>(p.minutesLeft - rest);
				break;
			}
			const std::uint16_t spent = p.minutesLeft;
			dry(p, g, spent);
			advance(p, g);
			rest -= spent;
			if (p.stage != 0) {
				p.minutesLeft = static_cast<std::uint16_t>(p.stage == kStageBerries ? stage * ripeStages(p.mulch) : stage);
			}
		}
	}
}

void plant(Patch &p, std::uint8_t berry, const GrowthTable &table) {
	const std::uint8_t mulch = p.mulch;
	p = Patch{};
	p.berry = berry;
	p.stage = kStagePlanted;
	p.mulch = mulch;
	p.minutesLeft = static_cast<std::uint16_t>(stageMinutes(table[berry - 1u], mulch));
	p.moisture = formats::berries::kMostMoisture;
	p.points = formats::berries::kMostPoints;
	p.active = true;
}

void water(Patch &p) { p.moisture = formats::berries::kMostMoisture; }

void setMulch(Patch &p, std::uint16_t item) {
	p.mulch = item > kMulchBase ? static_cast<std::uint8_t>(item - kMulchBase) : 0;
}

std::optional<Picked> pick(Patch &p) {
	if (p.berry == 0 || p.stage != kStageBerries) {
		return std::nullopt;
	}
	const Picked out{static_cast<std::uint16_t>(p.berry + formats::berries::kItemBase), p.berries};
	p = Patch{};
	return out;
}

}  // namespace pt::sim::berries
