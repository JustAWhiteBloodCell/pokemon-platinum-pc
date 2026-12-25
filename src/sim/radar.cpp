#include "sim/radar.h"

#include <algorithm>

namespace pt::sim::radar {
namespace {

constexpr std::uint32_t kPercent = 656, kHalf = 50;  // a draw over kPercent is 0 to 99
constexpr std::int32_t kOuterSide = 9;               // the first square's side; each next one is two shorter
constexpr std::array<std::uint32_t, kPatches> kGoesOn{88, 68, 48, 28}, kGoesOnCaught{98, 78, 58, 38};
constexpr std::uint32_t kShinyFrom = 8200, kShinyStep = 200, kShinyBest = 200;
constexpr std::uint16_t kLongest = 999;
constexpr std::int32_t kReachBack = 8, kReachOn = 7;  // tiles left or up, and right or down
constexpr int kLowBits = 3, kHalfBits = 16;           // of a half of a personality

// The game's draw of one of `count`: over the 16 bits' range by count, rounded up.
std::uint32_t pick(Lcg &field, std::uint32_t count) {
	constexpr std::uint32_t kRange = 0xFFFF;
	return field.next() / (kRange / count + 1);
}

std::uint32_t percent(Lcg &field) {
	return field.next() / kPercent;
}

struct Offset {
	std::int32_t x, z;
};

// Border tile `index` of a square of `side`: its top row, its bottom row, then the sides row by row, left before right.
Offset borderTile(std::int32_t side, std::int32_t index) {
	const std::int32_t half = side / 2;
	if (index < side) {
		return {index - half, -half};
	}
	index -= side;
	if (index < side) {
		return {index - half, half};
	}
	index -= side;
	return {index % 2 == 0 ? -half : half, index / 2 - half + 1};
}

bool noneCounts(const Radar &radar) {
	return std::ranges::none_of(radar.patches, &Patch::counts);
}

// The place of the best three that a new chain is written to: the first empty one, else the lowest count, the later of
// a tie.
std::size_t placeFor(const std::array<Best, kBestChains> &best) {
	std::size_t place = 0;
	for (std::size_t i = 0; i < best.size(); ++i) {
		if (best[i].species == 0) {
			return i;
		}
		if (best[i].length <= best[place].length) {
			place = i;
		}
	}
	return place;
}

// The chain's link in its place, if it is longer than what stands there. The three are then ordered, longest first, and
// the place is looked for again by its length, from the last.
void remember(Radar &radar) {
	Chain &chain = radar.chain;
	Best &own = radar.best[chain.place];
	if (chain.length < own.length) {
		return;
	}
	if (chain.length > own.length) {
		own = {.species = chain.species, .length = chain.length};
	}
	std::ranges::stable_sort(radar.best, std::ranges::greater{}, &Best::length);
	for (std::size_t i = 0; i < radar.best.size(); ++i) {
		if (radar.best[i].length == chain.length) {
			chain.place = static_cast<std::uint8_t>(i);
		}
	}
}

}  // namespace

void charge(Radar &radar) {
	radar.charge = std::min<std::uint8_t>(static_cast<std::uint8_t>(radar.charge + 1), kFullCharge);
}

bool place(Radar &radar, Lcg &field, std::int32_t x, std::int32_t z, const IsGrass &isGrass) {
	std::int32_t side = kOuterSide;
	for (Patch &patch : radar.patches) {
		const auto border = static_cast<std::uint32_t>(4 * (side - 1));
		const Offset at = borderTile(side, static_cast<std::int32_t>(pick(field, border)));
		patch = {.x = x + at.x, .z = z + at.z};
		patch.counts = isGrass(patch.x, patch.z);
		side -= 2;
	}
	if (noneCounts(radar)) {
		clear(radar);
		return false;
	}
	radar.active = true;
	return true;
}

void settle(Radar &radar, Lcg &field, bool caught) {
	const auto &chances = caught ? kGoesOnCaught : kGoesOn;
	radar.shaking = 1;
	for (std::size_t i = 0; i < kPatches; ++i) {
		Patch &patch = radar.patches[i];
		if (!patch.counts) {
			continue;
		}
		patch.goesOn = percent(field) < chances[i];
		if (!patch.goesOn) {
			patch.kind = percent(field) < kHalf ? 0 : 1;
			continue;
		}
		patch.kind = radar.chain.kind;
		if (radar.chain.length > 0) {
			const std::uint32_t less = std::min(kShinyStep * radar.chain.length, kShinyFrom - kShinyBest);
			patch.shiny = pick(field, kShinyFrom - less) == 0;
		}
	}
}

Shake shakeOf(const Patch &patch) {
	return patch.shiny ? Shake::Shiny : patch.kind == 1 ? Shake::Kind1 : Shake::Kind0;
}

bool shake(Radar &radar) {
	if (radar.shaking == 0) {
		return false;
	}
	std::uint16_t longest = 0;
	for (const Patch &patch : radar.patches) {
		if (patch.counts) {
			longest = std::max(longest, kShakeSteps[static_cast<std::size_t>(shakeOf(patch))]);
		}
	}
	++radar.shaking;
	if (radar.shaking > longest * kShakeStep) {
		radar.shaking = 0;
	}
	return true;
}

void walkedFrom(Radar &radar, std::int32_t x, std::int32_t z) {
	if (!radar.active) {
		return;
	}
	const auto within = [](std::int32_t away) { return away >= -kReachBack && away <= kReachOn; };
	for (Patch &patch : radar.patches) {
		patch.counts = patch.counts && within(patch.x - x) && within(patch.z - z);
	}
	if (noneCounts(radar)) {
		clear(radar);
	}
}

std::optional<std::size_t> patchAt(const Radar &radar, std::int32_t x, std::int32_t z) {
	if (!radar.active) {
		return std::nullopt;
	}
	for (std::size_t i = 0; i < kPatches; ++i) {
		const Patch &patch = radar.patches[i];
		if (patch.counts && patch.x == x && patch.z == z) {
			return i;
		}
	}
	return std::nullopt;
}

std::optional<WildEncounter> chained(const Radar &radar, const Patch &patch) {
	if (!patch.goesOn || radar.chain.length == 0) {
		return std::nullopt;
	}
	return WildEncounter{.species = radar.chain.species, .level = radar.chain.level};
}

WildEncounter met(Radar &radar, const Patch &patch, const WildEncounter &drawn) {
	Chain &chain = radar.chain;
	if (chain.length == 0) {
		chain = {.length = 1, .species = drawn.species, .level = drawn.level, .kind = patch.kind,
				 .place = static_cast<std::uint8_t>(placeFor(radar.best))};
	} else if (chain.species == drawn.species) {
		chain.length = std::min<std::uint16_t>(static_cast<std::uint16_t>(chain.length + 1), kLongest);
		chain.kind = patch.kind;
	} else {
		clear(radar);
		return drawn;
	}
	remember(radar);
	return {.species = chain.species, .level = chain.level};
}

std::uint32_t shinyPersonality(Lcg &field, std::uint16_t ids) {
	constexpr std::uint32_t kLowMask = (1u << kLowBits) - 1;
	std::uint32_t low = field.next() & kLowMask;
	std::uint32_t high = field.next() & kLowMask;
	for (int bit = kLowBits; bit < kHalfBits; ++bit) {
		const std::uint32_t drawn = field.next() & 1u;
		low |= drawn << bit;
		high |= (drawn ^ (std::uint32_t{ids} >> bit & 1u)) << bit;
	}
	return high << kHalfBits | low;
}

void clear(Radar &radar) {
	radar.active = false;
	radar.chain = {};
	radar.patches = {};
	radar.shaking = 0;
}

}  // namespace pt::sim::radar
