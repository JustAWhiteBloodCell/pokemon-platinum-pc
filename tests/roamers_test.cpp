// The roaming Pokémon (docs/re/encounters.md, Roaming Pokémon): their zones' tables, moving, meeting and leaving.

#include "sim/roamers.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/wild.h"

using namespace pt;

namespace {

// Made ways: entry k is zone 100 + k, with the entries beside it as neighbours; entry 0 has one, entry 1.
formats::RoamerWays madeWays() {
	formats::RoamerWays ways;
	for (std::size_t k = 0; k < formats::kRoamerZones; ++k) {
		ways.zones[k] = static_cast<std::uint16_t>(100 + k);
		if (k > 0) {
			ways.neighbours[k].push_back(static_cast<std::uint8_t>(k - 1));
		}
		if (k + 1 < formats::kRoamerZones) {
			ways.neighbours[k].push_back(static_cast<std::uint8_t>(k + 1));
		}
	}
	return ways;
}

sim::roamers::Roamer roamerAt(std::uint8_t entry, const formats::RoamerWays &ways, std::uint16_t species = 481) {
	return {.zone = ways.zones[entry], .species = species, .hp = 7, .level = 5, .active = true, .entry = entry};
}

void roamersMove() {
	const auto ways = madeWays();
	for (std::uint32_t seed = 0; seed < 4000; ++seed) {
		sim::Lcg field{seed * 2654435761u};
		const std::uint16_t first = sim::Lcg{field}.next();
		sim::roamers::Roamers r{.present = 105, .previous = 1};
		r.each[2] = roamerAt(4, ways);
		sim::roamers::entered(r, 200, ways, field);
		const std::uint8_t to = r.each[2].entry;
		PT_CHECK(r.present == 200 && r.previous == 105 && r.each[2].zone == ways.zones[to] && to != 5 && to != 4);
		PT_CHECK(first < 0x1000 || to == 3);  // 5 is the zone just left
		r = {.present = 101};
		r.each[0] = roamerAt(0, ways);
		sim::roamers::entered(r, 200, ways, field);
		PT_CHECK(r.each[0].entry > 1);  // its one neighbour is the zone just left: a jump
	}
	sim::roamers::Roamers none{.present = 105, .previous = 1};
	const auto before = none;
	sim::Lcg field{5};
	sim::roamers::entered(none, 200, ways, field);
	PT_CHECK(none == before && field == sim::Lcg{5});
}

void roamersMeet() {
	const auto ways = madeWays();
	sim::roamers::Roamers r;
	r.each[1] = roamerAt(3, ways);
	r.each[4] = roamerAt(3, ways, 145);
	r.each[5] = roamerAt(8, ways, 144);
	std::array<int, sim::roamers::kRoamers> each{};
	int none = 0;
	for (std::uint32_t seed = 0; seed < 4000; ++seed) {
		sim::Lcg field{seed * 2654435761u};
		const bool high = sim::Lcg{field}.next() >= 0x8000;
		const auto met = sim::roamers::met(r, 103, field);
		PT_CHECK(met.has_value() == high && (!met || *met == 1 || *met == 4));
		++(met ? each[*met] : none);
	}
	PT_CHECK(each[1] > 800 && each[4] > 800 && none > 1800);
	sim::Lcg field{5};
	PT_CHECK(!sim::roamers::met(r, 104, field) && field == sim::Lcg{5});
}

void roamersLeft() {
	const auto ways = madeWays();
	sim::roamers::Roamers r;
	r.each[1] = roamerAt(3, ways);
	r.each[4] = roamerAt(3, ways, 145);
	r.each[5] = roamerAt(8, ways, 144);
	sim::battle::Battler foe;
	foe.species = 481;
	foe.hp = 2;
	auto left = r;
	sim::Lcg field{9};
	sim::roamers::battleOver(left, foe, false, 103, ways, field);
	PT_CHECK(left.each[1].hp == 2 && left.each[1].zone != 103 && left.each[4].zone != 103 && left.each[5] == r.each[5]);
	auto won = r;
	sim::roamers::battleOver(won, foe, true, 103, ways, field);
	PT_CHECK(won.each[1] == sim::roamers::Roamer{} && won.each[4].zone != 103);
	foe.species = 399;
	for (std::uint32_t seed = 0; seed < 2000; ++seed) {
		auto other = r;
		sim::Lcg draws{seed * 2654435761u};
		const bool go = sim::Lcg{draws}.next() / 656 < 30;
		sim::roamers::battleOver(other, foe, true, 103, ways, draws);
		PT_CHECK((other.each[1].zone != 103) == go && (other.each[4].zone != 103) == go);
	}
}

// The game's own moves (tools/harness/encounter_roamer.py, move and after), with the ROM's zones.
void gamesRoamers(const formats::RoamerWays &ways) {
	struct Trial {
		std::uint32_t seed;
		std::uint16_t present;
		std::vector<std::pair<std::size_t, std::uint8_t>> from, to;
		std::uint32_t end;
	};
	const std::vector<Trial> trials{
		{0x64, 344, {{0, 1}}, {{0, 23}}, 0xF102CC6E},
		{0x65, 344, {{0, 1}}, {{0, 22}}, 0xB3A566D7},
		{0x4, 344, {{0, 1}}, {{0, 27}}, 0xF408E50E},
		{0x7, 383, {{3, 21}}, {{3, 6}}, 0x3BF0B449},
		{0x7, 411, {{3, 21}}, {{3, 20}}, 0xCC6C856E},
		{0xB, 391, {{0, 0}, {1, 9}, {4, 27}, {5, 16}}, {{0, 1}, {1, 10}, {4, 5}, {5, 15}}, 0x5B101C00},
	};
	for (const Trial &t : trials) {
		sim::roamers::Roamers r{.present = t.present, .previous = 999};
		for (const auto &[which, entry] : t.from) {
			r.each[which] = roamerAt(entry, ways);
		}
		sim::Lcg field{t.seed};
		sim::roamers::entered(r, 342, ways, field);
		PT_CHECK(field.state == t.end && r.present == 342 && r.previous == t.present);
		for (const auto &[which, entry] : t.to) {
			PT_CHECK(r.each[which].entry == entry && r.each[which].zone == ways.zones[entry]);
		}
	}
}

void roamerWays() {
	const auto word = [](std::vector<std::uint8_t> &out, std::size_t at, std::uint16_t v) {
		out[at] = static_cast<std::uint8_t>(v);
		out[at + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	std::vector<std::uint8_t> zones(formats::kRoamerZones * formats::kRoamerZoneBytes);
	std::vector<std::uint8_t> near(formats::kRoamerZones * formats::kRoamerNeighbourBytes);
	const auto want = madeWays();
	for (std::size_t k = 0; k < formats::kRoamerZones; ++k) {
		word(zones, k * formats::kRoamerZoneBytes, want.zones[k]);
		word(near, k * formats::kRoamerNeighbourBytes, static_cast<std::uint16_t>(want.neighbours[k].size()));
		for (std::size_t i = 0; i < want.neighbours[k].size(); ++i) {
			word(near, k * formats::kRoamerNeighbourBytes + 2 * (i + 1), want.neighbours[k][i]);
		}
	}
	const auto read = formats::parseRoamerWays(zones, near);
	PT_CHECK(read && *read == want);
	PT_CHECK(!formats::parseRoamerWays(rom::Bytes(zones).first(zones.size() - 1), near));
	PT_CHECK(!formats::parseRoamerWays(zones, rom::Bytes(near).first(near.size() - 1)));
	const auto refused = [&](std::vector<std::uint8_t> &table, std::size_t at, std::uint16_t v) {
		const auto kept = table;
		word(table, at, v);
		const bool no = !formats::parseRoamerWays(zones, near);
		table = kept;
		return no;
	};
	PT_CHECK(refused(zones, 2, 1));  // past 16 bits
	PT_CHECK(refused(zones, 4, 100));  // zone 100 twice
	PT_CHECK(refused(near, 0, 0) && refused(near, 0, 6));
	PT_CHECK(refused(near, 2, 29));
	PT_CHECK(refused(near, formats::kRoamerNeighbourBytes + 4, 0));  // entry 1's neighbour 0 twice
}

// The wild state's save gives the roamers and the battle's zone back, and refuses an entry past the table.
void kept() {
	sim::wild::State s;
	s.roamers.present = 342;
	s.roamers.previous = 344;
	s.roamers.each[4] = {.zone = 345, .ivs = 5, .personality = 6, .species = 145, .hp = 7, .level = 60, .status = 8,
						 .active = true, .entry = 3};
	s.metIn = 342;
	const auto back = sim::wild::load(sim::wild::save(s));
	PT_CHECK(back && *back == s);
	const auto loads = [&s](auto damage) {
		sim::wild::State damaged = s;
		damage(damaged.roamers.each[4]);
		return sim::wild::load(sim::wild::save(damaged)).has_value();
	};
	using Roamer = sim::roamers::Roamer;
	PT_CHECK(!loads([](Roamer &r) { r.entry = formats::kRoamerZones; }));
	PT_CHECK(!loads([](Roamer &r) { r.level = 0; }));
	PT_CHECK(!loads([](Roamer &r) { r.level = 101; }));
	PT_CHECK(!loads([](Roamer &r) { r.species = 0; }));
	PT_CHECK(loads([](Roamer &r) { r = {.level = 200, .entry = 0xFF}; }));  // not active: anything
}

// A damaged record's HP is brought between 1 and the most, and a species the data does not have is refused.
void damagedHp() {
	sim::battle::Data data = test::battle::data();
	data.species.resize(2);
	data.species[1].baseStats = {45, 49, 49, 45, 65, 65};
	data.learnsets.resize(2);
	data.learnsets[1] = {{1, 33}};
	sim::roamers::Roamer roamer{.species = 1, .hp = 0, .level = 5, .active = true};
	const auto fallen = sim::roamers::pokemonOf(roamer, data);
	PT_CHECK(fallen && fallen->hp == 1);
	roamer.hp = 0xFFFF;
	const auto over = sim::roamers::pokemonOf(roamer, data);
	PT_CHECK(over && over->hp == over->maxHp);
	roamer.species = 0xFFFF;
	PT_CHECK(!sim::roamers::pokemonOf(roamer, data));
}

void romsRoamers() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr) {
		return;
	}
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const auto ways = formats::readRoamerWays(*image);
	PT_CHECK(ways.has_value());
	if (ways) {
		gamesRoamers(*ways);
		std::printf("roamers_test: the game's moves played\n");
	}
}

}  // namespace

int main() {
	roamerWays();
	roamersMove();
	roamersMeet();
	roamersLeft();
	kept();
	damagedHp();
	romsRoamers();
	return test::finish("roamers_test");
}
