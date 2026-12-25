// The berry patches (docs/design/berries.md): the growth data and patch records read, refused and written back; the
// growth rules against tools/harness/berry_growth.py's run; mulch, regrowth and death; and with the player's ROM the
// growth table.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "formats/berries.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/berries.h"

using namespace pt;
using test::failures;

namespace {

namespace fb = formats::berries;
namespace sb = sim::berries;

// Berry 1 as nuts_data.narc gives it: 3 hours a stage, 15 moisture an hour, a yield factor of 1.
constexpr fb::Growth kFirst{3, 15, 1};

fb::GrowthTable table() {
	fb::GrowthTable t{};
	t.fill(fb::Growth{24, 7, 2});
	t[0] = kFirst;
	return t;
}

void reads() {
	std::vector<std::uint8_t> m(fb::kMemberSize);
	m[3] = 2;
	m[4] = 24;
	m[5] = 7;
	auto g = fb::readGrowth(m);
	PT_CHECK(g && *g == (fb::Growth{24, 7, 2}));
	PT_CHECK(!fb::readGrowth(std::vector<std::uint8_t>(fb::kMemberSize - 1)));
	m[4] = 0;
	PT_CHECK(!fb::readGrowth(m));

	fb::Patch p{7, 3, 0x1234, 59, 2, 0x0203, 85, 4, 2, true};
	const auto bytes = fb::patchBytes(p);
	auto back = fb::readPatch(bytes);
	PT_CHECK(back && *back == p);
	PT_CHECK(bytes[2] == 0x34 && bytes[3] == 0x12 && bytes[7] == 0 && bytes[0xD] == 1);
	PT_CHECK(!fb::readPatch(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 1)));
	for (const auto &[at, v] : {std::pair<std::size_t, std::uint8_t>{0, 65}, {1, 6}, {4, 60}, {0xA, 101}, {0xB, 6},
								 {0xC, 5}, {0xD, 2}}) {
		auto bad = bytes;
		bad[at] = v;
		PT_CHECK(!fb::readPatch(bad));
	}
}

// tools/harness/berry_growth.py: berry 1 planted with a minute left, then 2, 60 and 600 minutes.
void growsAsTheGame() {
	const auto t = table();
	fb::Patches ps{};
	ps[0] = fb::Patch{1, 1, 1, 0, 0, 0, 100, 5, 0, true};
	ps[1] = fb::Patch{1, 1, 1, 0, 0, 0, 100, 5, 0, false};  // inactive: not grown
	sb::grow(ps, t, 2);
	PT_CHECK((ps[0] == fb::Patch{1, 2, 179, 2, 0, 0, 100, 5, 0, true}));
	sb::grow(ps, t, 60);
	PT_CHECK((ps[0] == fb::Patch{1, 2, 119, 2, 0, 0, 85, 5, 0, true}));
	sb::grow(ps, t, 600);
	PT_CHECK((ps[0] == fb::Patch{1, 5, 599, 1, 0, 3, 0, 3, 0, true}));
	PT_CHECK((ps[1] == fb::Patch{1, 1, 1, 0, 0, 0, 100, 5, 0, false}));
}

void mulchAndRegrowth() {
	PT_CHECK(sb::stageMinutes(kFirst, 0) == 180 && sb::stageMinutes(kFirst, sb::kGrowthMulch) == 135 &&
			 sb::stageMinutes(kFirst, sb::kDampMulch) == 270 && sb::stageMinutes(kFirst, sb::kStableMulch) == 180);
	PT_CHECK(sb::dryingPerHour(kFirst, sb::kGrowthMulch) == 22 && sb::dryingPerHour(kFirst, sb::kDampMulch) == 7);
	PT_CHECK(sb::ripeStages(sb::kStableMulch) == 6 && sb::ripeStages(sb::kGooeyMulch) == 4);
	PT_CHECK(sb::regrowLimit(sb::kGooeyMulch) == 15 && sb::regrowLimit(0) == 10);
	const auto t = table();
	// Ripe, its hold over: a sprout again with full points, one regrowth counted, and the berries gone.
	fb::Patches ps{};
	ps[0] = fb::Patch{1, 5, 1, 0, 0, 3, 0, 1, 0, true};
	sb::grow(ps, t, 1);
	PT_CHECK((ps[0] == fb::Patch{1, 2, 180, 0, 1, 0, 0, 5, 0, true}));
	// At its ninth regrowth the tenth ends it.
	ps[0] = fb::Patch{1, 5, 1, 0, 9, 3, 0, 1, 0, true};
	sb::grow(ps, t, 1);
	PT_CHECK(ps[0] == fb::Patch{});
	ps[0] = fb::Patch{1, 5, 1, 0, 9, 3, 0, 1, sb::kGooeyMulch, true};
	sb::grow(ps, t, 1);
	PT_CHECK(ps[0].stage == 2 && ps[0].regrows == 10);
	// A lifespan's minutes at once: gone. Grown a step at a time it ends by its tenth regrowth first, at the start of
	// stage length 70 (a minute, then 7 of each of the ten lives).
	const std::uint32_t lifespan = 180 * ((4 + 3) * 10 + 1);
	ps[0] = fb::Patch{1, 1, 1, 0, 0, 0, 100, 5, 0, true};
	auto other = ps;
	sb::grow(ps, t, lifespan);
	PT_CHECK(ps[0] == fb::Patch{});
	sb::grow(other, t, 1 + 180 * 70 - 1);
	PT_CHECK(other[0].berry == 1 && other[0].regrows == 9);
	sb::grow(other, t, 1);
	PT_CHECK(other[0] == fb::Patch{});
	// Dry from the start: each dry hour costs a point, never below 0, and the berries are at least 2.
	ps[0] = fb::Patch{1, 4, 180, 0, 0, 0, 0, 5, 0, true};
	sb::grow(ps, t, 180);
	PT_CHECK(ps[0].stage == 5 && ps[0].points == 2 && ps[0].berries == 2);
}

