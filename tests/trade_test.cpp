// The in-game trades (trade.md): a synthetic record, truncated and corrupt ones, the swap into a party, and with the
// player's ROM the four trades.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "formats/trade.h"
#include "sim/trade.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

namespace trade = formats::trade;

void put32(std::vector<std::uint8_t> &b, std::size_t at, std::uint32_t v) {
	for (std::size_t i = 0; i < 4; ++i) {
		b[at + i] = static_cast<std::uint8_t>(v >> 8 * i);
	}
}

// Species 25 for 133, IVs 1-6, trainer id 0x00012345, contest values 10-14, personality 0xCAFE, item 300, a female
// trainer, language 5, and 7 and 8 in the two words the trade does not read.
std::vector<std::uint8_t> synthetic() {
	std::vector<std::uint8_t> b(trade::kRecordSize);
	put32(b, 0x00, 25);
	for (std::uint32_t i = 0; i < 6; ++i) {
		put32(b, 0x04 + 4 * i, i + 1);
	}
	put32(b, 0x1C, 7);
	put32(b, 0x20, 0x12345);
	for (std::uint32_t i = 0; i < 5; ++i) {
		put32(b, 0x24 + 4 * i, 10 + i);
	}
	put32(b, 0x38, 0xCAFE);
	put32(b, 0x3C, 300);
	put32(b, 0x40, 1);
	put32(b, 0x44, 8);
	put32(b, 0x48, 5);
	put32(b, 0x4C, 133);
	return b;
}

void reads() {
	auto r = trade::readRecord(synthetic());
	PT_CHECK(r.has_value());
	if (!r) {
		return;
	}
	PT_CHECK(r->species == 25 && r->wanted == 133 && r->trainerId == 0x12345 && r->personality == 0xCAFE);
	PT_CHECK((r->ivs == std::array<std::uint8_t, 6>{1, 2, 3, 4, 5, 6}));
	PT_CHECK((r->contest == std::array<std::uint8_t, 5>{10, 11, 12, 13, 14}));
	PT_CHECK(r->item == 300 && r->trainerGender == 1 && r->language == 5 && r->unread1C == 7 && r->unread44 == 8);
}

void refuses() {
	auto b = synthetic();
	PT_CHECK(!trade::readRecord(std::span(b).first(trade::kRecordSize - 1)));
	b.push_back(0);
	PT_CHECK(!trade::readRecord(b));
	const auto with = [](std::size_t at, std::uint32_t v) {
		auto c = synthetic();
		put32(c, at, v);
		return trade::readRecord(c).has_value();
	};
	PT_CHECK(!with(0x00, 0) && !with(0x00, 494) && !with(0x4C, 0) && !with(0x4C, 494));
	PT_CHECK(!with(0x04, 32) && !with(0x18, 32) && with(0x18, 31));
	PT_CHECK(!with(0x34, 256) && !with(0x3C, 0x10000) && !with(0x40, 2) && !with(0x48, 256));
}

// Species 25 (base stats 50 each, growth rate 0 at 10 experience a level) learning move 7 at 1 and 8 at 5; species 4
// the party member given.
sim::battle::Data swapData() {
	sim::battle::Data d;
	d.species.resize(26);
	d.learnsets.resize(26);
	d.species[25].baseStats = {50, 50, 50, 50, 50, 50};
	d.species[25].abilities = {3, 4};
	d.species[4] = d.species[25];
	d.learnsets[25] = {{1, 7}, {5, 8}};
	d.moves.resize(9);
	d.moves[7].pp = 20;
	d.moves[8].pp = 10;
	formats::ExperienceTable table{};
	for (std::uint32_t l = 0; l < table.size(); ++l) {
		table[l] = 10 * l;
	}
	d.growth = {table};
	return d;
}

void swaps() {
	auto record = trade::readRecord(synthetic());
	const auto data = swapData();
	sim::wild::State state;
	state.party.resize(2);
	state.party[1].species = 4;
	state.party[1].level = 12;
	const std::vector<std::uint16_t> nickname{1, 2, 3}, trainer{4, 5};
	auto traded = sim::trade::swap(state, 1, *record, nickname, trainer, data);
	PT_CHECK(traded.has_value());
	if (!traded) {
		std::fprintf(stderr, "%s\n", traded.error().message.c_str());
		return;
	}
	const auto &b = state.party[1];
	PT_CHECK(b.species == 25 && b.level == 12 && b.personality == 0xCAFE && b.trainerId == 0x12345 && b.item == 300);
	PT_CHECK(b.ivs == (1u | 2u << 5 | 3u << 10 | 4u << 15 | 5u << 20 | 6u << 25) && b.experience == 120);
	PT_CHECK(b.moves[0] == 7 && b.moves[1] == 8 && b.pp[1] == 10 && b.hp == b.maxHp && b.maxHp > 0);
	PT_CHECK(b.nickname[0] == 1 && b.nickname[2] == 3 && b.nickname[3] == 0xFFFF && b.ability == 3);
	PT_CHECK(traded->trainerName[1] == 5 && traded->trainerName[2] == 0xFFFF && traded->trainerGender == 1);
	PT_CHECK(traded->language == 5 && traded->level == 12 && traded->contest[4] == 14 && traded->personality == 0xCAFE);
	PT_CHECK(state.party[0].species == 0 && (state.dexCaught[3] & 1u) && (state.dexSeen[3] & 1u));
	PT_CHECK(!sim::trade::swap(state, 2, *record, nickname, trainer, data));
	const std::vector<std::uint16_t> long_(11, 1), longTrainer(8, 1);
	PT_CHECK(!sim::trade::swap(state, 1, *record, long_, trainer, data));
	PT_CHECK(!sim::trade::swap(state, 1, *record, nickname, longTrainer, data));
	state.party[0].level = 0;
	PT_CHECK(!sim::trade::swap(state, 0, *record, nickname, trainer, data));
	auto other = *record;
	other.species = 26;
	PT_CHECK(!sim::trade::swap(state, 1, other, nickname, trainer, data));
}

// The harness's four trades (trade_swap.py): what each gives and wants.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("trade_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto records = trade::readRecords(tree);
	PT_CHECK(records.has_value());
	if (!records) {
		std::fprintf(stderr, "%s\n", records.error().message.c_str());
		return;
	}
	PT_CHECK(records->size() == trade::kTradeCount);
	PT_CHECK((*records)[0].species == 63 && (*records)[0].wanted == 66 && (*records)[3].language == 5);
	PT_CHECK((*records)[2].item == 229 && (*records)[1].contest[4] == 20 && (*records)[1].trainerGender == 0);
}

}  // namespace

int main() {
	reads();
	refuses();
	swaps();
	playersRom();
	return test::finish("trade_test");
}
