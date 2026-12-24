// The game's generator and the grass encounter rule (docs/re/rng.md, encounters.md), on seeds chosen here: a seed is
// built backwards from the first value wanted, so the rule's edges can be tried exactly. With PT_ROM and
// PT_ENCOUNTER_TRIALS (the output of tools/harness/rng_encounters.py dist) set, every trial the game played is played
// again from its seed: the second step onto grass with record 140, at 12:00.

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

#include "fs/tree.h"
#include "rom/rom.h"

#include "rom_fixture.h"
#include "sim/encounter.h"
#include "sim/rng.h"

using namespace pt;
using sim::Lcg;

namespace {

constexpr std::uint32_t inverse = 0xEEB9EB65u;  // of 0x41C64E6D, mod 2^32

// A state whose next draw gives `value`.
std::uint32_t before(std::uint16_t value) {
	const std::uint32_t next = std::uint32_t{value} << 16 | 0x1234u;
	return (next - 0x6073u) * inverse;
}

int draws(std::uint32_t from, std::uint32_t to) {
	Lcg r{from};
	for (int n = 0; n < 16; ++n) {
		if (r.state == to)
			return n;
		r.next();
	}
	return -1;
}

formats::EncounterRecord record(std::uint32_t rate) {
	formats::EncounterRecord r;
	r.grassRate = rate;
	for (std::uint8_t i = 0; i < 12; ++i)
		r.grass[i] = {.level = static_cast<std::uint8_t>(2 + i), .species = static_cast<std::uint16_t>(1 + i)};
	r.day = {101, 102};
	r.night = {201, 202};
	return r;
}

void generator() {
	PT_CHECK(0x41C64E6Du * inverse == 1u);
	for (std::uint16_t v : std::array<std::uint16_t, 5>{0, 1, 3279, 3280, 65535}) {
		Lcg r{before(v)};
		PT_CHECK(r.next() == v);
	}
}

void edges() {
	const auto rec = record(30);
	// The first-steps gate: bucket < 5 passes (values up to 3279).
	for (auto [value, passes] : {std::pair{3279, true}, {3280, false}}) {
		Lcg r{before(static_cast<std::uint16_t>(value))};
		const std::uint32_t start = r.state;
		std::uint8_t steps = 0;
		auto e = sim::grassStep(r, steps, rec, 12);
		PT_CHECK(e.has_value() && steps == 1);
		PT_CHECK(passes ? draws(start, r.state) >= 2 : draws(start, r.state) == 1);
	}
	// Past five steps no gate: the rate check (30) is the first draw, up to 19679.
	for (auto [value, passes] : {std::pair{19679, true}, {19680, false}}) {
		Lcg r{before(static_cast<std::uint16_t>(value))};
		const std::uint32_t start = r.state;
		std::uint8_t steps = 5;
		auto e = sim::grassStep(r, steps, rec, 12);
		PT_CHECK(e.has_value() && steps == 5);
		PT_CHECK(passes ? draws(start, r.state) >= 2 : draws(start, r.state) == 1);
	}
}

void slots() {
	// Rate 100: every step past the gate draws the slot; the slot follows the bucket table, slots 2 and 3 take the day
	// species at their own level.
	const auto rec = record(100);
	constexpr std::array<std::uint32_t, 12> weights{20, 20, 10, 10, 10, 10, 5, 5, 4, 4, 1, 1};
	std::array<int, 12> seen{};
	int battles = 0;
	for (std::uint32_t seed = 0; seed < 20000; ++seed) {
		Lcg r{seed * 2654435761u};
		Lcg copy = r;
		std::uint8_t steps = 5;
		auto e = sim::grassStep(r, steps, rec, 12);
		PT_CHECK(e.has_value());
		const bool battle = copy.next() / 656u < 30;
		copy.next();  // rate 100: always passes
		if (!e || e->has_value() != battle)
			continue;
		if (!battle)
			continue;
		++battles;
		std::uint32_t bucket = copy.next() / 656u, slot = 0, edge = 0;
		while (bucket >= edge + weights[slot]) {
			edge += weights[slot];
			++slot;
		}
		const auto &got = **e;
		const std::uint16_t species = slot == 2 || slot == 3 ? rec.day[slot - 2] : rec.grass[slot].species;
		PT_CHECK(got.slot == slot && got.species == species && got.level == rec.grass[slot].level);
		++seen[slot];
	}
	PT_CHECK(battles > 5000 && seen[0] > 0 && seen[11] > 0);
}

void refuses() {
	Lcg r{1};
	std::uint8_t steps = 0;
	PT_CHECK(!sim::grassStep(r, steps, record(30), 24));
	auto none = sim::grassStep(r, steps, record(0), 12);
	PT_CHECK(none && !none->has_value() && r.state == 1);
}

// Sweet Scent (field-movement.md, From the party menu): one draw, the slot's, whatever its value; none at rate 0, with
// no draw; an hour past 23 refused.
void scent() {
	const auto rec = record(10);
	for (std::uint32_t seed : {0u, 0x12345678u, 0xFFFFFFFFu, 0x9ABCDEF0u}) {
		Lcg r{seed}, copy{seed};
		auto e = sim::scentDraw(r, rec, 12);
		PT_CHECK(e && e->has_value() && draws(seed, r.state) == 1);
		std::uint32_t bucket = copy.next() / 656u, slot = 0;
		constexpr std::array<std::uint32_t, 11> starts{20, 40, 50, 60, 70, 80, 85, 90, 94, 98, 99};
		while (slot < starts.size() && bucket >= starts[slot])
			++slot;
		PT_CHECK(e && *e && (*e)->slot == slot);
	}
	Lcg r{7};
	auto none = sim::scentDraw(r, record(0), 12);
	PT_CHECK(none && !none->has_value() && r.state == 7);
	PT_CHECK(!sim::scentDraw(r, rec, 24));
}

// Slots 2 and 3 by the hour (encounters.md, The hour): the record's own species from 4 to 9, the day pair from 10 to
// 19, the night pair from 20 to 3, at the slot's own level.
void hours() {
	const auto rec = record(10);
	const std::uint32_t edge = 40 * 656u;  // the first value of slot 2's bucket
	for (std::uint8_t hour = 0; hour < 24; ++hour) {
		for (std::uint8_t slot = 2; slot <= 3; ++slot) {
			Lcg r{before(static_cast<std::uint16_t>(edge + (slot - 2u) * 10u * 656u))};
			auto e = sim::scentDraw(r, rec, hour);
			const std::uint16_t want = hour >= 4 && hour < 10    ? rec.grass[slot].species
			                           : hour >= 10 && hour < 20 ? rec.day[slot - 2]
			                                                     : rec.night[slot - 2];
			PT_CHECK(e && *e && (*e)->slot == slot && (*e)->species == want && (*e)->level == rec.grass[slot].level);
		}
	}
}

void gamesTrials() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_ENCOUNTER_TRIALS");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	const fs::Tree tree(*image);
	auto bytes = tree.member("fielddata/encountdata/pl_enc_data.narc", 140);
	auto rec = bytes ? formats::readEncounterRecord(*bytes, 493) : rom::Result<formats::EncounterRecord>(
	                                                                      std::unexpected(bytes.error()));
	PT_CHECK(rec.has_value());
	if (!rec)
		return;
	std::ifstream in(path);
	std::string line;
	int trials = 0, same = 0;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind, seed, predicted, observed;
		std::uint32_t value = 0;
		if (!(words >> kind >> seed >> predicted >> observed) ||
		    std::from_chars(seed.data(), seed.data() + seed.size(), value, 16).ec != std::errc{}) {
			PT_CHECK(false);
			continue;
		}
		Lcg r{value};
		std::uint8_t steps = 1;  // the trials' second step
		auto e = sim::grassStep(r, steps, *rec, 12);
		const std::string got = e && e->has_value() ? std::to_string((*e)->slot) : "None";
		++trials;
		const bool ok = e && "observed=" + got == observed;
		same += ok;
		if (!ok)
			std::printf("rng_test: %s: the engine says %s, the game %s\n", seed.c_str(), got.c_str(), observed.c_str());
	}
	PT_CHECK(trials > 0 && same == trials);
	std::printf("rng_test: the game's trials: %d played, %d the same\n", trials, same);
}