void plantsAndPicks() {
	const auto t = table();
	fb::Patch p{};
	sb::setMulch(p, 96);  // Damp Mulch
	sb::plant(p, 1, t);
	PT_CHECK((p == fb::Patch{1, 1, 270, 0, 0, 0, 100, 5, sb::kDampMulch, true}));
	p.moisture = 3;
	sb::water(p);
	PT_CHECK(p.moisture == 100);
	PT_CHECK(!sb::pick(p).has_value());
	p.stage = 5;
	p.berries = 6;
	PT_CHECK((sb::pick(p) == sb::Picked{149, 6}) && p == fb::Patch{});
	sb::setMulch(p, 0);
	PT_CHECK(p.mulch == 0);
	sb::setMulch(p, 98);
	PT_CHECK(p.mulch == sb::kGooeyMulch);
}

// A new game's patches from a table of pairs (item, count): ripe for four stage lengths, full, 3 points, not active.
void startsGarden() {
	std::vector<std::uint8_t> pairs(fb::kStartingPatches * fb::kStartingPairBytes);
	for (std::size_t n = 0; n < fb::kStartingPatches; ++n) {
		pairs[4 * n] = n == 0 ? 149 : 150;  // berries 1 and 2
		pairs[4 * n + 2] = 2;
	}
	auto g = fb::startingGarden(pairs, table());
	PT_CHECK(g.has_value());
	if (g) {
		const fb::Patch first{1, fb::kLastStage, 3 * 60 * 4, 0, 0, 2, fb::kMostMoisture, 3, 0, false};
		PT_CHECK((*g)[0] == first && (*g)[1].berry == 2 && (*g)[1].minutesLeft == 24 * 60 * 4);
		PT_CHECK((*g)[fb::kStartingPatches] == fb::Patch{} && (*g).back() == fb::Patch{});
	}
	pairs[4 * 5] = 148;  // no berry
	PT_CHECK(!fb::startingGarden(pairs, table()));
	pairs.pop_back();
	PT_CHECK(!fb::startingGarden(pairs, table()));
}

// What the field shows of a patch, as tools/harness/berry_plants.py and looks.md (Look 100) have it.
void shows() {
	namespace sb = sim::berries;
	const auto patch = [](std::uint8_t berry, std::uint8_t stage, std::uint8_t moisture) {
		fb::Patch p;
		p.berry = berry;
		p.stage = stage;
		p.moisture = moisture;
		return p;
	};
	PT_CHECK(!sb::plantLook({}) && !sb::plantLook(patch(7, 1, 100)));
	PT_CHECK(sb::plantLook(patch(7, 2, 0)) == 0x1000 && sb::plantLook(patch(1, 3, 0)) == 0x1001);
	PT_CHECK(sb::plantLook(patch(9, 4, 0)) == 0x101A && sb::plantLook(patch(64, 5, 0)) == 0x10C0);
	PT_CHECK(sb::isPlant(0x1000) && sb::isPlant(0x10C0) && !sb::isPlant(0x10C1) && !sb::isPlant(sb::kPatchLook));
	PT_CHECK(!sb::soilOf({}) && sb::soilOf(patch(7, 1, 0)) == sb::Soil::Dry && sb::soilOf(patch(7, 1, 1)) == sb::Soil::Damp);
	PT_CHECK(sb::soilOf(patch(7, 5, 50)) == sb::Soil::Damp && sb::soilOf(patch(7, 5, 51)) == sb::Soil::Wet);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("berries_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto t = fb::readGrowthTable(fs::Tree(*image));
	PT_CHECK(t.has_value());
	if (!t) {
		std::fprintf(stderr, "%s\n", t.error().message.c_str());
		return;
	}
	PT_CHECK((*t)[0] == kFirst && ((*t)[63] == fb::Growth{24, 7, 1}));
	std::printf("berries_test: the player's ROM: 64 berries, the first %u hours a stage\n", (*t)[0].hours);
	auto start = rom::codeAt(*image, fb::kStartingGarden, fb::kStartingPatches * fb::kStartingPairBytes)
					 .and_then([&](rom::Bytes b) { return fb::startingGarden(b, *t); });
	PT_CHECK(start && (*start)[0].berry == 7 && (*start)[117].berry == 25 && (*start)[118] == fb::Patch{});
}

}  // namespace

int main() {
	reads();
	growsAsTheGame();
	mulchAndRegrowth();
	plantsAndPicks();
	startsGarden();
	shows();
	playersRom();
	return test::finish("berries_test");
}
