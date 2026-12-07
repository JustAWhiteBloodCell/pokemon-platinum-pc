#include "sim/new_game.h"

#include <algorithm>
#include <string>

#include "formats/save.h"
#include "formats/text.h"

namespace pt::sim::new_game {

namespace {

using rom::Error;
using rom::Result;

// ARM9 addresses of the tables the fresh state copies (new-game.md, From the ROM).
constexpr std::uint32_t kStartRecord = 0x020EA12C, kMarkerTable = 0x020EC538;
// Box names: bank 18, entries 6-23.
constexpr std::uint16_t kBoxNameBank = 18, kFirstBoxName = 6;
constexpr std::size_t kBoxes = 18, kBoxSlots = 30, kBoxNameBytes = 0x28;
constexpr std::size_t kBoxNamesAt = 0x11EE4, kWallpapersAt = 0x121B4, kBlock1Size = 0x121C8;
constexpr std::uint32_t kBlock0Size = 0xCF18;

void put16(std::vector<std::uint8_t> &b, std::size_t at, std::uint16_t v) {
	b[at] = static_cast<std::uint8_t>(v);
	b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

void put32(std::vector<std::uint8_t> &b, std::size_t at, std::uint32_t v) {
	put16(b, at, static_cast<std::uint16_t>(v));
	put16(b, at + 2, static_cast<std::uint16_t>(v >> 16));
}

void fill(std::vector<std::uint8_t> &b, std::size_t from, std::size_t to, std::uint8_t v) {
	std::fill(b.begin() + static_cast<std::ptrdiff_t>(from), b.begin() + static_cast<std::ptrdiff_t>(to), v);
}

template <std::size_t N>
void put(std::vector<std::uint8_t> &b, std::size_t at, const std::array<std::uint8_t, N> &bytes) {
	std::copy(bytes.begin(), bytes.end(), b.begin() + static_cast<std::ptrdiff_t>(at));
}

bool leap(unsigned year) {
	return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

// Section `s`'s start in block 0.
std::size_t at(std::size_t s, std::size_t offset) {
	return sectionOffset[s] + offset;
}

}  // namespace

const std::array<std::uint32_t, sectionCount> sectionOffset{
	0x0000, 0x0064, 0x0098, 0x0630, 0x0DAC, 0x1160, 0x1280, 0x1328, 0x1654, 0x183C, 0x20C4, 0x2858, 0x3C60,
	0x461C, 0x4644, 0x4E80, 0x52E8, 0x5610, 0x5720, 0x5B88, 0x61B0, 0x6374, 0x64EC, 0x68E0, 0x7F10, 0x7F24,
	0x8080, 0x8180, 0x8D50, 0x9BF8, 0xA4C0, 0xB4C0, 0xC7F0, 0xCE80, 0xCEB0, 0xCEC0, 0xCF08};
const std::array<std::uint32_t, sectionCount> sectionSize{
	0x5C, 0x2C, 0x590, 0x774, 0x3AC, 0x118, 0xA0, 0x324, 0x1E0, 0x880, 0x78C, 0x1400, 0x9B4,
	0x20, 0x834, 0x460, 0x320, 0x108, 0x460, 0x620, 0x1BC, 0x170, 0x3EC, 0x1628, 0x0E, 0x154,
	0xF8, 0xBC8, 0xEA0, 0x8C0, 0xFF8, 0x1328, 0x688, 0x28, 0x08, 0x40, 0x08};

Result<RomTables> readRomTables(const fs::Tree &tree) {
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	const auto code = [&](std::uint32_t address, std::size_t length) -> Result<rom::Bytes> {
		if (address < arm9.ramAddress || std::size_t{address - arm9.ramAddress} + length > arm9.size ||
			std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
			return std::unexpected(Error{"the new game's tables: an address outside the ARM9 code"});
		}
		return image.bytes().subspan(arm9.romOffset + (address - arm9.ramAddress), length);
	};
	RomTables out;
	auto start = code(kStartRecord, out.start.size());
	auto markers = code(kMarkerTable, out.markers.size());
	if (!start || !markers) {
		return std::unexpected(!start ? start.error() : markers.error());
	}
	std::copy(start->begin(), start->end(), out.start.begin());
	std::copy(markers->begin(), markers->end(), out.markers.begin());
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto bankFile = tree.member("msgdata/pl_msg.narc", kBoxNameBank);
	auto bank = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size())
							   : std::unexpected(Error{!font ? font.error().message : bankFile.error().message});
	if (!bank || bank->size() < kFirstBoxName + kBoxes) {
		return std::unexpected(Error{"bank 18: " + (bank ? std::string("fewer than 24 entries") : bank.error().message)});
	}
	for (std::size_t i = 0; i < kBoxes; ++i) {
		for (const formats::Token &t : (*bank)[kFirstBoxName + i].tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				out.boxNames[i].push_back(t.code);
			}
		}
		if (out.boxNames[i].size() * 2 + 2 > kBoxNameBytes) {
			return std::unexpected(Error{"bank 18: a box name longer than its 0x28 bytes"});
		}
	}
	return out;
}

std::uint32_t daysSince2000(const Clock &clock) {
	static constexpr std::array<unsigned, 12> monthDays{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	std::uint32_t days = 0;
	for (unsigned y = 2000; y < clock.year; ++y) {
		days += leap(y) ? 366u : 365u;
	}
	for (unsigned m = 1; m < clock.month && m <= 12; ++m) {
		days += monthDays[m - 1] + (m == 2 && leap(clock.year) ? 1u : 0u);
	}
	return days + clock.day - 1u;
}

std::uint64_t secondsSince2000(const Clock &clock) {
	return std::uint64_t{daysSince2000(clock)} * 86400 + std::uint64_t{clock.hour} * 3600 + clock.minute * 60u + clock.second;
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> seededRanges() {
	return {{0x3CF4, 4}, {0x61B4, 0x1B8}, {0x7F24, 8}, {0x9BFC, 12}, {0x9C34, 4}};
}

Blocks freshBlocks(const RomTables &tables, const Clock &clock) {
	Blocks out{std::vector<std::uint8_t>(kBlock0Size), std::vector<std::uint8_t>(kBlock1Size)};
	auto &b = out.block0;
	const auto blankParty = formats::writePartyMember(formats::PartyMember{});
	const auto blankBox = formats::writeBoxMember(formats::PartyMember{});
	// 0: the clock when the new game started.
	const std::uint32_t days = daysSince2000(clock);
	const std::uint64_t seconds = secondsSince2000(clock);
	put32(b, at(0, 0x10), 1);
	put32(b, at(0, 0x14), static_cast<std::uint32_t>(clock.year - 2000));
	put32(b, at(0, 0x18), clock.month);
	put32(b, at(0, 0x1C), clock.day);
	put32(b, at(0, 0x20), (6 + days) % 7);  // 2000-01-01 was a Saturday; 0 is Sunday
	put32(b, at(0, 0x24), clock.hour);
	put32(b, at(0, 0x28), clock.minute);
	put32(b, at(0, 0x2C), clock.second);
	put32(b, at(0, 0x30), days);
	put32(b, at(0, 0x34), static_cast<std::uint32_t>(seconds));
	put32(b, at(0, 0x38), static_cast<std::uint32_t>(seconds >> 32));
	// 1: options, money, and two profile bytes.
	put16(b, at(1, 0x00), 1);
	put32(b, at(1, 0x18), 3000);
	b[at(1, 0x1D)] = 2;
	b[at(1, 0x20)] = 12;
	// 2: the party's six slots, empty.
	put32(b, at(2, 0), 6);
	for (std::size_t i = 0; i < 6; ++i) {
		put(b, at(2, 8 + i * blankParty.size()), blankParty);
	}
	// 4: flag 0x960.
	b[at(4, 0x240 + 0x960 / 8)] |= 1;
	// 5.
	b[at(5, 0x01)] = 1;
	b[at(5, 0x03)] = 1;
	b[at(5, 0xA8)] = 1;
	put(b, at(5, 0xA9), tables.markers);
	// 6: the start location, and the respawn.
	put(b, at(6, 0), tables.start);
	put16(b, at(6, 0x68), 1);
	// 7: the Pokédex.
	put32(b, at(7, 0), 0xBEEFCAFE);
	b[at(7, 0x43)] = 0xFF;
	b[at(7, 0x83)] = 0xFF;
	fill(b, at(7, 0x108), at(7, 0x128), 0xFF);
	fill(b, at(7, 0x31C), at(7, 0x322), 0xFF);
	// 8: two empty box slots.
	put(b, at(8, 0), blankBox);
	put(b, at(8, 0xEC), blankBox);
	// 9: sixteen records of 0x88.
	for (std::size_t i = 0; i < 16; ++i) {
		put16(b, at(9, i * 0x88), 0xFFFF);
	}
	// 10.
	fill(b, at(10, 0x724), at(10, 0x72C), 0xFF);
	fill(b, at(10, 0x734), at(10, 0x740), 0xFF);
	put32(b, at(10, 0x754), 4);
	b[at(10, 0x758)] = 1;
	b[at(10, 0x759)] = 5;
	fill(b, at(10, 0x75A), at(10, 0x784), 0xFF);
	// 12.
	b[at(12, 0x9B0)] = 1;
	// 14: twelve records of 0x74, then four of 0x98, then 18 bytes of 0x12.
	for (std::size_t i = 0; i < 12; ++i) {
		put16(b, at(14, i * 0x74), 0x1234);
	}
	for (std::size_t i = 0; i < 4; ++i) {
		put16(b, at(14, 0x594 + i * 0x98), 0x1234);
	}
	fill(b, at(14, 0x81C), at(14, 0x82E), 0x12);
	// 15: twenty records of 0x38.
	for (std::size_t i = 0; i < 20; ++i) {
		const std::size_t r = at(15, i * 0x38);
		b[r + 5] = 2;
		b[r + 6] = 0x0C;
		fill(b, r + 0x07, r + 0x1E, 0xFF);
		fill(b, r + 0x20, r + 0x22, 0xFF);
		fill(b, r + 0x24, r + 0x2A, 0xFF);
		fill(b, r + 0x2C, r + 0x32, 0xFF);
		fill(b, r + 0x34, r + 0x38, 0xFF);
	}
	// 16: a hundred records of 8.
	for (std::size_t i = 0; i < 100; ++i) {
		b[at(16, i * 8)] = 0x1E;
	}
	// 17: six records of 0x2C.
	for (std::size_t i = 0; i < 6; ++i) {
		put16(b, at(17, i * 0x2C), 0xFFFF);
		put16(b, at(17, i * 0x2C + 0x10), 0xFFFF);
	}
	// 19.
	for (std::size_t i = 0; i < 8; ++i) {
		b[at(19, i * 4)] = 0x8C;
	}
	// 23: a byte, and four records of 8.
	b[at(23, 0x957)] = 1;
	static constexpr std::array<std::array<std::uint16_t, 3>, 4> records{{{0x459, 1, 0}, {0x473, 2, 0}, {0x57B, 1, 4}, {0x453, 0, 0}}};
	for (std::size_t i = 0; i < records.size(); ++i) {
		const std::size_t r = at(23, 0xAC0 + i * 8);
		put16(b, r, records[i][0]);
		put16(b, r + 2, 0xFFFF);
		put16(b, r + 4, records[i][1]);
		put16(b, r + 6, records[i][2]);
	}
	// 25.
	fill(b, at(25, 0x0C), at(25, 0x10), 0xFF);
	b[at(25, 0x10)] = 0x15;
	// 28: 156 records of 0x18.
	for (std::size_t i = 0; i < 156; ++i) {
		fill(b, at(28, i * 0x18 + 8), at(28, i * 0x18 + 0x18), 0xFF);
	}
	// 29: a word, a mark, and 32 records of 0x38 from +0x1C0.
	b[at(29, 0)] = 0x40;
	put32(b, at(29, 0x24), 0x4144414A);
	for (std::size_t i = 0; i < 32; ++i) {
		const std::size_t r = at(29, 0x1C0 + i * 0x38);
		put16(b, r, 0xFFFF);
		put16(b, r + 0x10, 0xFFFF);
		b[r + 0x2E] = 2;
	}
	// 32: six more empty party slots.
	for (std::size_t i = 0; i < 6; ++i) {
		put(b, at(32, i * blankParty.size()), blankParty);
	}
	b[at(34, 0)] = 2;
	b[at(35, 0x34)] = 1;
	fill(b, at(36, 0), at(36, 4), 0xFF);
	// The sections that keep a checksum after their data: CRC-16 of the data and the four bytes after it.
	for (const std::size_t s : {27u, 28u, 30u, 31u, 33u, 34u, 35u}) {
		const std::size_t from = sectionOffset[s], length = sectionSize[s] + 4;
		put16(b, from + length, formats::saveCrc16(rom::Bytes(b).subspan(from, length)));
	}
	// Block 1: the current box, 18 boxes of empty slots, their names and wallpapers.
	auto &boxes = out.block1;
	for (std::size_t i = 0; i < kBoxes * kBoxSlots; ++i) {
		put(boxes, 4 + i * blankBox.size(), blankBox);
	}
	for (std::size_t i = 0; i < kBoxes; ++i) {
		const std::size_t name = kBoxNamesAt + i * kBoxNameBytes;
		for (std::size_t c = 0; c < tables.boxNames[i].size(); ++c) {
			put16(boxes, name + c * 2, tables.boxNames[i][c]);
		}
		put16(boxes, name + tables.boxNames[i].size() * 2, 0xFFFF);
		boxes[kWallpapersAt + i] = static_cast<std::uint8_t>(i % 16);
	}
	return out;
}

rom::Result<std::vector<std::uint8_t>> newGameFile(const RomTables &tables, const Clock &clock, const Player &player) {
	if (player.name.empty() || player.name.size() > 7) {
		return std::unexpected(Error{"a new game's name takes 1 to 7 characters"});
	}
	const Blocks blocks = freshBlocks(tables, clock);
	std::vector<std::uint8_t> chip(2 * formats::saveHalfSize, 0xFF);
	for (std::size_t id = 0; id < 2; ++id) {
		const auto &data = id == 0 ? blocks.block0 : blocks.block1;
		// Block 1 ends in eight zero bytes before its footer, as in the game's saves.
		const std::size_t from = formats::saveBlockOffset[id];
		const std::size_t footer = from + formats::saveBlockSize[id] - formats::saveFooterSize;
		std::copy(data.begin(), data.end(), chip.begin() + static_cast<std::ptrdiff_t>(from));
		put32(chip, footer, 0);
		put32(chip, footer + 4, 1);
		put32(chip, footer + 8, static_cast<std::uint32_t>(formats::saveBlockSize[id]));
		put32(chip, footer + 12, formats::saveFooterMagic);
		put16(chip, footer + 16, static_cast<std::uint16_t>(id));
		std::fill(chip.begin() + static_cast<std::ptrdiff_t>(from + data.size()), chip.begin() + static_cast<std::ptrdiff_t>(footer), 0);
		put16(chip, footer + 18, formats::saveCrc16(rom::Bytes(chip).subspan(from, footer - from)));
	}
	auto save = formats::readSave(chip);
	if (!save) {
		return std::unexpected(save.error());
	}
	save->name.fill(0xFFFF);
	std::copy(player.name.begin(), player.name.end(), save->name.begin());
	save->gender = player.girl ? 1 : 0;
	save->zone = startZone;
	save->x = startX;
	save->y = startY;
	return formats::writeSave(chip, *save);
}

}  // namespace pt::sim::new_game
