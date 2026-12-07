#include "sim/new_game.h"

#include <algorithm>
#include <format>
#include <string>

#include "formats/save.h"
#include "formats/text.h"
#include "sim/rng.h"

namespace pt::sim::new_game {
namespace {

using rom::Error;
using rom::Result;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{"new game: " + std::move(message)}); }

class Writer {
public:
	explicit Writer(std::vector<std::uint8_t> &bytes) : bytes_(&bytes) {}
	void u8(std::size_t at, std::uint8_t v) { (*bytes_)[at] = v; }
	void u16(std::size_t at, std::uint32_t v) {
		u8(at, static_cast<std::uint8_t>(v));
		u8(at + 1, static_cast<std::uint8_t>(v >> 8));
	}
	void u32(std::size_t at, std::uint32_t v) {
		u16(at, v & 0xFFFF);
		u16(at + 2, v >> 16);
	}
	void u64(std::size_t at, std::uint64_t v) {
		u32(at, static_cast<std::uint32_t>(v));
		u32(at + 4, static_cast<std::uint32_t>(v >> 32));
	}
	template <class R> void bytes(std::size_t at, const R &range) {
		std::ranges::copy(range, bytes_->begin() + static_cast<std::ptrdiff_t>(at));
	}
	void fill(std::size_t at, std::size_t n, std::uint8_t v) {
		std::fill_n(bytes_->begin() + static_cast<std::ptrdiff_t>(at), n, v);
	}
	void name(std::size_t at, const std::array<std::uint16_t, 8> &codes) {
		for (std::size_t i = 0; i < codes.size(); ++i) {
			u16(at + 2 * i, codes[i]);
		}
	}

private:
	std::vector<std::uint8_t> *bytes_;
};

std::uint16_t le16(rom::Bytes b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }
std::uint32_t le32(rom::Bytes b, std::size_t at) {
	return le16(b, at) | static_cast<std::uint32_t>(le16(b, at + 2)) << 16;
}

// The stream that encrypts a save record: each u16 is XORed with the LCG's next draw.
void encrypt(Writer &w, std::size_t at, std::size_t words, std::uint32_t seed) {
	Lcg lcg{seed};
	for (std::size_t i = 0; i < words; ++i) {
		w.u16(at + 2 * i, lcg.next());
	}
}

// An empty slot: all zero with personality 0 and checksum 0, encrypted (saves.md, Empty slots).
void blankBox(Writer &w, std::size_t at) { encrypt(w, at + 8, 0x40, 0); }
void blankParty(Writer &w, std::size_t at) {
	blankBox(w, at);
	encrypt(w, at + formats::boxEntrySize, 0x32, 0);
}

// CRC-32 as zlib computes it.
std::uint32_t crc32(rom::Bytes data) {
	std::uint32_t c = 0xFFFFFFFFu;
	for (const std::uint8_t b : data) {
		c ^= b;
		for (int k = 0; k < 8; ++k) {
			c = (c & 1u) != 0 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
		}
	}
	return ~c;
}

constexpr std::array<std::size_t, 38> sectionAt{
	0x0,    0x64,   0x98,   0x630,  0xDAC,  0x1160, 0x1280, 0x1328, 0x1654, 0x183C, 0x20C4, 0x2858, 0x3C60,
	0x461C, 0x4644, 0x4E80, 0x52E8, 0x5610, 0x5720, 0x5B88, 0x61B0, 0x6374, 0x64EC, 0x68E0, 0x7F10, 0x7F24,
	0x8080, 0x8180, 0x8D50, 0x9BF8, 0xA4C0, 0xB4C0, 0xC7F0, 0xCE80, 0xCEB0, 0xCEC0, 0xCF08, block0DataSize};
constexpr std::array<std::size_t, 7> checkedSections{27, 28, 30, 31, 33, 34, 35};

