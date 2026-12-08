#include "sim/new_game.h"

#include <algorithm>
#include <format>
#include <optional>
#include <span>
#include <string>

#include "formats/save.h"
#include "formats/text.h"
#include "sim/rng.h"

namespace pt::sim::new_game {
namespace {

using rom::Error;
using rom::Result;
using rom::codeAt;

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
		u16(at, v);  // u16 keeps the low half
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

// The tables a new game reads from the game's code (new-game.md, Code tables).
using rom::CodeTable;
constexpr CodeTable kLookTable{std::nullopt, 0xED770};
constexpr CodeTable kLookRecords{std::nullopt, 0xED7F0};
constexpr CodeTable kMarkers{std::nullopt, 0xEC538};
constexpr CodeTable kStartLocation{std::nullopt, 0xEA12C};
constexpr CodeTable kSection23Records{std::nullopt, 0xE54A2};
constexpr CodeTable kBankIds{std::nullopt, 0xE550C};
constexpr CodeTable kBankSizes{std::nullopt, 0xE5522};
constexpr CodeTable kBerryPairs{57, 0x220};
constexpr CodeTable kBerryPairsPast{73, 0x400};  // overlay 73's bytes where overlay 57's table would go on

constexpr std::size_t kLookColumns = 16, kLookRecordSize = 12, kSection23RecordSize = 10, kTextBanksListed = 11;
constexpr std::size_t kBerryPairsInTable = 120;
constexpr std::uint16_t kNoBankWord = 0xFFFF, kNameEnd = 0xFFFF;
constexpr std::uint16_t kSection10Bank = 0x1B9, kSection10Entry = 0x63;
constexpr std::uint16_t kBoxNameBank = 18, kFirstBoxName = 6;
constexpr std::size_t kBoxNameMost = 19;
constexpr std::uint32_t kCrc32Polynomial = 0xEDB88320u, kCrc32Start = 0xFFFFFFFFu;
constexpr unsigned kByteBits = 8;

// Where each section of block 0 starts (saves.md, Sections), and the sections that end in a CRC-16.
constexpr std::array<std::size_t, 38> kSectionAt{
	0x0,    0x64,   0x98,   0x630,  0xDAC,  0x1160, 0x1280, 0x1328, 0x1654, 0x183C, 0x20C4, 0x2858, 0x3C60,
	0x461C, 0x4644, 0x4E80, 0x52E8, 0x5610, 0x5720, 0x5B88, 0x61B0, 0x6374, 0x64EC, 0x68E0, 0x7F10, 0x7F24,
	0x8080, 0x8180, 0x8D50, 0x9BF8, 0xA4C0, 0xB4C0, 0xC7F0, 0xCE80, 0xCEB0, 0xCEC0, 0xCF08, kBlock0DataSize};
constexpr std::array<std::size_t, 7> kCheckedSections{27, 28, 30, 31, 33, 34, 35};
constexpr std::size_t kCrcBytes = 4;  // the CRC-16 and two bytes before it end the slot

// Block 0's values that a new game computes (new-game.md, Block 0).
constexpr std::size_t kRtcOffsetAt = 0x00, kMacAt = 0x08, kBirthMonthAt = 0x0E, kBirthDayAt = 0x0F, kClockAt = 0x14,
                      kDayCountAt = 0x30, kSecondCountAt = 0x34;
constexpr std::size_t kNameAt = 0x68, kTrainerIdAt = 0x78, kGenderAt = 0x80, kLookAt = 0x83, kPartyAt = 0xA0;
constexpr std::size_t kMarkersAt = 0x1209, kStartAt = 0x1280;
constexpr std::array<std::size_t, 2> kBoxSlotsAt{0x1654, 0x1740};
constexpr std::size_t kRivalNameAt = 0x27E8, kSection10WordAt = 0x281C, kStartStampAt = 0x3CF4;
constexpr std::size_t kDailySeedAt = 0x5660, kDailyNextAt = 0x5664, kSection20At = 0x61B4, kSection20KeyAt = 0x6368;
constexpr std::size_t kSection20Words = 0xDA, kLaterSeedAt = 0x7238, kSection23At = 0x739C, kNewGameDrawsAt = 0x7F24;
constexpr std::size_t kPartySlots = 6, kSpecialPartyAt = kSectionAt[32];
constexpr std::size_t kBerryPatchSize = 14;
constexpr std::uint8_t kBerryItemBase = 0x94;  // a berry's item number less its berry number
constexpr unsigned kMinutesPerHour = 60, kGrowthHoursScale = 4;
constexpr std::uint32_t kDailyMultiplier = 0x6C078965u, kLaterMultiplier = 0x5D588B65u;
constexpr unsigned kStampFieldBits = 5;
constexpr std::uint32_t kSecondsPerDay = 86400, kSecondsPerHour = 3600, kSecondsPerMinute = 60;

// The Wi-Fi library's user data at the start of section 29 (new-game.md, Block 0).
constexpr std::size_t kWifiSize = 0x40, kWifiIdAt = 4, kWifiMagicAt = 0x24, kWifiCrcAt = 0x3C;
constexpr std::uint32_t kWifiMagic = 0x4144414A;

// Block 1's box names and wallpapers (new-game.md, Block 1).
constexpr std::size_t kBoxNamesAt = 0x11EE4, kBoxNameSize = 0x28, kWallpapersAt = 0x121B4, kWallpapers = 16;

// A word the new game writes where it stands, `count` times every `stride` bytes from `at` (new-game.md, Block 0).
struct Words {
	std::size_t at, stride, count;
	std::uint8_t width;
	std::uint32_t value;
};
constexpr std::array<Words, 25> kWords{{
	{0x10, 0, 1, 4, 1},  // section 0 + 0x10: after the firmware's birthday
	{0x64, 0, 1, 2, 1},  // section 1: the options
	{0x7C, 0, 1, 4, 3000},  // section 1 + 0x18: money
	{0x81, 0, 1, 1, 2},  // section 1 + 0x1D: the region byte the trainer card copies
	{0x84, 0, 1, 1, 12},  // section 1 + 0x20
	{0x98, 0, 1, 4, kPartySlots},  // section 2: the party's capacity
	{0x1118, 0, 1, 1, 1},  // section 4 + 0x36C: flag 2400
	{0x1161, 0, 1, 1, 1},  // section 5 + 0x1
	{0x1163, 0, 1, 1, 1},  // section 5 + 0x3
	{0x1208, 0, 1, 1, 1},  // section 5 + 0xA8: before its twelve markers
	{0x12E8, 0, 1, 2, 1},  // section 6 + 0x68: the respawn id
	{0x1328, 0, 1, 4, 0xBEEFCAFE},  // section 7: the Pokédex's magic
	{0x2818, 0, 1, 2, 4},  // section 10 + 0x754: before the bank word
	{0x4610, 0, 1, 1, 1},  // section 12 + 0x9B0
	{0x4644, 0x74, 12, 2, 0x1234},  // section 14: 12 records of 0x74
	{0x4BD8, 0x98, 4, 2, 0x1234},  // section 14 + 0x594: 4 records of 0x98
	{0x5B88, 4, 8, 4, 0x8C},  // section 19: the badges' polish
	{0x7237, 0, 1, 1, 1},  // section 23 + 0x957: before the later seed
	{0x7F30, 0, 1, 2, 0xFFFF},  // section 25 + 0xC: after the new game's draws
	{0x7F32, 0, 1, 2, 0xFFFF},  // section 25 + 0xE
	{0x7F34, 0, 1, 4, 0x15},  // section 25 + 0x10
	{0x9BF8, 0, 1, 4, kWifiSize},  // section 29: the Wi-Fi user data's size
	{0xCEB0, 0, 1, 1, 2},  // section 34
	{0xCEF4, 0, 1, 1, 1},  // section 35 + 0x34
	{0xCF08, 0, 1, 4, 0xFFFFFFFF},  // section 36
}};

// `length` bytes of `byte` the new game writes, `count` times every `stride` bytes from `at` (new-game.md, Block 0).
struct Fill {
	std::size_t at, stride, count, length;
	std::uint8_t byte;
};
constexpr std::array<Fill, 19> kFills{{
	{0x136B, 0, 1, 1, 0xFF},  // section 7 + 0x43: the caught bits' last byte
	{0x13AB, 0, 1, 1, 0xFF},  // section 7 + 0x83: the seen bits' last byte
	{0x1430, 0, 1, 0x20, 0xFF},  // section 7 + 0x108
	{0x1644, 0, 1, 6, 0xFF},  // section 7 + 0x31C
	{0x183C, 0x88, 16, 2, 0xFF},  // section 9
	{0x27F8, 0, 1, 12, 0xFF},  // section 10 + 0x734: after the rival's name
	{0x281E, 0, 1, 0x2A, 0xFF},  // section 10 + 0x75A: after the bank word
	{0x4E60, 0, 1, 18, 0x12},  // section 14 + 0x81C
	{0x4E85, 0x38, 20, 1, 2},  // section 15 + 0x5: 20 records of 0x38
	{0x4E86, 0x38, 20, 1, 0x0C},  // section 15 + 0x6
	{0x4E87, 0x38, 20, 23, 0xFF},  // section 15 + 0x7
	{0x4EA0, 0x38, 20, 2, 0xFF},  // section 15 + 0x20
	{0x4EA4, 0x38, 20, 6, 0xFF},  // section 15 + 0x24
	{0x4EAC, 0x38, 20, 6, 0xFF},  // section 15 + 0x2C
	{0x4EB4, 0x38, 20, 4, 0xFF},  // section 15 + 0x34
	{0x52E8, 8, 100, 1, 0x1E},  // section 16
	{0x5610, 0x2C, 6, 2, 0xFF},  // section 17
	{0x5620, 0x2C, 6, 2, 0xFF},  // section 17 + 0x10
	{0x8D58, 0x18, 156, 16, 0xFF},  // section 28 + 0x8
}};
// Section 29's 32 Wi-Fi records after the user data.
constexpr std::size_t kWifiRecordsAt = kSectionAt[29] + 0x1C0, kWifiRecordSize = 0x38, kWifiRecords = 32;
constexpr std::array<Fill, 3> kWifiFills{{
	{kWifiRecordsAt, kWifiRecordSize, kWifiRecords, 2, 0xFF},
	{kWifiRecordsAt + 0x10, kWifiRecordSize, kWifiRecords, 2, 0xFF},
	{kWifiRecordsAt + 0x2E, kWifiRecordSize, kWifiRecords, 1, 2},
}};

// CRC-32 as zlib computes it.
std::uint32_t crc32(rom::Bytes data) {
	std::uint32_t c = kCrc32Start;
	for (const std::uint8_t b : data) {
		c ^= b;
		for (unsigned k = 0; k < kByteBits; ++k) {
			c = (c & 1u) != 0 ? (c >> 1) ^ kCrc32Polynomial : c >> 1;
		}
	}
	return ~c;
}

// A word of the game's text banks: the sum of the listed banks' sizes before `bank`, plus `index` (new-game.md).
Result<std::uint16_t> bankWord(const rom::Image &image, std::uint16_t bank, std::uint16_t index) {
	auto ids = codeAt(image, kBankIds, 2 * kTextBanksListed);
	auto sizes = codeAt(image, kBankSizes, 2 * kTextBanksListed);
	if (!ids || !sizes) {
		return std::unexpected((ids ? sizes : ids).error());
	}
	std::uint32_t before = 0;
	for (std::size_t i = 0; i < kTextBanksListed; ++i) {
		if (le16(*ids, 2 * i) == bank) {
			return static_cast<std::uint16_t>(before + index);
		}
		before += le16(*sizes, 2 * i);
	}
	return kNoBankWord;
}

Result<std::vector<std::uint16_t>> boxName(const std::vector<formats::Message> &bank, std::size_t entry) {
	if (entry >= bank.size()) {
		return fail(std::format("message bank {} has no entry {}", kBoxNameBank, entry));
	}
	std::vector<std::uint16_t> codes;
	for (const formats::Token &t : bank[entry].tokens) {
		if (t.kind != formats::Token::Kind::Character) {
			return fail(std::format("box name {} holds more than characters", entry));
		}
		codes.push_back(t.code);
	}
	if (codes.size() > kBoxNameMost) {
		return fail(std::format("box name {} is longer than {} characters", entry, kBoxNameMost));
	}
	return codes;
}

Result<void> readBerries(const fs::Tree &tree, RomTables &t) {
	// The game reads 128 pairs from overlay 57's table, which holds 120: the last 8 come from overlay 73, which the
	// introduction left loaded at the same address (new-game.md, Berry patches).
	auto table = codeAt(tree.image(), kBerryPairs, 4 * kBerryPairsInTable);
	auto past = codeAt(tree.image(), kBerryPairsPast, 4 * (kBerryPatchCount - kBerryPairsInTable));
	if (!table || !past) {
		return std::unexpected((table ? past : table).error());
	}
	for (std::size_t i = 0; i < kBerryPatchCount; ++i) {
		const rom::Bytes pair =
			i < kBerryPairsInTable ? table->subspan(4 * i, 4) : past->subspan(4 * (i - kBerryPairsInTable), 4);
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
	auto bankData = banks->member(kBoxNameBank);
	auto bank = bankData && font ? formats::readBank(*bankData, font->glyphs.size())
	                             : std::unexpected(Error{"the box names' message bank or the font does not read"});
	if (!bank) {
		return std::unexpected(bank.error());
	}
	for (std::size_t box = 0; box < t.boxNames.size(); ++box) {
		auto name = boxName(*bank, kFirstBoxName + box);
		if (!name) {
			return std::unexpected(name.error());
		}
		t.boxNames[box] = std::move(*name);
	}
	return {};
}

std::vector<std::uint8_t> block1(const RomTables &t) {
	std::vector<std::uint8_t> b(kBlock1DataSize, 0);
	Writer w(b);
	for (std::size_t slot = 0; slot < formats::boxCount * formats::boxSlots; ++slot) {
		const std::size_t box = slot / formats::boxSlots;
		blankBox(w, formats::boxesAt + box * formats::boxStride + (slot % formats::boxSlots) * formats::boxEntrySize);
	}
	for (std::size_t box = 0; box < formats::boxCount; ++box) {
		const std::vector<std::uint16_t> &name = t.boxNames[box];
		for (std::size_t i = 0; i < name.size(); ++i) {
			w.u16(kBoxNamesAt + box * kBoxNameSize + 2 * i, name[i]);
		}
		w.u16(kBoxNamesAt + box * kBoxNameSize + 2 * name.size(), kNameEnd);
		w.u8(kWallpapersAt + box, static_cast<std::uint8_t>(box % kWallpapers));
	}
	return b;
}

void writeWords(Writer &w, std::span<const Words> words) {
	for (const Words &v : words) {
		for (std::size_t k = 0; k < v.count; ++k) {
			const std::size_t at = v.at + v.stride * k;
			for (std::size_t i = 0; i < v.width; ++i) {
				w.u8(at + i, static_cast<std::uint8_t>(v.value >> (kByteBits * i)));
			}
		}
	}
}

void writeFills(Writer &w, std::span<const Fill> fills) {
	for (const Fill &f : fills) {
		for (std::size_t k = 0; k < f.count; ++k) {
			w.fill(f.at + f.stride * k, f.length, f.byte);
		}
	}
}

// Section 0: the console's settings and the clock when play begins.
void writeSettings(Writer &w, const NewGame &g, std::uint32_t days) {
	const Clock &c = g.afterIntro;
	w.u64(kRtcOffsetAt, g.firmware.rtcOffset);
	w.bytes(kMacAt, g.firmware.mac);
	w.u8(kBirthMonthAt, g.firmware.birthMonth);
	w.u8(kBirthDayAt, g.firmware.birthDay);
	for (std::size_t i = 0; const std::uint8_t v : {c.year, c.month, c.day, c.weekday, c.hour, c.minute, c.second}) {
		w.u32(kClockAt + 4 * i++, v);
	}
	w.u32(kDayCountAt, days);
	w.u64(kSecondCountAt,
	      std::uint64_t{days} * kSecondsPerDay + c.hour * kSecondsPerHour + c.minute * kSecondsPerMinute + c.second);
}

// Sections 1, 2, 5, 6 and 8: the player, the empty party, the markers, the start location and two box slots.
void writePlayer(Writer &w, const RomTables &t, const NewGame &g, std::uint32_t trainerId) {
	w.name(kNameAt, g.name);
	w.u32(kTrainerIdAt, trainerId);
	w.u8(kGenderAt, g.gender);
	w.u8(kLookAt, t.looks[g.gender * 8u + t.lookRecords[trainerId & 7u]]);
	for (std::size_t i = 0; i < kPartySlots; ++i) {
		blankParty(w, kPartyAt + formats::partyEntrySize * i);
	}
	w.bytes(kMarkersAt, t.markers);
	w.bytes(kStartAt, t.start);
	for (const std::size_t at : kBoxSlotsAt) {
		blankBox(w, at);
	}
}

// Section 10: the berry patches (new-game.md, Berry patches), then the rival's name and the bank word.
void writeBerries(Writer &w, const RomTables &t, const NewGame &g) {
	constexpr std::size_t growthAt = 2, valueAt = 8, tailAt = 10;
	constexpr std::uint8_t second = 5, tail0 = 100, tail1 = 3;
	for (std::size_t i = 0; i < kBerryPatchCount; ++i) {
		const auto [item, value] = t.berryPairs[i];
		const auto berry = static_cast<std::uint8_t>(item - kBerryItemBase);
		const std::size_t p = kSectionAt[10] + kBerryPatchSize * i;
		const bool known = berry >= 1 && berry <= t.berryHours.size();
		w.u8(p, berry);
		w.u8(p + 1, second);
		w.u16(p + growthAt, known ? kGrowthHoursScale * kMinutesPerHour * t.berryHours[berry - 1u] : 0u);
		w.u16(p + valueAt, value);
		w.u8(p + tailAt, tail0);
		w.u8(p + tailAt + 1, tail1);
	}
	w.name(kRivalNameAt, g.rivalName);
	w.u16(kSection10WordAt, t.section10Word);
}

// Sections 12, 17, 20, 23 and 25: the values the clocks, the key and the draws give.
void writeDraws(Writer &w, const RomTables &t, const NewGame &g, std::uint32_t daily) {
	const Clock &s = g.start;
	std::uint32_t stamp = s.year;
	for (const std::uint8_t field : {s.month, s.day, s.hour, s.minute}) {
		stamp = (stamp << kStampFieldBits) + field;
	}
	w.u32(kStartStampAt, g.section12Frames + s.second + (stamp << kStampFieldBits));

	const std::uint32_t dailyNext = daily * kDailyMultiplier + 1u;
	w.u32(kDailySeedAt, daily);
	w.u32(kDailyNextAt, dailyNext);

	// Section 20: an empty record encrypted under its key; the low half is the sum of its zero bytes.
	const std::uint32_t key = std::uint32_t{g.section20Key} << 16;
	w.u32(kSection20KeyAt, key);
	encrypt(w, kSection20At, kSection20Words, key);

	w.u32(kLaterSeedAt, dailyNext * kLaterMultiplier + 1u);
	for (std::size_t k = 0; k < t.section23.size(); ++k) {
		for (std::size_t i = 0; i < t.section23[k].size(); ++i) {
			w.u16(kSection23At + 8 * k + 2 * i, t.section23[k][i]);
		}
	}

	Twister start(reseed(g.start, g.startFrames));
	w.u32(kNewGameDrawsAt, start.next());
	w.u32(kNewGameDrawsAt + 4, start.next());
}

// Section 29's Wi-Fi user data with its CRC-32, section 32's party slots, and the checked sections' CRC-16s.
void writeChecks(std::vector<std::uint8_t> &block0, const NewGame &g) {
	Writer w(block0);
	const std::size_t wifi = kSectionAt[29];
	w.bytes(wifi + kWifiIdAt, g.onlineId);
	w.u32(wifi + kWifiMagicAt, kWifiMagic);
	w.u32(wifi + kWifiCrcAt, crc32(rom::Bytes(block0).subspan(wifi, kWifiCrcAt)));
	for (std::size_t k = 0; k < kPartySlots; ++k) {
		blankParty(w, kSpecialPartyAt + formats::partyEntrySize * k);
	}
	for (const std::size_t id : kCheckedSections) {
		const std::size_t slot = kSectionAt[id + 1] - kSectionAt[id];
		w.u16(kSectionAt[id] + slot - kCrcBytes,
		      formats::saveCrc16(rom::Bytes(block0).subspan(kSectionAt[id], slot - kCrcBytes)));
	}
}

}  // namespace

Result<RomTables> readRomTables(const fs::Tree &tree) {
	RomTables t;
	const rom::Image &image = tree.image();
	auto lookTable = codeAt(image, kLookTable, t.lookRecords.size() * kLookColumns);
	auto lookRecords = codeAt(image, kLookRecords, t.looks.size() * kLookRecordSize);
	auto markers = codeAt(image, kMarkers, t.markers.size());
	auto start = codeAt(image, kStartLocation, t.start.size());
	auto section23 = codeAt(image, kSection23Records, t.section23.size() * kSection23RecordSize);
	for (const auto *r : {&lookTable, &lookRecords, &markers, &start, &section23}) {
		if (!*r) {
			return std::unexpected(r->error());
		}
	}
	for (std::size_t row = 0; row < t.lookRecords.size(); ++row) {
		const std::uint32_t record = le32(*lookTable, kLookColumns * row);
		if (record >= t.lookRecords.size()) {
			return fail(std::format("the look table's row {} names record {}, past the boy's 8", row, record));
		}
		t.lookRecords[row] = static_cast<std::uint8_t>(record);
	}
	for (std::size_t i = 0; i < t.looks.size(); ++i) {
		t.looks[i] = static_cast<std::uint8_t>(le32(*lookRecords, kLookRecordSize * i));
	}
	std::ranges::copy(*markers, t.markers.begin());
	std::ranges::copy(*start, t.start.begin());
	for (std::size_t k = 0; k < t.section23.size(); ++k) {
		const rom::Bytes r = section23->subspan(kSection23RecordSize * k, kSection23RecordSize);
		const auto word = [&](std::size_t at) -> Result<std::uint16_t> {
			const auto bank = static_cast<std::int16_t>(le16(r, at));
			return bank < 0 ? kNoBankWord : bankWord(image, le16(r, at), le16(r, at + 2));
		};
		auto first = word(2);
		auto second = word(6);
		if (!first || !second) {
			return std::unexpected((first ? second : first).error());
		}
		t.section23[k] = {r[0], r[1], *first, *second};
	}
	auto word = bankWord(image, kSection10Bank, kSection10Entry);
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
	Blocks out{std::vector<std::uint8_t>(kBlock0DataSize, 0), block1(t)};
	Writer w(out.block0);
	writeWords(w, kWords);
	writeFills(w, kFills);
	writeFills(w, kWifiFills);
	writeSettings(w, g, *days);

	// The draws after the introduction: section 17's seed, then the trainer id.
	Twister after(reseed(g.afterIntro, g.afterIntroFrames));
	const std::uint32_t daily = after.next();
	const std::uint32_t trainerId = after.next();
	writePlayer(w, t, g, trainerId);
	writeBerries(w, t, g);
	writeDraws(w, t, g, daily);
	writeChecks(out.block0, g);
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
	g.name.fill(kNameEnd);
	std::ranges::copy(player.name, g.name.begin());
	g.rivalName.fill(kNameEnd);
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
