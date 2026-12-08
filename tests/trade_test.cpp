// The in-game trades' records (trade.md): a synthetic record, truncated and corrupt ones, and with the player's ROM the
// four trades.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "formats/trade.h"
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
	playersRom();
	return test::finish("trade_test");
}