Result<rom::Bytes> arm9(const rom::Image &image, std::uint32_t address, std::size_t size) {
	const auto &h = image.header().arm9;
	if (std::size_t{h.romOffset} + h.size > image.bytes().size() || address < h.ramAddress ||
	    !rom::fits(image.bytes().subspan(h.romOffset, h.size), address - h.ramAddress, size)) {
		return fail(std::format("the ARM9 table at {:#x} lies outside the code", address));
	}
	return image.bytes().subspan(h.romOffset + (address - h.ramAddress), size);
}

// `size` bytes at `address` of an overlay loaded at its own address.
Result<rom::Bytes> overlayAt(const rom::Image &image, std::uint32_t id, std::uint32_t address, std::size_t size) {
	const auto &all = image.overlays();
	const auto ov = std::ranges::find(all, id, &rom::Overlay::id);
	if (ov == all.end() || ov->compressed) {
		return fail(std::format("overlay {} is missing or compressed", id));
	}
	auto code = image.file(ov->fileId);
	if (!code) {
		return std::unexpected(code.error());
	}
	if (address < ov->ramAddress || !rom::fits(*code, address - ov->ramAddress, size)) {
		return fail(std::format("{:#x} lies outside overlay {}", address, id));
	}
	return code->subspan(address - ov->ramAddress, size);
}

// A word of the game's text banks: the sum of the listed banks' sizes before `bank`, plus `index` (new-game.md).
Result<std::uint16_t> bankWord(const rom::Image &image, std::uint16_t bank, std::uint16_t index) {
	constexpr std::size_t banks = 11;
	auto ids = arm9(image, 0x020E550C, 2 * banks);
	auto sizes = arm9(image, 0x020E5522, 2 * banks);
	if (!ids || !sizes) {
		return std::unexpected((ids ? sizes : ids).error());
	}
	std::uint32_t before = 0;
	for (std::size_t i = 0; i < banks; ++i) {
		if (le16(*ids, 2 * i) == bank) {
			return static_cast<std::uint16_t>(before + index);
		}
		before += le16(*sizes, 2 * i);
	}
	return std::uint16_t{0xFFFF};
}

Result<std::vector<std::uint16_t>> boxName(const std::vector<formats::Message> &bank, std::size_t entry) {
	if (entry >= bank.size()) {
		return fail(std::format("message bank 18 has no entry {}", entry));
	}
	std::vector<std::uint16_t> codes;
	for (const formats::Token &t : bank[entry].tokens) {
		if (t.kind != formats::Token::Kind::Character) {
			return fail(std::format("box name {} holds more than characters", entry));
		}
		codes.push_back(t.code);
	}
	if (codes.size() > 19) {
		return fail(std::format("box name {} is longer than 19 characters", entry));
	}
	return codes;
}

Result<void> readBerries(const fs::Tree &tree, RomTables &t) {
	// The game reads 128 pairs from overlay 57's table, which holds 120: the last 8 come from overlay 73, which the
	// introduction left loaded at the same address (new-game.md, Berry patches).
	constexpr std::uint32_t tableAddress = 0x021D0FA0;
	constexpr std::size_t inTable = 120;
	auto table = overlayAt(tree.image(), 57, tableAddress, 4 * inTable);
	auto past = overlayAt(tree.image(), 73, tableAddress + 4 * inTable, 4 * (berryPatchCount - inTable));
	if (!table || !past) {
		return std::unexpected((table ? past : table).error());
	}
	for (std::size_t i = 0; i < berryPatchCount; ++i) {
		const rom::Bytes pair = i < inTable ? table->subspan(4 * i, 4) : past->subspan(4 * (i - inTable), 4);
		t.berryPairs[i] = {le16(pair, 0), le16(pair, 2)};
	}
	auto nuts = tree.archive("itemtool/itemdata/nuts_data.narc");
	if (!nuts) {
		return std::unexpected(nuts.error());
	}
	for (std::size_t i = 0; i < nuts->size(); ++i) {
		auto data = nuts->member(i);
		if (!data || data->size() < 5) {
			return fail(std::format("berry {} has no growth time in nuts_data.narc", i + 1));
		}
		t.berryHours.push_back((*data)[4]);
	}
	return {};
}

