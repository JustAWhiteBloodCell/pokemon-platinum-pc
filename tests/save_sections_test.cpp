// The save's journal, mailbox, honey trees, Chatot's cry and television, and the sections kept as they are
// (docs/re/saves.md, Sections), on synthetic chips.

#include <algorithm>
#include <array>
#include <span>

#include "formats/save.h"
#include "rom_fixture.h"
#include "save_fixture.h"

using namespace pt;
using test::Blob;
using namespace test::save;

namespace {

// A section by its place in block 0 and its bytes.
struct Section {
	std::size_t at, bytes;
};
constexpr Section kPeopleMet{0x183C, 0x880}, kBattleRules{0x461C, 0x20}, kMailbox{0x4E80, 0x460}, kJournal{0x5720, 0x460},
	kChatot{0x64EC, 0x3EC}, kRibbonPlaces{0x7F10, 0x0E}, kHoney{0x7F34, 4 + 21 * 8}, kTrade{0x8080, 0xF8},
	kTelevision{0x8180, 0xBD0}, kRankings{0x8D50, 0xEA8}, kMail35{0xCEC0, 0x48}, kPlaza{0xCF08, 8};
constexpr std::array kAll{kPeopleMet, kBattleRules, kMailbox, kJournal, kChatot, kRibbonPlaces,
						  kHoney, kTrade, kTelevision, kRankings, kMail35, kPlaza};

// Bytes that no field's bits repeat by chance.
std::uint8_t pattern(std::size_t i) { return static_cast<std::uint8_t>(i * 37 + (i >> 8) * 11 + 5); }

Blob filled() {
	Blob c = chip();
	for (const Section &s : kAll) {
		for (std::size_t i = s.at; i < s.at + s.bytes; ++i) {
			c[saveHalfSize + i] = pattern(i);
		}
	}
	seal(c, 1, 0, 1);
	return c;
}

rom::Bytes loadedBlock(const Blob &chip) {
	const auto copies = formats::chooseSaveCopies(chip);
	return copies ? rom::Bytes(chip).subspan(copies->halves[0] * saveHalfSize, saveBlockSize[0]) : rom::Bytes{};
}

// Any bytes at all, wrong CRCs included, come back as they were from a load and a save that change something else.
void everyByteStays() {
	const Blob c = filled();
	auto s = formats::readSave(c);
	PT_CHECK(s.has_value());
	if (!s) {
		return;
	}
	s->money = 12345;
	const auto out = formats::writeSave(c, *s);
	PT_CHECK(out.has_value());
	if (!out) {
		return;
	}
	const rom::Bytes before = loadedBlock(c), after = loadedBlock(*out);
	PT_CHECK(!after.empty() && rom::le32(after, 0x7C) == 12345);
	for (const Section &section : kAll) {
		PT_CHECK(std::ranges::equal(before.subspan(section.at, section.bytes), after.subspan(section.at, section.bytes)));
	}
}

void fields() {
	Blob c = chip();
	const std::size_t page1 = saveHalfSize + kJournal.at + formats::journalPageBytes;
	// 24 December 2026, a Thursday (4), begun in zone 412.
	test::put32(c, page1, 26u | 12u << 7 | 4u << 11 | 24u << 14 | 412u << 19);
	test::put32(c, page1 + 4, 10u | 246u << 6 | 0u << 16);  // gym 0's leader, trainer 246, beaten
	test::put32(c, page1 + 16, 13u | 418u << 16);
	c[page1 + 0x14] = 2;
	c[page1 + 0x15] = 0x47;
	test::put16(c, page1 + 0x16, 396);
	test::put16(c, page1 + 0x18, 1 | 1 << 1);
	test::put16(c, page1 + 0x1A, 412);
	c[page1 + 0x1C] = 9;
	c[saveHalfSize + kMailbox.at + 19 * 0x38 + 7] = 11;
	c[saveHalfSize + kMailbox.at + 18 * 0x38 + 7] = 12;
	c[saveHalfSize + kHoney.at] = 20;
	test::put32(c, saveHalfSize + kHoney.at + 4 + 20 * 8, 1440);
	test::put32(c, saveHalfSize + kHoney.at + 4 + 20 * 8 + 4, 5u | 2u << 8 | 3u << 16 | 1u << 24);
	test::put32(c, saveHalfSize + kChatot.at, 1);
	c[saveHalfSize + kChatot.at + 4 + 999] = 0x9A;
	c[saveHalfSize + kTelevision.at + 4] = 15;
	seal(c, 1, 0, 1);
	auto s = formats::readSave(c);
	PT_CHECK(s.has_value());
	if (!s) {
		return;
	}
	const formats::JournalPage &page = s->journal[1];
	PT_CHECK(page.year == 26 && page.month == 12 && page.weekday == 4 && page.day == 24 && page.zone == 412);
	PT_CHECK(page.deeds[0] == (formats::JournalDeed{10, 246, 0}) && page.deeds[1] == formats::JournalDeed{} &&
			 page.deeds[3] == (formats::JournalDeed{13, 0, 418}));
	PT_CHECK(page.pokemonKind == 2 && page.pokemonLook == 0x47 && page.pokemonSpecies == 396);
	PT_CHECK(page.trainer == 3 && page.trainerZone == 412 && page.link[0] == 9);
	PT_CHECK(formats::holdsMail(s->mailbox[19]) && !formats::holdsMail(s->mailbox[18]));
	PT_CHECK(s->honey.last == 20 && s->honey.trees[20] == (formats::HoneyTree{1440, 5, 2, 3, 1}));
	PT_CHECK(s->chatotCry.recorded && s->chatotCry.samples[999] == 0x9A && s->television[4] == 15);

	// Changed, saved and read again; the television's CRC is made for its new bytes.
	s->journal[0] = page;
	s->journal[0].deeds[2] = {63, 1023, 0xFFFF};
	s->mailbox[0][formats::mailKindAt] = 3;
	s->honey.trees[0] = {-5, 1, 1, 1, 2};
	s->chatotCry.recorded = false;
	s->television[0x0C] = 6;
	const auto out = formats::writeSave(c, *s);
	const auto again = out ? formats::readSave(*out) : std::unexpected(out.error());
	PT_CHECK(again && again->journal == s->journal && again->mailbox == s->mailbox && again->honey == s->honey &&
			 again->chatotCry == s->chatotCry && again->television == s->television);
	if (out) {
		const rom::Bytes tv = loadedBlock(*out).subspan(kTelevision.at, kTelevision.bytes);
		PT_CHECK(rom::le16(tv, formats::tvBytes) == formats::saveCrc16(tv.first(formats::tvBytes)));
	}
}

// Every reader and writer refuses a block that ends one byte before its section does, and takes one that ends with it.
void cutShort() {
	Blob block(saveBlockSize[0], 0);
	const auto takes = [&](std::size_t end, auto read, auto write) {
		const auto value = read(rom::Bytes(block).first(end));
		PT_CHECK(value.has_value());
		PT_CHECK(!read(rom::Bytes(block).first(end - 1)) && !read(rom::Bytes{}));
		PT_CHECK(value && write(std::span(block).first(end), *value) && !write(std::span(block).first(end - 1), *value));
	};
	takes(kJournal.at + kJournal.bytes, formats::readJournal, formats::writeJournal);
	takes(kMailbox.at + kMailbox.bytes, formats::readMailbox, formats::writeMailbox);
	takes(kHoney.at + kHoney.bytes, formats::readHoney, formats::writeHoney);
	takes(kChatot.at + kChatot.bytes, formats::readChatotCry, formats::writeChatotCry);
	takes(kTelevision.at + formats::tvBytes, formats::readTelevision, formats::writeTelevision);
}

}  // namespace

