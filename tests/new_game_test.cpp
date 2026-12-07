// A new game's fresh blocks (docs/re/new-game.md): the clock's day counts, the sections' layout, the fields a new
// game sets and the sections' checksums, on ROM tables built here.

#include <cstdint>
#include <vector>

#include "formats/save.h"
#include "rom_fixture.h"
#include "sim/new_game.h"

using namespace pt;
namespace ng = pt::sim::new_game;

namespace {

std::uint32_t get32(const std::vector<std::uint8_t> &b, std::size_t at) {
	return std::uint32_t{b[at]} | std::uint32_t{b[at + 1]} << 8 | std::uint32_t{b[at + 2]} << 16 | std::uint32_t{b[at + 3]} << 24;
}

void dayCounts() {
	PT_CHECK(ng::daysSince2000({2000, 1, 1, 0, 0, 0}) == 0);
	PT_CHECK(ng::daysSince2000({2000, 3, 1, 0, 0, 0}) == 60);  // 2000 is a leap year
	PT_CHECK(ng::daysSince2000({2001, 1, 1, 0, 0, 0}) == 366);
	PT_CHECK(ng::daysSince2000({2100, 3, 1, 0, 0, 0}) == 36584);  // 2100 is not
	PT_CHECK(ng::secondsSince2000({2000, 1, 2, 1, 2, 3}) == 86400 + 3723);
}

void layout() {
	for (std::size_t s = 1; s < ng::sectionCount; ++s) {
		PT_CHECK(ng::sectionOffset[s] >= ng::sectionOffset[s - 1] + ng::sectionSize[s - 1]);
	}
	PT_CHECK(ng::sectionOffset[ng::sectionCount - 1] + ng::sectionSize[ng::sectionCount - 1] <= 0xCF18);
}

void blocks() {
	ng::RomTables t;
	t.start[0] = 0x9F;
	t.markers[0] = 7;
	for (auto &name : t.boxNames) {
		name = {0x0101, 0x0102, 0xFFFF};
	}
	const auto out = ng::freshBlocks(t, {2026, 1, 1, 12, 0, 42});
	PT_CHECK(out.block0.size() == 0xCF18);
	PT_CHECK(out.block1.size() == 0x121C8);
	const auto &b = out.block0;
	// The clock, money and flag 0x960.
	PT_CHECK(get32(b, 0x14) == 26);
	PT_CHECK(get32(b, 0x2C) == 42);
	PT_CHECK(get32(b, ng::sectionOffset[1] + 0x18) == 3000);
	PT_CHECK((b[ng::sectionOffset[4] + 0x240 + 0x960 / 8] & 1) == 1);
	// The checksummed sections.
	for (const std::size_t s : {27u, 28u, 30u, 31u, 33u, 34u, 35u}) {
		const std::size_t from = ng::sectionOffset[s], length = ng::sectionSize[s] + 4;
		const std::uint16_t crc = formats::saveCrc16(rom::Bytes(b).subspan(from, length));
		PT_CHECK((b[from + length] | b[from + length + 1] << 8) == crc);
	}
	// The seeded ranges stay zero.
	for (const auto &[from, size] : ng::seededRanges()) {
		for (std::size_t i = from; i < from + size; ++i) {
			PT_CHECK(b[i] == 0);
		}
	}
	// Block 1: box names and wallpapers.
	PT_CHECK(out.block1[0x11EE4] == 0x01 && out.block1[0x11EE6] == 0x02);
	PT_CHECK(out.block1[0x121B4 + 17] == 1);
}

// The file a new game writes: readSave takes it, with the player, the start and the fresh money.
void file() {
	ng::RomTables t;
	PT_CHECK(!ng::newGameFile(t, {}, {{}, false}));
	PT_CHECK(!ng::newGameFile(t, {}, {std::vector<std::uint16_t>(8, 0x12B), false}));
	const auto chip = ng::newGameFile(t, {}, {{0x12B, 0x12C}, true});
	PT_CHECK(chip && chip->size() == 0x80000);
	if (!chip) {
		return;
	}
	const auto save = formats::readSave(*chip);
	PT_CHECK(save.has_value());
	if (!save) {
		return;
	}
	PT_CHECK(save->name[0] == 0x12B && save->name[1] == 0x12C && save->name[2] == 0xFFFF);
	PT_CHECK(save->gender == 1);
	PT_CHECK(save->zone == 415 && save->x == 4 && save->y == 6);
	PT_CHECK(save->money == 3000);
	PT_CHECK(save->party.empty());
}

}  // namespace

int main() {
	dayCounts();
	layout();
	blocks();
	file();
	return test::finish("new_game_test");
}
