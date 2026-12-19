// The Battle Frontier's trainer and set members on synthetic data built here; and, when PT_ROM names the player's ROM,
// every member of pl_btdtr.narc, pl_btdpm.narc and pl_bsdpm.narc (docs/re/frontier-sets.md).

#include <cstdlib>

#include "formats/frontier_sets.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::formats::frontier;
using test::Blob;

namespace {

void trainers() {
	Blob b;
	test::append16(b, 97);
	test::append16(b, 2);
	test::append16(b, 5);
	test::append16(b, 950);
	auto t = readFacilityTrainer(b);
	PT_CHECK(t && *t == (FacilityTrainer{97, {5, 950}}));
	test::append16(b, 0);  // padding
	PT_CHECK(readFacilityTrainer(b).has_value());
	const Blob cut(b.begin(), b.begin() + 6);
	PT_CHECK(!readFacilityTrainer(cut));
	PT_CHECK(!readFacilityTrainer(Blob{1, 0, 0}));
	Blob big = b;
	big[2] = 0xFF;  // 255 sets in 10 bytes
	PT_CHECK(!readFacilityTrainer(big));
	Blob none;
	test::append16(none, 3);
	test::append16(none, 0);
	auto empty = readFacilityTrainer(none);
	PT_CHECK(empty && empty->sets.empty());
}

void sets() {
	Blob b;
	test::append16(b, 487);
	for (const unsigned m : {89u, 0u, 344u, 218u}) {
		test::append16(b, m);
	}
	b.push_back(0x21);
	b.push_back(13);
	test::append16(b, 234);
	test::append16(b, 1);
	auto s = readFacilitySet(b);
	PT_CHECK(s && *s == (FacilitySet{487, 1, {89, 0, 344, 218}, 0x21, 13, 234}));
	Blob longer = b;
	longer.push_back(0);
	PT_CHECK(!readFacilitySet(longer));
	PT_CHECK(!readFacilitySet(Blob(b.begin(), b.end() - 1)));
	Blob natured = b;
	natured[0xB] = 25;
	PT_CHECK(!readFacilitySet(natured));
	Blob formed = b;
	formed[0xF] = 0x08;  // form 0x801
	PT_CHECK(!readFacilitySet(formed));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("frontier_sets_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	constexpr const char *kTrainers = "battle/b_pl_tower/pl_btdtr.narc";
	auto archive = tree.archive(kTrainers);
	PT_CHECK(archive.has_value());
	std::size_t sets = 0;
	for (const char *p : {"battle/b_pl_tower/pl_btdpm.narc", "battle/b_pl_stage/pl_bsdpm.narc"}) {
		auto a = tree.archive(p);
		PT_CHECK(a.has_value());
		for (std::size_t i = 0; a && i < a->size(); ++i) {
			auto m = tree.member(p, i);
			PT_CHECK(m && readFacilitySet(*m));
		}
		sets = sets == 0 && a ? a->size() : sets;
	}
	for (std::size_t i = 0; archive && i < archive->size(); ++i) {
		auto m = tree.member(kTrainers, i);
		auto t = m ? readFacilityTrainer(*m) : std::unexpected(m.error());
		PT_CHECK(t.has_value());
		for (const std::uint16_t s : t ? t->sets : std::vector<std::uint16_t>{}) {
			PT_CHECK(s > 0 && s < sets);
		}
	}
}

}  // namespace

int main() {
	trainers();
	sets();
	playersRom();
	return test::finish("frontier_sets_test");
}
