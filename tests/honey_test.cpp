// The honey trees' rules (docs/re/script-commands/200-299.md, Commands 295-298): the trees by zone, the four special
// ones, what honey draws, the Pokémon met and the clock. With PT_ROM the tables of the ROM read.

#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

#include "rom_fixture.h"
#include "sim/honey.h"

using namespace pt;
namespace honey = sim::honey;

namespace {

constexpr std::int32_t kWholeDay = 1440;

// A generator whose next draw is `percent` when divided as the rules do.
sim::Lcg drawing(std::uint8_t percent) {
	constexpr std::uint32_t kPercent = 0x290;
	for (std::uint32_t seed = 0;; ++seed) {
		sim::Lcg made{seed << 12};
		sim::Lcg tried = made;
		if (tried.next() / kPercent == percent) {
			return made;
		}
	}
}

void trees() {
	honey::Zones zones{};
	zones[0] = 347;
	zones[20] = 256;
	PT_CHECK(honey::treeOf(zones, 347) == 0u && honey::treeOf(zones, 256) == 20u && !honey::treeOf(zones, 5));
	// Seen in the harness for this id; a tree named twice moves on, past the last to the first.
	PT_CHECK((honey::specialTrees(0xC8CE7175) == std::array<std::size_t, 4>{11, 17, 8, 12}));
	PT_CHECK((honey::specialTrees(0x14141414) == std::array<std::size_t, 4>{20, 0, 1, 2}));
	const std::vector<std::pair<std::int32_t, honey::Tree>> looks{{0, honey::Tree::Bare}, {1, honey::Tree::Ready},
																 {1080, honey::Tree::Ready}, {1081, honey::Tree::Waiting},
																 {kWholeDay, honey::Tree::Waiting}};
	for (const auto &[minutes, state] : looks) {
		PT_CHECK(honey::look({.minutes = minutes}) == state);
	}
}

void slathers() {
	constexpr std::uint32_t kTrainer = 0xC8CE7175;
	constexpr std::size_t kOrdinary = 0, kSpecial = 11;
	const auto on = [](std::size_t tree, std::uint8_t draw, std::uint8_t last) {
		formats::Honey h{.last = last};
		sim::Lcg field = drawing(draw);
		honey::slather(h, tree, kTrainer, field);
		return h;
	};
	constexpr std::uint8_t kOther = 5;
	// The group's edges, on an ordinary tree and a special one.
	struct Edge {
		std::size_t tree = 0;
		std::uint8_t draw = 0, group = 0;
	};
	const std::vector<Edge> edges{{kOrdinary, 0, 0}, {kOrdinary, 9, 0}, {kOrdinary, 10, 2}, {kOrdinary, 29, 2},
								  {kOrdinary, 30, 1}, {kOrdinary, 99, 1}, {kSpecial, 0, 3}, {kSpecial, 1, 0},
								  {kSpecial, 9, 0}, {kSpecial, 10, 1}, {kSpecial, 30, 2}};
	for (const auto &[tree, draw, group] : edges) {
		const formats::Honey h = on(tree, draw, kOther);
		const formats::HoneyTree &t = h.trees[tree];
		PT_CHECK(h.last == tree && t.group == group && t.slot < honey::kSlots && t.shake < 4);
		PT_CHECK(t.minutes == (group == 0 ? 0 : kWholeDay) && t.list == (group == 0 ? 0 : group - 1));
	}
	// The tree slathered last keeps its group below 90, even none, and is ready again after a wait.
	formats::Honey again{.last = kOrdinary};
	again.trees[kOrdinary] = {.list = 1, .group = 2};
	sim::Lcg keeps = drawing(89);
	sim::Lcg three = keeps;
	honey::slather(again, kOrdinary, kTrainer, keeps);
	PT_CHECK(again.trees[kOrdinary].group == 2 && again.trees[kOrdinary].list == 1 && again.trees[kOrdinary].minutes == kWholeDay);
	three.next(), three.next(), three.next();
	PT_CHECK(keeps == three);
	formats::Honey empty{.last = kOrdinary};
	keeps = drawing(0);
	honey::slather(empty, kOrdinary, kTrainer, keeps);
	PT_CHECK(empty.trees[kOrdinary].group == 0 && empty.trees[kOrdinary].minutes == kWholeDay);
}

void meets() {
	honey::Species species{};
	species[2][5] = 446;
	const formats::HoneyTree tree{.minutes = 5, .slot = 5, .list = 2, .group = 3};
	bool raised = false, kept = false;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		sim::Lcg one{seed << 20}, two = one;
		const auto plain = honey::meet(species, tree, false, one), high = honey::meet(species, tree, true, two);
		PT_CHECK(plain && high && plain->species == 446 && plain->level >= 5 && plain->level <= 15);
		const bool up = (one.next() & 0x8000) != 0;
		PT_CHECK(one == two && high->level == (up ? 15 : plain->level));
		raised |= up;
		kept |= !up;
	}
	PT_CHECK(raised && kept);
	sim::Lcg still{3};
	PT_CHECK(!honey::meet(species, {.slot = honey::kSlots}, false, still) && !honey::meet(species, {.list = honey::kLists}, false, still));
	PT_CHECK(still == sim::Lcg{3});
	PT_CHECK(honey::raisesLevels(46) && honey::raisesLevels(55) && honey::raisesLevels(72) && !honey::raisesLevels(0));
}

void passes() {
	formats::Honey h{};
	h.trees[0].minutes = 100;
	h.trees[20].minutes = 61;
	honey::pass(h, 61);
	PT_CHECK(h.trees[0].minutes == 39 && h.trees[1].minutes == 0 && h.trees[20].minutes == 0);
	honey::pass(h, 0xFFFFFFFF);
	PT_CHECK(h.trees[0].minutes == 0);
}

void lists() {
	std::vector<std::uint8_t> member(honey::kSlots * 4);
	PT_CHECK(!honey::parseList(member));  // species 0
	for (std::size_t n = 0; n < honey::kSlots; ++n) {
		member[4 * n] = static_cast<std::uint8_t>(n + 1);
	}
	auto read = honey::parseList(member);
	PT_CHECK(read && (*read)[5] == 6);
	for (std::size_t n = 0; n < member.size(); ++n) {
		PT_CHECK(!honey::parseList(rom::Bytes(member).first(n)));
	}
	member[1] = 0xFF;
	PT_CHECK(!honey::parseList(member));
}

void ofTheRom(const rom::Image &image) {
	auto tables = honey::readTables(image);
	PT_CHECK(tables.has_value());
	if (tables) {
		PT_CHECK(honey::treeOf(tables->zones, 347) == 0u && honey::treeOf(tables->zones, 256) == 20u);
	}
}

}  // namespace

int main() {
	trees();
	slathers();
	meets();
	passes();
	lists();
	if (const char *path = std::getenv("PT_ROM")) {
		auto image = rom::Image::load(path);
		PT_CHECK(image.has_value());
		if (image) {
			ofTheRom(*image);
		}
	}
	return test::finish("honey_test");
}
