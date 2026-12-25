// The Poké Radar (docs/re/encounters.md, The Poké Radar): the seeds and what they gave are encounter_radar.py's.

#include "sim/radar.h"

#include <array>
#include <cstdint>
#include <utility>

#include "rom_fixture.h"

using namespace pt;
using namespace pt::sim::radar;

namespace {

constexpr std::int32_t kX = 100, kZ = 200;  // the player's tile

bool everywhere(std::int32_t, std::int32_t) {
	return true;
}

Radar withChain(std::uint16_t length) {
	Radar radar;
	radar.active = true;
	radar.chain = {.length = length, .species = 399, .level = 3, .kind = 1};
	return radar;
}

void placing() {
	Radar radar;
	sim::Lcg field{0x12345678};
	PT_CHECK(place(radar, field, kX, kZ, everywhere) && radar.active);
	const auto at = [&](std::size_t i, std::int32_t x, std::int32_t z) {
		return radar.patches[i].x == kX + x && radar.patches[i].z == kZ + z && radar.patches[i].counts;
	};
	PT_CHECK(at(0, -3, -4) && at(1, 2, 3) && at(2, 2, 0) && at(3, 1, 0));

	Radar none = withChain(5);
	PT_CHECK(!place(none, field, kX, kZ, [](std::int32_t, std::int32_t) { return false; }));
	PT_CHECK(!none.active && none.chain == Chain{});
}

// The one tile of a seed's inner square on grass, with a chain of `length`.
Patch inner(std::uint32_t seed, std::uint16_t length) {
	Radar radar = length == 0 ? Radar{} : withChain(length);
	sim::Lcg field{seed};
	place(radar, field, kX, kZ, [](std::int32_t x, std::int32_t z) { return x == kX + 1 && z == kZ; });
	settle(radar, field, false);
	return radar.patches[3];
}

void patchesDraws() {
	const Patch shiny = inner(0x0000A715, 40);
	PT_CHECK(shiny.counts && shiny.goesOn && shiny.shiny && shiny.kind == 1);
	const Patch plain = inner(0x000027BD, 40);
	PT_CHECK(plain.goesOn && !plain.shiny);
	const Patch first = inner(0x0000A715, 0);  // no chain: no draw for shiny
	PT_CHECK(first.goesOn && !first.shiny && first.kind == 0);
}

void chains() {
	Radar radar;
	radar.active = true;
	const Patch other{.kind = 1, .counts = true}, on{.kind = 1, .counts = true, .goesOn = true};
	PT_CHECK(!chained(radar, on));  // no chain yet: a slot is drawn
	PT_CHECK(met(radar, on, {.species = 12, .level = 2}).level == 2);
	PT_CHECK((radar.chain == Chain{.length = 1, .species = 12, .level = 2, .kind = 1}));
	PT_CHECK(!chained(radar, other) && chained(radar, on) && chained(radar, on)->species == 12);

	const auto same = met(radar, {.kind = 0, .counts = true}, {.species = 12, .level = 4});
	PT_CHECK(same.level == 2 && radar.chain.length == 2 && radar.chain.kind == 0);
	PT_CHECK((radar.best[0] == Best{.species = 12, .length = 2}));

	const auto ended = met(radar, other, {.species = 13, .level = 4});
	PT_CHECK(ended.species == 13 && ended.level == 4 && !radar.active && radar.chain.length == 0);
	PT_CHECK((radar.best[0] == Best{.species = 12, .length = 2}) && radar.best[1] == Best{});
}

// Where a chain's links are written among the best three.
void bestChains() {
	const auto links = [](std::array<Best, 3> best, std::uint16_t count) {
		Radar radar;
		radar.active = true;
		radar.best = best;
		for (std::uint16_t i = 0; i < count; ++i) {
			met(radar, {.counts = true}, {.species = 9, .level = 2});
		}
		return radar.best;
	};
	using Three = std::array<Best, 3>;
	PT_CHECK((links({}, 1) == Three{{{9, 1}, {}, {}}}));
	PT_CHECK((links({{{9, 5}, {}, {}}}, 1) == Three{{{9, 5}, {9, 1}, {}}}));  // a species can be there twice
	const Three tied{{{1, 5}, {2, 5}, {3, 5}}};
	PT_CHECK(links(tied, 5) == tied);
	PT_CHECK((links(tied, 6) == Three{{{9, 6}, {1, 5}, {2, 5}}}));
	PT_CHECK((links({{{1, 5}, {2, 4}, {}}}, 5) == Three{{{1, 5}, {9, 5}, {2, 4}}}));
	PT_CHECK((links({{{1, 5}, {2, 4}, {}}}, 6) == Three{{{9, 6}, {1, 5}, {2, 4}}}));
}

void reach() {
	const auto stays = [](std::int32_t x, std::int32_t z) {
		Radar radar;
		radar.active = true;
		radar.patches[2] = {.x = kX + x, .z = kZ + z, .counts = true};
		walkedFrom(radar, kX, kZ);
		return radar.active;
	};
	PT_CHECK(stays(-8, 0) && stays(7, 0) && stays(0, -8) && stays(0, 7));
	PT_CHECK(!stays(-9, 0) && !stays(8, 0) && !stays(0, -9) && !stays(0, 8));
}

// The shakes last as long as the longest of the patches that count.
void shakes() {
	Radar radar = withChain(1);
	radar.patches[0] = {.kind = 1, .counts = true};
	radar.shaking = 1;
	const auto frames = [](Radar r) {
		int n = 0;
		while (shake(r)) {
			++n;
		}
		return n;
	};
	PT_CHECK(frames(radar) == kShakeSteps[1] * kShakeStep);
	radar.patches[2] = {.kind = 1, .counts = true, .shiny = true};
	PT_CHECK(shakeOf(radar.patches[2]) == Shake::Shiny && frames(radar) == kShakeSteps[2] * kShakeStep);
	radar.shaking = 0;
	PT_CHECK(frames(radar) == 0);
}

void charging() {
	Radar radar;
	for (int step = 1; step <= kFullCharge + 1; ++step) {
		charge(radar);
		PT_CHECK(radar.charge == (step < kFullCharge ? step : kFullCharge));
	}
}

void shinyOnes() {
	constexpr std::uint16_t kIds = 0xC8CE ^ 0x7175;
	for (const auto &[seed, want] : {std::pair{0xF64C7E95u, 0x97E52E5Eu}, std::pair{0xD8B64E6Au, 0xEAFE5344u}}) {
		sim::Lcg field{seed};
		field.next();  // the step's first draw
		PT_CHECK(shinyPersonality(field, kIds) == want);
	}
}

}  // namespace

int main() {
	placing();
	patchesDraws();
	chains();
	bestChains();
	reach();
	shakes();
	charging();
	shinyOnes();
	return test::finish("radar_test");
}