// Water (encounters.md, On water): seeds from tools/harness/script_surf_encounters.py on a table with Route 218's
// rate and level ranges (species made up): the game's slot and level, or nothing; the step counter as on grass.
void water() {
	formats::WaterTable table;
	table.rate = 10;
	constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 5> kLevels{
		{{30, 20}, {30, 20}, {40, 20}, {40, 20}, {40, 20}}};  // highest, lowest
	for (std::size_t i = 0; i < table.slots.size(); ++i) {
		table.slots[i] = {kLevels[i].first, kLevels[i].second, static_cast<std::uint16_t>(i + 1)};
	}
	struct Trial {
		std::uint32_t seed;
		std::optional<sim::WildEncounter> want;
	};
	const std::array trials{Trial{0x0172422D, sim::WildEncounter{0, 1, 23}},
							Trial{0x05DDD442, sim::WildEncounter{3, 4, 26}},
							Trial{0x81150B37, sim::WildEncounter{1, 2, 24}},
							Trial{0x4EBB2416, sim::WildEncounter{0, 1, 29}},
							Trial{0x50CD13B5, std::nullopt},
							Trial{0x00372746, std::nullopt},
							Trial{0xFCD21AEF, std::nullopt}};
	for (const Trial &t : trials) {
		sim::Lcg r{t.seed};
		std::uint8_t steps = 0;
		PT_CHECK(sim::waterStep(r, steps, table) == t.want && steps == 1);
	}
	// Past the steps gate's end (7 at rate 10) the gate draws nothing and the counter stays; at 6 the first bucket is
	// the gate's (encounters.md, On water: the seeds of script_surf_encounters.py's `cap` trials).
	const std::array past{Trial{0x0B4DE713, sim::WildEncounter{1, 2, 26}},
						  Trial{0x8DEB2645, sim::WildEncounter{0, 1, 22}},
						  Trial{0x76B1C2F3, sim::WildEncounter{0, 1, 29}},
						  Trial{0x50CD13B5, sim::WildEncounter{0, 1, 28}},
						  Trial{0x4FCD33A4, sim::WildEncounter{1, 2, 28}}};
	constexpr std::uint8_t kGateEnd = 7;
	for (const Trial &t : past) {
		sim::Lcg r{t.seed};
		std::uint8_t steps = kGateEnd;
		PT_CHECK(sim::waterStep(r, steps, table) == t.want && steps == kGateEnd);
		sim::Lcg early{t.seed};
		steps = static_cast<std::uint8_t>(kGateEnd - 1);
		PT_CHECK(!sim::waterStep(early, steps, table) && steps == kGateEnd);
	}
	std::uint8_t steps = kGateEnd;
	formats::WaterTable none;
	sim::Lcg q{0x0172422D};
	PT_CHECK(!sim::waterStep(q, steps, none) && q.state == 0x0172422D && !sim::waterScent(q, none));
	sim::Lcg scent{0x12345678};
	const auto drawn = sim::waterScent(scent, table);
	sim::Lcg twice{0x12345678};
	twice.next();
	twice.next();
	PT_CHECK(drawn && drawn->level >= 20 && drawn->level <= 40 && scent == twice);
}

}  // namespace

int main() {
	generator();
	edges();
	slots();
	refuses();
	scent();
	hours();
	gamesTrials();
	water();
	return test::finish("rng_test");
}