Result<void> readBoxNames(const fs::Tree &tree, RomTables &t) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!fonts || !banks) {
		return std::unexpected((fonts ? banks : fonts).error());
	}
	auto fontData = fonts->member(0);
	auto font = fontData ? formats::readFont(*fontData) : std::unexpected(fontData.error());
	auto bankData = banks->member(18);
	auto bank = bankData && font ? formats::readBank(*bankData, font->glyphs.size())
	                             : std::unexpected(Error{"message bank 18 or the font does not read"});
	if (!bank) {
		return std::unexpected(bank.error());
	}
	for (std::size_t box = 0; box < t.boxNames.size(); ++box) {
		auto name = boxName(*bank, 6 + box);
		if (!name) {
			return std::unexpected(name.error());
		}
		t.boxNames[box] = std::move(*name);
	}
	return {};
}

std::vector<std::uint8_t> block1(const RomTables &t) {
	std::vector<std::uint8_t> b(block1DataSize, 0);
	Writer w(b);
	for (std::size_t slot = 0; slot < formats::boxCount * formats::boxSlots; ++slot) {
		const std::size_t box = slot / formats::boxSlots;
		blankBox(w, formats::boxesAt + box * formats::boxStride + (slot % formats::boxSlots) * formats::boxEntrySize);
	}
	constexpr std::size_t namesAt = 0x11EE4, nameSize = 0x28;
	for (std::size_t box = 0; box < formats::boxCount; ++box) {
		const std::vector<std::uint16_t> &name = t.boxNames[box];
		for (std::size_t i = 0; i < name.size(); ++i) {
			w.u16(namesAt + box * nameSize + 2 * i, name[i]);
		}
		w.u16(namesAt + box * nameSize + 2 * name.size(), 0xFFFF);
		w.u8(0x121B4 + box, static_cast<std::uint8_t>(box % 16));  // wallpaper
	}
	return b;
}

}  // namespace

Result<RomTables> readRomTables(const fs::Tree &tree) {
	RomTables t;
	const rom::Image &image = tree.image();
	auto lookTable = arm9(image, 0x020ED770, 8 * 16);
	auto lookRecords = arm9(image, 0x020ED7F0, 16 * 12);
	auto markers = arm9(image, 0x020EC538, 12);
	auto start = arm9(image, 0x020EA12C, 20);
	auto section23 = arm9(image, 0x020E54A2, 4 * 10);
	for (const auto *r : {&lookTable, &lookRecords, &markers, &start, &section23}) {
		if (!*r) {
			return std::unexpected(r->error());
		}
	}
	for (std::size_t row = 0; row < t.lookRecords.size(); ++row) {
		const std::uint32_t record = le32(*lookTable, 16 * row);
		if (record >= 8) {
			return fail(std::format("the look table's row {} names record {}, past the boy's 8", row, record));
		}
		t.lookRecords[row] = static_cast<std::uint8_t>(record);
	}
	for (std::size_t i = 0; i < t.looks.size(); ++i) {
		t.looks[i] = static_cast<std::uint8_t>(le32(*lookRecords, 12 * i));
	}
	std::ranges::copy(*markers, t.markers.begin());
	std::ranges::copy(*start, t.start.begin());
	for (std::size_t k = 0; k < t.section23.size(); ++k) {
		const rom::Bytes r = section23->subspan(10 * k, 10);
		const auto word = [&](std::size_t at) -> Result<std::uint16_t> {
			const auto bank = static_cast<std::int16_t>(le16(r, at));
			return bank < 0 ? std::uint16_t{0xFFFF} : bankWord(image, le16(r, at), le16(r, at + 2));
		};
		auto first = word(2);
		auto second = word(6);
		if (!first || !second) {
			return std::unexpected((first ? second : first).error());
		}
		t.section23[k] = {r[0], r[1], *first, *second};
	}
	auto word = bankWord(image, 0x1B9, 0x63);
	if (!word) {
		return std::unexpected(word.error());
	}
	t.section10Word = *word;
	if (auto berries = readBerries(tree, t); !berries) {
		return std::unexpected(berries.error());
	}
	if (auto names = readBoxNames(tree, t); !names) {
		return std::unexpected(names.error());
	}
	return t;
}

