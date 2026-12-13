// Encounter records and the zone table on synthetic data built here; and, when PT_ROM names the player's ROM, all of
// them in it.

#include <cstdlib>

#include "formats/encounters.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;

namespace {

constexpr std::size_t species = 493;

Blob record(bool grass) {
	Blob r(424, 0);
	if (grass) {
		test::put32(r, 0, 10);
		for (std::uint32_t k = 0; k < 12; ++k) {
			test::put32(r, 4 + 8 * k, 2 + k);
			test::put32(r, 8 + 8 * k, 100 + k);
		}
		for (std::size_t at = 0x64; at < 0x8C; at += 4)
			test::put32(r, at, 7);
		for (std::size_t at = 0xA4; at < 0xCC; at += 4)
			test::put32(r, at, 8);
		test::put32(r, 0x8C, 100);
		test::put32(r, 0xA0, 3);
	}
	test::put32(r, 0x124, 25);  // old rod
	for (std::size_t k = 0; k < 5; ++k) {
		std::size_t s = 0x128 + 8 * k;
		r[s] = static_cast<std::uint8_t>(20 + k);
		r[s + 1] = 10;
		test::put32(r, s + 4, 129);
	}
	return r;
}

void readsBack() {
	auto r = formats::readEncounterRecord(record(true), species);
	PT_CHECK(r.has_value());
	if (r) {
		PT_CHECK(r->grassRate == 10 && r->grass[11].level == 13 && r->grass[11].species == 111);
		PT_CHECK(r->radar[3] == 7 && r->dualSlot[9] == 8 && r->unknown8C[0] == 100 && r->formIndex == 3);
		PT_CHECK(r->oldRod.rate == 25 && r->oldRod.slots[4].maxLevel == 24 && r->oldRod.slots[4].minLevel == 10 &&
		         r->oldRod.slots[4].species == 129 && r->surf.rate == 0 && r->surf.slots[0].species == 0);
	}
	auto n = formats::readEncounterRecord(record(false), species);
	PT_CHECK(n && n->grassRate == 0 && n->grass[0].species == 0);
}

void refuses() {
	Blob good = record(true);
	for (std::size_t n : {0uz, 4uz, 423uz})
		PT_CHECK(!formats::readEncounterRecord(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n)), species));
	auto refusedWith = [&](const Blob &base, std::size_t at, std::uint32_t v) {
		Blob b = base;
		test::put32(b, at, v);
		return !formats::readEncounterRecord(b, species).has_value();
	};
	PT_CHECK(refusedWith(good, 8, 0));  // grass with an empty slot
	PT_CHECK(refusedWith(good, 8, 494));  // past the species
	PT_CHECK(refusedWith(good, 8, 0x10064));  // high half set
	PT_CHECK(refusedWith(good, 4, 101));  // level
	PT_CHECK(refusedWith(good, 0x7C, 0));  // radar empty with grass
	PT_CHECK(refusedWith(record(false), 0x6C, 7));  // a day species with no grass
	PT_CHECK(refusedWith(good, 0x8C, 50));
	PT_CHECK(refusedWith(good, 0x98, 1));
	PT_CHECK(refusedWith(good, 0xA0, 9));
	PT_CHECK(refusedWith(good, 0x124, 0));  // slots without a rate
	PT_CHECK(refusedWith(good, 0xCC, 5));  // a rate without slots
	Blob range = good;
	range[0x129] = 30;  // lowest above highest
	PT_CHECK(!formats::readEncounterRecord(range, species));
	Blob pad = good;
	pad[0x12A] = 1;
	PT_CHECK(!formats::readEncounterRecord(pad, species));
}

void zones() {
	Blob arm9(formats::kZoneTable.offset + 24 * formats::zoneCount, 0);
	for (std::size_t z = 0; z < formats::zoneCount; ++z) {
		std::size_t at = formats::kZoneTable.offset + 24 * z;
		arm9[at] = 4;
		test::put16(arm9, at + 2, 1);
		test::put16(arm9, at + 0x0E, z % 2 ? 0xFFFF : 2);
		test::put16(arm9, at + 0x10, 5);
		arm9[at + 0x17] = 9;
	}
	formats::ZoneLimits limits{5, 2, 1, 1, 3, 6};
	auto z = formats::readZones(arm9, limits);
	PT_CHECK(z && z->size() == formats::zoneCount && (*z)[0].area == 4 && (*z)[0].encounters == 2 &&
	         (*z)[1].encounters == formats::Zone::noEncounters && (*z)[7].events == 5 && (*z)[7].rest[5] == 9);
	PT_CHECK(!formats::readZones(Blob(arm9.begin(), arm9.end() - 1), limits));
	for (auto f : {&formats::ZoneLimits::areas, &formats::ZoneLimits::matrices, &formats::ZoneLimits::encounterRecords,
	               &formats::ZoneLimits::eventFiles, &formats::ZoneLimits::scripts, &formats::ZoneLimits::messageBanks}) {
		formats::ZoneLimits tight = limits;
		--(tight.*f);
		if (f == &formats::ZoneLimits::scripts || f == &formats::ZoneLimits::messageBanks)
			tight.*f = 0;
		PT_CHECK(!formats::readZones(arm9, tight));
	}
}

