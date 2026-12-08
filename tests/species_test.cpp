// Species records, experience tables, evolutions and learnsets on synthetic data built here; and, when PT_ROM names
// the player's ROM, all of them in it.

#include <algorithm>
#include <cstdlib>

#include "formats/species.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;

namespace {

Blob record() {
	Blob r(44, 0);
	for (std::uint8_t k = 0; k < 6; ++k)
		r[k] = static_cast<std::uint8_t>(40 + k);
	r[6] = 3;
	r[7] = 17;
	test::put16(r, 0x0A, 0x0FFF);
	test::put16(r, 0x0C, 9);
	r[0x10] = 127;
	r[0x13] = 5;
	r[0x14] = 15;
	r[0x16] = 65;
	r[0x28] = 0x0F;
	return r;
}

void speciesRecord() {
	auto r = formats::readSpecies(record(), 10);
	PT_CHECK(r && r->baseStats[5] == 45 && r->types[1] == 17 && r->effortYield == 0x0FFF && r->heldItems[0] == 9 &&
	         r->genderRatio == 127 && r->growthRate == 5 && r->abilities[0] == 65 && r->machineMoves[12] == 0x0F);
	PT_CHECK(formats::readSpecies(Blob(44, 0), 1).has_value());  // record 0 is all zero
	PT_CHECK(!formats::readSpecies(Blob(43, 0), 1));
	for (auto [at, v] : std::initializer_list<std::pair<std::size_t, std::uint8_t>>{
	         {6, 18}, {0x0B, 0x10}, {0x0C, 10}, {0x10, 100}, {0x13, 6}, {0x15, 16}, {0x1A, 1}, {0x28, 0x10}, {0x2B, 1}}) {
		Blob b = record();
		b[at] = v;
		PT_CHECK(!formats::readSpecies(b, 10));
	}
}

// A gender from the ratio and the personality's low byte (species.md, Personal records).
void gender() {
	PT_CHECK(formats::genderOf(127, 0x7E) == formats::kFemale && formats::genderOf(127, 0x7F) == formats::kMale);
	PT_CHECK(formats::genderOf(255, 0) == formats::kGenderless && formats::genderOf(0, 0) == formats::kMale);
	PT_CHECK(formats::genderOf(254, 0xFF) == formats::kFemale && formats::genderOf(31, 0x1F) == formats::kMale);
}

void experience() {
	Blob t;
	for (std::uint32_t k = 0; k < 101; ++k)
		test::append32(t, k < 2 ? 0 : k * k * k);
	auto e = formats::readExperienceTable(t);
	PT_CHECK(e && (*e)[100] == 1000000);
	PT_CHECK(!formats::readExperienceTable(Blob(t.begin(), t.end() - 4)));
	Blob flat = t;
	test::put32(flat, 4 * 50, 49 * 49 * 49);
	PT_CHECK(!formats::readExperienceTable(flat));
	Blob start = t;
	test::put32(start, 4, 1);
	PT_CHECK(!formats::readExperienceTable(start));
}

void regional() {
	Blob t;
	for (const std::uint32_t n : {0u, 4u, 0u, 3u, 2u, 1u})
		test::append16(t, n);
	auto r = formats::readRegionalDex(t, 5);
	PT_CHECK(r && r->size() == 6 && (*r)[0] == 0 && (*r)[1] == 4 && (*r)[2] == 0 && (*r)[5] == 1);
	PT_CHECK(!formats::readRegionalDex(Blob(t.begin(), t.end() - 1), 5));
	PT_CHECK(!formats::readRegionalDex(Blob(t.begin(), t.end() - 2), 5));
	Blob twice = t;
	test::put16(twice, 2 * 4, 1);
	PT_CHECK(!formats::readRegionalDex(twice, 5));
	Blob zero = t;
	test::put16(zero, 0, 3);
	PT_CHECK(!formats::readRegionalDex(zero, 5));
	Blob past = t;
	test::put16(past, 2 * 3, 6);
	PT_CHECK(!formats::readRegionalDex(past, 5));
}

void evolutions() {
	Blob e(44, 0);
	test::put16(e, 0, 4);  // method
	test::put16(e, 2, 16);  // parameter
	test::put16(e, 4, 2);  // target
	auto r = formats::readEvolutions(e, 493);
	PT_CHECK(r && r->size() == 1 && (*r)[0].method == 4 && (*r)[0].parameter == 16 && (*r)[0].target == 2);
	Blob gap = e;
	test::put16(gap, 12, 4);
	test::put16(gap, 16, 3);
	PT_CHECK(!formats::readEvolutions(gap, 493));  // used entry after an empty one
	Blob noTarget = e;
	test::put16(noTarget, 4, 0);
	PT_CHECK(!formats::readEvolutions(noTarget, 493));
	Blob method = e;
	test::put16(method, 0, 27);
	PT_CHECK(!formats::readEvolutions(method, 493));
	PT_CHECK(!formats::readEvolutions(e, 1));
	Blob tail = e;
	tail[43] = 1;
	PT_CHECK(!formats::readEvolutions(tail, 493));
}

void learnsets() {
	Blob l;
	for (std::uint32_t w : {1u << 9 | 33u, 7u << 9 | 45u, 0xFFFFu})
		test::append16(l, w);
	l.resize(8, 0);
	auto r = formats::readLearnset(l, 471);
	PT_CHECK(r && r->size() == 2 && (*r)[1].level == 7 && (*r)[1].move == 45);
	PT_CHECK(!formats::readLearnset(l, 45));
	Blob longer = l;
	longer.resize(12, 0);
	PT_CHECK(!formats::readLearnset(longer, 471));
	Blob dirty = l;
	dirty[7] = 1;
	PT_CHECK(!formats::readLearnset(dirty, 471));
	PT_CHECK(!formats::readLearnset(Blob(l.begin(), l.begin() + 4), 471));  // no end
	Blob level = l;
	test::put16(level, 0, 101u << 9 | 33u);
	PT_CHECK(!formats::readLearnset(level, 471));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("species_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	auto personal = tree.archive("poketool/personal/pl_personal.narc");
	auto growth = tree.archive("poketool/personal/pl_growtbl.narc");
	auto evo = tree.archive("poketool/personal/evo.narc");
	auto learn = tree.archive("poketool/personal/wotbl.narc");
	auto moves = tree.archive("poketool/waza/pl_waza_tbl.narc");
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	PT_CHECK(personal && growth && evo && learn && moves && items);
	if (!personal || !growth || !evo || !learn || !moves || !items)
		return;
	std::size_t read = 0;
	for (std::size_t i = 0; i < personal->size(); ++i) {
		read += formats::readSpecies(*personal->member(i), items->size()).has_value();
		read += formats::readEvolutions(*evo->member(i), 493).has_value();
		read += formats::readLearnset(*learn->member(i), moves->size()).has_value();
	}
	for (std::size_t i = 0; i < growth->size(); ++i)
		read += formats::readExperienceTable(*growth->member(i)).has_value();
	PT_CHECK(read == 3 * 508 + 8);
	auto dex = tree.member("poketool/pl_pokezukan.narc", 0);
	auto regional = dex ? formats::readRegionalDex(*dex, 493) : std::unexpected(dex.error());
	PT_CHECK(regional && std::count_if(regional->begin(), regional->end(), [](std::uint16_t n) { return n != 0; }) == 210);
	std::printf("species_test: player's ROM: %zu members read\n", read);
}

}  // namespace

int main() {
	speciesRecord();
	experience();
	gender();
	regional();
	evolutions();
	learnsets();
	playersRom();
	return test::finish("species_test");
}