std::uint32_t reseed(const Clock &c, std::uint32_t frames) {
	const std::uint32_t top = static_cast<std::uint32_t>(c.month) * c.day + c.minute + c.second;
	return frames + (top << 24) + (static_cast<std::uint32_t>(c.hour) << 16) + c.year;
}

std::optional<std::uint32_t> dayCount(const Clock &c) {
	constexpr std::array<std::uint32_t, 13> before{0, 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	if (c.year >= 100 || c.month < 1 || c.month > 12 || c.day < 1 || c.day > 31 || c.weekday >= 7) {
		return std::nullopt;
	}
	std::uint32_t days = c.year * 365u + (c.year + 3u) / 4u + before[c.month] + c.day - 1u;
	if (c.month >= 3 && c.year % 4 == 0) {
		++days;
	}
	return days;
}

Result<Blocks> newGameBlocks(const RomTables &t, const NewGame &g) {
	if (g.gender > 1) {
		return fail(std::format("gender {} is neither the boy (0) nor the girl (1)", g.gender));
	}
	const auto days = dayCount(g.afterIntro);
	if (!dayCount(g.start) || !days || g.afterIntro.hour > 23 || g.afterIntro.minute > 59 || g.afterIntro.second > 59) {
		return fail("the clock holds a date or time the game refuses");
	}
	Blocks out{std::vector<std::uint8_t>(block0DataSize, 0), block1(t)};
	Writer w(out.block0);

	// Section 0: the console's settings and the clock when play begins.
	const Clock &c = g.afterIntro;
	w.u64(0x00, g.firmware.rtcOffset);
	w.bytes(0x08, g.firmware.mac);
	w.u8(0x0E, g.firmware.birthMonth);
	w.u8(0x0F, g.firmware.birthDay);
	w.u32(0x10, 1);
	for (std::size_t i = 0; const std::uint8_t v : {c.year, c.month, c.day, c.weekday, c.hour, c.minute, c.second}) {
		w.u32(0x14 + 4 * i++, v);
	}
	w.u32(0x30, *days);
	w.u64(0x34, std::uint64_t{*days} * 86400u + c.hour * 3600u + c.minute * 60u + c.second);

	// The draws after the introduction: section 17's seed, then the trainer id.
	Twister after(reseed(g.afterIntro, g.afterIntroFrames));
	const std::uint32_t daily = after.next();
	const std::uint32_t trainerId = after.next();
	const std::uint32_t dailyNext = daily * 0x6C078965u + 1u;

	// Section 1: the player.
	w.u16(0x64, 1);  // options
	w.name(0x68, g.name);
	w.u32(0x78, trainerId);
	w.u32(0x7C, 3000);  // money
	w.u8(0x80, g.gender);
	w.u8(0x81, 2);
	w.u8(0x83, t.looks[g.gender * 8u + t.lookRecords[trainerId & 7u]]);
	w.u8(0x84, 12);

	// Section 2: an empty party of six slots.
	w.u32(0x98, 6);
	for (std::size_t i = 0; i < 6; ++i) {
		blankParty(w, 0xA0 + formats::partyEntrySize * i);
	}
	w.u8(0x1118, 1);  // flag 0x960

	// Section 5.
	w.u8(0x1161, 1);
	w.u8(0x1163, 1);
	w.u8(0x1208, 1);
	w.bytes(0x1209, t.markers);

	// Section 6: the start location, and the respawn id.
	w.bytes(0x1280, t.start);
	w.u16(0x12E8, 1);

	// Section 7: the Pokédex.
	w.u32(0x1328, 0xBEEFCAFE);
	w.fill(0x1430, 0x20, 0xFF);
	w.fill(0x1644, 6, 0xFF);
	w.u8(0x136B, 0xFF);
	w.u8(0x13AB, 0xFF);

	// Section 8: two empty box slots.
	blankBox(w, 0x1654);
	blankBox(w, 0x1740);

	for (std::size_t k = 0; k < 16; ++k) {
		w.u16(sectionAt[9] + 0x88 * k, 0xFFFF);
	}

	// Section 10: the berry patches, then the rival's name.
	for (std::size_t i = 0; i < berryPatchCount; ++i) {
		const auto [item, value] = t.berryPairs[i];
		const auto berry = static_cast<std::uint8_t>(item - 0x94);  // item number to berry number
		const std::size_t p = sectionAt[10] + 14 * i;
		w.u8(p, berry);
		w.u8(p + 1, 5);
		w.u16(p + 2, berry >= 1 && berry <= t.berryHours.size() ? 4u * 60u * t.berryHours[berry - 1u] : 0u);
		w.u16(p + 8, value);
		w.u8(p + 10, 100);
		w.u8(p + 11, 3);
	}
	w.name(0x27E8, g.rivalName);
	w.fill(0x27F8, 12, 0xFF);
	w.u16(0x2818, 4);
	w.u16(0x281C, t.section10Word);
	w.fill(0x281E, 0x2A, 0xFF);

	// Section 12.
	const Clock &s = g.start;
	const std::uint32_t packed = ((((s.year * 32u + s.month) * 32u + s.day) * 32u + s.hour) * 32u + s.minute) * 32u;
	w.u32(0x3CF4, g.section12Frames + s.second + packed);
	w.u8(0x4610, 1);

	for (std::size_t k = 0; k < 12; ++k) {
		w.u16(sectionAt[14] + 0x74 * k, 0x1234);
	}
	for (std::size_t k = 0; k < 4; ++k) {
		w.u16(0x4BD8 + 0x98 * k, 0x1234);
	}
	w.fill(sectionAt[14] + 0x81C, 18, 0x12);

	for (std::size_t k = 0; k < 20; ++k) {
		const std::size_t r = sectionAt[15] + 0x38 * k;
		w.u8(r + 5, 2);
		w.u8(r + 6, 0x0C);
		w.fill(r + 0x07, 23, 0xFF);
		for (const std::size_t part : {0x20u, 0x28u, 0x30u}) {
			w.u16(r + part, 0xFFFF);
			w.u32(r + part + 4, 0xFFFFFFFF);
		}
	}
	for (std::size_t k = 0; k < 100; ++k) {
		w.u8(sectionAt[16] + 8 * k, 0x1E);
	}
	for (std::size_t k = 0; k < 6; ++k) {
		w.u16(sectionAt[17] + 0x2C * k, 0xFFFF);
		w.u16(sectionAt[17] + 0x2C * k + 0x10, 0xFFFF);
	}
	w.u32(0x5660, daily);
	w.u32(0x5664, dailyNext);
	for (std::size_t k = 0; k < 8; ++k) {
		w.u32(sectionAt[19] + 4 * k, 0x8C);
	}

	// Section 20: an empty record encrypted under its key; the low half is the sum of its zero bytes.
	const std::uint32_t key = std::uint32_t{g.section20Key} << 16;
	w.u32(0x6368, key);
	encrypt(w, 0x61B4, 0xDA, key);

	w.u8(0x7237, 1);
	w.u32(0x7238, dailyNext * 0x5D588B65u + 1u);
	for (std::size_t k = 0; k < t.section23.size(); ++k) {
		for (std::size_t i = 0; i < 4; ++i) {
			w.u16(0x739C + 8 * k + 2 * i, t.section23[k][i]);
		}
	}

	// Section 25: the draws after NEW GAME's reseed.
	Twister start(reseed(g.start, g.startFrames));
	w.u32(0x7F24, start.next());
	w.u32(0x7F28, start.next());
	w.u16(0x7F30, 0xFFFF);
	w.u16(0x7F32, 0xFFFF);
	w.u32(0x7F34, 0x15);

	for (std::size_t k = 0; k < 156; ++k) {
		w.fill(sectionAt[28] + 0x18 * k + 8, 16, 0xFF);
	}

	// Section 29: Wi-Fi records, and the Wi-Fi library's user data with its CRC-32.
	const std::size_t wifi = sectionAt[29];
	for (std::size_t k = 0; k < 32; ++k) {
		w.u16(wifi + 0x1C0 + 0x38 * k, 0xFFFF);
		w.u16(wifi + 0x1D0 + 0x38 * k, 0xFFFF);
		w.u8(wifi + 0x1EE + 0x38 * k, 2);
	}
	w.u32(wifi, 0x40);
	w.bytes(wifi + 4, g.onlineId);
	w.u32(wifi + 0x24, 0x4144414A);
	w.u32(wifi + 0x3C, crc32(rom::Bytes(out.block0).subspan(wifi, 0x3C)));

	for (std::size_t k = 0; k < 6; ++k) {
		blankParty(w, sectionAt[32] + formats::partyEntrySize * k);
	}
	w.u8(sectionAt[34], 2);
	w.u8(sectionAt[35] + 0x34, 1);
	w.u32(sectionAt[36], 0xFFFFFFFF);

	for (const std::size_t id : checkedSections) {
		const std::size_t slot = sectionAt[id + 1] - sectionAt[id];
		w.u16(sectionAt[id] + slot - 4, formats::saveCrc16(rom::Bytes(out.block0).subspan(sectionAt[id], slot - 4)));
	}
	return out;
}

std::vector<std::uint8_t> firstSaveChip(const Blocks &blocks) {
	std::vector<std::uint8_t> chip(formats::saveChipSize, 0xFF);
	const std::array<const std::vector<std::uint8_t> *, 2> data{&blocks.block0, &blocks.block1};
	for (std::size_t id = 0; id < 2; ++id) {
		const std::size_t at = formats::saveHalfSize + formats::saveBlockOffset[id];
		const std::size_t footer = at + formats::saveBlockSize[id] - formats::saveFooterSize;
		std::ranges::copy(*data[id], chip.begin() + static_cast<std::ptrdiff_t>(at));
		std::vector<std::uint8_t> bytes(formats::saveFooterSize, 0);
		Writer f(bytes);
		f.u32(0, 1);
		f.u32(4, 1);
		f.u32(8, static_cast<std::uint32_t>(formats::saveBlockSize[id]));
		f.u32(12, formats::saveFooterMagic);
		f.u16(16, static_cast<std::uint16_t>(id));
		f.u16(18, formats::saveCrc16(rom::Bytes(chip).subspan(at, footer - at)));
		std::ranges::copy(bytes, chip.begin() + static_cast<std::ptrdiff_t>(footer));
	}
	return chip;
}

Result<std::vector<std::uint8_t>> newGameFile(const RomTables &tables, const Clock &clock, const Player &player) {
	if (player.name.size() > 7) {
		return fail(std::format("a name of {} characters is longer than 7", player.name.size()));
	}
	NewGame g;
	g.name.fill(0xFFFF);
	std::ranges::copy(player.name, g.name.begin());
	g.rivalName.fill(0xFFFF);
	g.gender = player.girl ? 1 : 0;
	g.start = clock;
	g.afterIntro = clock;
	auto blocks = newGameBlocks(tables, g);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	// The player's tile is written by the first save, not by the new game (new-game.md, A file to start from).
	const std::vector<std::uint8_t> chip = firstSaveChip(*blocks);
	auto save = formats::readSave(chip);
	if (!save) {
		return std::unexpected(save.error());
	}
	save->x = static_cast<std::uint16_t>(le32(tables.start, 8));
	save->y = static_cast<std::uint16_t>(le32(tables.start, 12));
	return formats::writeSave(chip, *save);
}

}  // namespace pt::sim::new_game