// The swarm table: 22 zones, u32 each; a zone past the zones or a cut table is refused.
void swarmZones() {
	Blob table(formats::kSwarmZones * 4, 0);
	for (std::size_t i = 0; i < formats::kSwarmZones; ++i) {
		test::put16(table, 4 * i, static_cast<std::uint16_t>(300 + i));
	}
	auto z = formats::parseSwarmZones(table);
	PT_CHECK(z && (*z)[0] == 300 && (*z)[21] == 321);
	PT_CHECK(!formats::parseSwarmZones(Blob(table.begin(), table.end() - 1)));
	table[2] = 1;  // zone 0x10000 + 300
	PT_CHECK(!formats::parseSwarmZones(table));
}

void gardenSpecies() {
	Blob table(formats::kGardenSpecies * 4, 0);
	for (std::size_t i = 0; i < formats::kGardenSpecies; ++i) {
		test::put16(table, 4 * i, static_cast<std::uint16_t>(100 + i));
	}
	auto g = formats::parseGardenSpecies(table, species);
	PT_CHECK(g && (*g)[0] == 100 && (*g)[15] == 115);
	PT_CHECK(!formats::parseGardenSpecies(Blob(table.begin(), table.end() - 1), species));
	test::put16(table, 4 * 3, 0);  // no species
	PT_CHECK(!formats::parseGardenSpecies(table, species));
	test::put16(table, 4 * 3, species + 1);
	PT_CHECK(!formats::parseGardenSpecies(table, species));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("encounters_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	auto records = tree.archive("fielddata/encountdata/pl_enc_data.narc");
	PT_CHECK(records.has_value());
	if (!records)
		return;
	std::size_t read = 0;
	for (std::size_t i = 0; i < records->size(); ++i)
		read += formats::readEncounterRecord(*records->member(i), species).has_value();
	PT_CHECK(read == 183);
	auto count = [&](const char *p) {
		auto a = tree.archive(p);
		return a ? a->size() : 0;
	};
	formats::ZoneLimits limits{count("fielddata/areadata/area_data.narc"), count("fielddata/mapmatrix/map_matrix.narc"),
	                           count("fielddata/script/scr_seq.narc"), count("msgdata/pl_msg.narc"), records->size(),
	                           count("fielddata/eventdata/zone_event.narc")};
	const auto &arm9 = image->header().arm9;
	auto zones = formats::readZones(image->bytes().subspan(arm9.romOffset, arm9.size), limits);
	PT_CHECK(zones.has_value());
	std::size_t named = 0;
	if (zones)
		for (const auto &z : *zones)
			named += z.encounters != formats::Zone::noEncounters;
	PT_CHECK(named == 154);
	// Entries 0, 1 and 21 as tools/harness/script_sandgem_swarm.py's 227 gave them.
	auto swarms = formats::readSwarmZones(*image);
	PT_CHECK(swarms && (*swarms)[0] == 342 && (*swarms)[1] == 343 && (*swarms)[21] == 203);
	// Zone 415's byte, as the game's first save in the bedroom holds it (saves.md, Block 0, 0x12EA).
	auto zoneBytes = formats::readZoneBytes(*image);
	PT_CHECK(zoneBytes && zoneBytes->size() == formats::zoneCount && (*zoneBytes)[415] == 4);
	// The 16 species of the explainer's reading, as tools/harness/script_garden.py's 493 gave entries 0, 5 and 14.
	auto garden = tree.member(formats::kGardenArchive, formats::kGardenMember);
	auto visitors = garden ? formats::parseGardenSpecies(*garden, species) : std::unexpected(garden.error());
	PT_CHECK(visitors && (*visitors)[0] == 133 && (*visitors)[5] == 35 && (*visitors)[14] == 113);
	std::printf("encounters_test: player's ROM: %zu records, %zu zones name one\n", read, named);
}

}  // namespace

int main() {
	readsBack();
	refuses();
	zones();
	swarmZones();
	gardenSpecies();
	playersRom();
	return test::finish("encounters_test");
}