// The Day Care's slots (saves.md, The Day Care): an empty one is written as the game has it, plain zeros are read as
// empty with and without the game's mark, and data that fails its checksum is refused.
void dayCareSlots() {
	constexpr std::size_t kMarkAt = 4, kDataAt = 8;
	const auto slotAt = [](std::size_t n) { return saveHalfSize + formats::dayCareAt + n * formats::dayCareSlotSize; };
	const auto sealed = [](Blob c) {
		seal(c, 1, 0, 1);
		return c;
	};
	Blob marked = chip();
	for (std::size_t n = 0; n < formats::dayCareSlots; ++n) {
		marked[slotAt(n) + kMarkAt] = 4;
	}
	const auto empty = formats::writeBoxMember(formats::PartyMember{});
	for (const Blob &c : {chip(), sealed(marked)}) {
		const auto s = formats::readSave(c);
		PT_CHECK(s && !s->dayCare[0].pokemon && !s->dayCare[1].pokemon);
		const auto out = s ? formats::writeSave(c, *s) : std::unexpected(s.error());
		const auto r = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(r && !r->dayCare[0].pokemon && !r->dayCare[1].pokemon);
		for (std::size_t n = 0; r && n < formats::dayCareSlots; ++n) {
			const std::size_t at = formats::dayCareAt + n * formats::dayCareSlotSize;
			PT_CHECK(std::ranges::equal(std::span(*out).subspan(at, formats::boxEntrySize), empty));
		}
	}
	for (std::size_t n = 0; n < formats::dayCareSlots; ++n) {
		Blob c = chip();
		const Blob e = test::save::entry(0x01020304, 12);
		std::copy_n(e.begin(), formats::boxEntrySize, c.begin() + static_cast<std::ptrdiff_t>(slotAt(n)));
		c = sealed(c);
		const auto s = formats::readSave(c);
		const auto out = s ? formats::writeSave(c, *s) : std::unexpected(s.error());
		const auto r = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(r && r->dayCare[n].pokemon && r->dayCare[n].pokemon->personality == 0x01020304 &&
				 !r->dayCare[1 - n].pokemon);
		Blob bad = c;
		bad[slotAt(n) + kDataAt] ^= 1;
		PT_CHECK(!formats::readSave(sealed(bad)));
		// One byte of data, with no personality and no checksum, is no empty slot.
		Blob data = chip();
		data[slotAt(n) + kDataAt] = 1;
		PT_CHECK(!formats::readSave(sealed(data)));
	}
}

int main() {
	everyByteStays();
	fields();
	cutShort();
	dayCareSlots();
	return test::finish("save_sections_test");
}
