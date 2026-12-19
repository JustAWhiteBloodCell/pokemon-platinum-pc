// The battery save reader on synthetic chips built here (docs/re/saves.md); and, when PT_SAVE names a .dsv file the
// game wrote, that file.

#include <cstdlib>
#include <algorithm>
#include <fstream>
#include <iterator>

#include "formats/save.h"
#include "rom_fixture.h"

using namespace pt;
using formats::saveBlockOffset;
using formats::saveBlockSize;
using formats::saveFooterSize;
using formats::saveHalfSize;
using test::Blob;

namespace {

constexpr std::size_t entrySize = formats::partyEntrySize;
constexpr std::uint16_t kBicycle = 450;  // the item id the Y button rides with

// Encrypts `size` bytes at `at` in place with the game's LCG from `seed`; the same XOR decrypts.
void crypt(Blob &b, std::size_t at, std::size_t size, std::uint32_t seed) {
	std::uint32_t x = seed;
	for (std::size_t i = 0; i < size; i += 2) {
		x = x * 0x41C64E6Du + 0x6073u;
		std::uint32_t v = (b[at + i] | static_cast<std::uint32_t>(b[at + i + 1]) << 8) ^ (x >> 16);
		test::put16(b, at + i, v & 0xFFFF);
	}
}

// A party entry: sections filled with a pattern, battle values level, HP, max HP and stats.
Blob entry(std::uint32_t personality, std::uint8_t level) {
	Blob e(entrySize, 0);
	test::put32(e, 0, personality);
	std::uint32_t sum = 0;
	for (std::size_t i = 0; i < 0x80; i += 2) {
		std::uint32_t v = (i * 37 + level) & 0xFFFF;
		test::put16(e, 8 + i, v);
		sum += v;
	}
	test::put16(e, 6, sum & 0xFFFF);
	e[0x88 + 4] = level;
	test::put16(e, 0x88 + 6, 20);
	test::put16(e, 0x88 + 8, 23);
	for (std::size_t k = 0; k < 5; ++k)
		test::put16(e, 0x88 + 0x0A + 2 * k, static_cast<std::uint32_t>(10 + k));
	crypt(e, 8, 0x80, sum & 0xFFFF);
	crypt(e, 0x88, 0x64, personality);
	return e;
}

// Writes block `id` of `half`'s footer and CRC, with `first` as the footer's first word.
void seal(Blob &chip, std::size_t half, std::size_t id, std::uint32_t first) {
	std::size_t base = half * saveHalfSize + saveBlockOffset[id], at = base + saveBlockSize[id] - saveFooterSize;
	test::put32(chip, at, first);
	test::put32(chip, at + 4, 1);
	test::put32(chip, at + 8, static_cast<std::uint32_t>(saveBlockSize[id]));
	test::put32(chip, at + 12, formats::saveFooterMagic);
	test::put16(chip, at + 16, static_cast<std::uint32_t>(id));
	auto data = rom::Bytes(chip).subspan(base, saveBlockSize[id] - saveFooterSize);
	test::put16(chip, at + 18, formats::saveCrc16(data));
}

void fillHalf(Blob &chip, std::size_t half, std::uint32_t money, std::uint32_t first) {
	std::size_t b = half * saveHalfSize;
	std::fill(chip.begin() + static_cast<std::ptrdiff_t>(b), chip.begin() + static_cast<std::ptrdiff_t>(b + saveHalfSize),
	          0);
	for (std::size_t i = 0; i < 7; ++i)
		test::put16(chip, b + 0x68 + 2 * i, static_cast<std::uint32_t>(0x120 + i));
	test::put16(chip, b + 0x68 + 14, 0xFFFF);
	test::put32(chip, b + 0x78, 0x12345678);
	test::put32(chip, b + 0x7C, money);
	test::put16(chip, b + 0x8A, 12);  // play time 12:34:56
	chip[b + 0x8C] = 34;
	chip[b + 0x8D] = 56;
	chip[b + 0x132C + 49] = 0x08;  // species 396 caught
	chip[b + 0x136C + 49] = 0x0C;  // 396 and 395 seen
	chip[b + 0x136C] = 0x01;       // and 1
	chip[b + 0x80] = 1;
	chip[b + 0x82] = 0x05;
	test::put16(chip, b + 0x12E8, 2);
	chip[b + 0x8073] = 77;  // a repel's steps left
	chip[b + 0x2811] = 0xFE;  // 727's byte, bit 0 clear
	for (std::size_t i = 0; i < 3; ++i)
		test::put16(chip, b + 0x27E8 + 2 * i, static_cast<std::uint32_t>(0x12C + i));
	test::put16(chip, b + 0x27E8 + 6, 0xFFFF);
	test::put32(chip, b + 0x9C, 2);
	Blob e0 = entry(0x8F5A81AF, 6), e1 = entry(0x00000001, 40);
	std::copy(e0.begin(), e0.end(), chip.begin() + static_cast<std::ptrdiff_t>(b + 0xA0));
	std::copy(e1.begin(), e1.end(), chip.begin() + static_cast<std::ptrdiff_t>(b + 0xA0 + entrySize));
	test::put32(chip, b + 0x1280, 342);
	test::put32(chip, b + 0x1290, 1);  // the location record's facing: not what the game continues with
	chip[b + 0x2865] = 3;
	test::put16(chip, b + 0x287E, 118);
	test::put16(chip, b + 0x2882, 854);
	test::put16(chip, b + 0xDAC, 0x1111);          // variable 0x4000
	test::put16(chip, b + 0xDAC + 0x23E, 0xBEEF);  // variable 0x411F
	chip[b + 0xFEC] = 0x03;                          // flags 0 and 1: flag 0 still reads clear
	chip[b + 0xFEC + 363] = 0x80;                    // flag 2911
	test::put32(chip, b + 0x630, 17 | 21u << 16);            // Items: 21 of item 17
	test::put32(chip, b + 0x630 + 8, 17 | 4u << 16);         // a gap at slot 1, then 4 more
	test::put32(chip, b + 0x630 + 0x51C, 17 | 3u << 16);     // Medicine
	test::put32(chip, b + 0x630 + 0x294, 428 | 1u << 16);    // Key Items
	test::put32(chip, b + 0x630 + 0x6F8 + 4 * 29, 55 | 9u << 16);  // Battle Items' last slot
	test::put32(chip, b + 0x9C38, 0x800);                // friend entry 0 in use
	test::put32(chip, b + 0x9C38 + 12 * 31, 0xFFFFE7FF);  // entry 31 not: bits 11 and 12 clear
	test::put32(chip, b + 0x9C38 + 12 * 5, 0x1000);      // entry 5 in use
	seal(chip, half, 0, first);
	seal(chip, half, 1, first);
}

// The game's first save: the upper half written, the lower all 0xFF.
Blob chip() {
	Blob c(formats::saveChipSize, 0xFF);
	fillHalf(c, 1, 3500, 1);
	return c;
}

void crc() {
	// The check value of CRC-16/CCITT with start 0xFFFF ("CCITT-FALSE").
	PT_CHECK(formats::saveCrc16(test::text("123456789")) == 0x29B1);
	PT_CHECK(formats::saveCrc16({}) == 0xFFFF);
}

void readsBack() {
	auto s = formats::readSave(chip());
	PT_CHECK(s.has_value());
	if (!s)
		return;
	PT_CHECK(s->half == 1 && s->footers[0].first == 1 && s->footers[1].size == saveBlockSize[1]);
	PT_CHECK(s->friends == 2);
	PT_CHECK(s->name[0] == 0x120 && s->name[6] == 0x126 && s->name[7] == 0xFFFF && s->gender == 1);
	PT_CHECK(s->rivalName[0] == 0x12C && s->rivalName[2] == 0x12E && s->rivalName[3] == 0xFFFF);
	PT_CHECK(s->trainerId == 0x12345678 && s->money == 3500 && s->badges == 0x05 && s->respawn == 2 && s->repel == 77 &&
			 !s->extraSaveMade);
	PT_CHECK(s->zone == 342 && s->x == 118 && s->y == 854 && s->facing == 3);
	PT_CHECK(s->playHours == 12 && s->playMinutes == 34 && s->playSeconds == 56);
	PT_CHECK(s->dexCaughtCount() == 1 && s->dexSeenCount() == 3 && (s->dexCaught[49] & 0x08) != 0);
	PT_CHECK(s->party.size() == 2);
	if (s->party.size() == 2) {
		const auto &m = s->party[0];
		PT_CHECK(m.personality == 0x8F5A81AF && m.level() == 6 && m.hp() == 20 && m.maxHp() == 23);
		PT_CHECK(m.stat(0) == 10 && m.stat(4) == 14);
		PT_CHECK(m.sections[0][0] == 6 && m.sections[3][30] == ((0x7E * 37 + 6) & 0xFF));
		PT_CHECK(s->party[1].level() == 40);
	}
	PT_CHECK(s->variable(0x4000) == 0x1111 && s->variable(0x411F) == 0xBEEF && s->variable(0x4001) == 0);
	PT_CHECK(!s->variable(0x3FFF) && !s->variable(0x4120) && !s->variable(0x8000));
	PT_CHECK(s->flag(0) == false && s->flag(1) == true && s->flag(2) == false && s->flag(2911) == true);
	PT_CHECK(!s->flag(2912));
	using formats::Pocket;
	PT_CHECK(s->pocket(Pocket::items).size() == 2 && s->pocket(Pocket::items)[1].count == 4);
	PT_CHECK(s->pocket(Pocket::medicine).size() == 1 && s->pocket(Pocket::key).size() == 1 &&
	         s->pocket(Pocket::key)[0].item == 428 && s->pocket(Pocket::battle).size() == 1 &&
	         s->pocket(Pocket::balls).empty() && s->pocket(Pocket::machines).empty());
	PT_CHECK(s->itemCount(17) == 28 && s->itemCount(55) == 9 && s->itemCount(4) == 0);
	// A .dsv: the chip, then DeSmuME's footer.
	Blob dsv = chip();
	dsv.resize(dsv.size() + formats::desmumeFooterSize, 0x7C);
	auto d = formats::readSave(dsv);
	PT_CHECK(d && d->money == 3500);
}

// 727's bit alone: bit 0 of block 0 + 0x2811 (script-commands/700-799.md, Command 727).
void extraSaveBit() {
	Blob c = chip();
	c[saveHalfSize + 0x2811] = 0x01;
	seal(c, 1, 0, 1);
	auto s = formats::readSave(c);
	PT_CHECK(s && s->extraSaveMade);
}

// 447's word: the Day Care's waiting egg at block 0 + 0x182C (section 8 + 0x1D8; script-commands/400-499.md, Command 447).
void eggWaitingWord() {
	Blob c = chip();
	auto none = formats::readSave(c);
	PT_CHECK(none && none->eggWaiting == 0);
	c[saveHalfSize + 0x182C + 3] = 0x80;
	seal(c, 1, 0, 1);
	auto s = formats::readSave(c);
	PT_CHECK(s && s->eggWaiting == 0x80000000u);
	// 574's first gift slot: block 0x1F (block 0 + 0xB4C0) + 0x100, its type then two bytes on its data's item.
	PT_CHECK(none && none->giftType == 0 && none->giftItem == 0);
	c[saveHalfSize + 0xB5C0] = 3;
	c[saveHalfSize + 0xB5C4] = 17;
	seal(c, 1, 0, 1);
	auto g = formats::readSave(c);
	PT_CHECK(g && g->giftType == 3 && g->giftItem == 17);
	// 642's birth month and day: section 0 + 0xE and + 0xF (script-commands/600-699.md, Command 642).
	c[saveHalfSize + 0xE] = 4;
	c[saveHalfSize + 0xF] = 12;
	seal(c, 1, 0, 1);
	auto b = formats::readSave(c);
	PT_CHECK(b && (b->birthday == std::array<std::uint8_t, 2>{4, 12}));
}

// 644's list: the Unown forms seen at block 0 + 0x1434 (section 7 + 0x10C; script-commands/600-699.md, Command 644).
void unownList() {
	Blob c = chip();
	c[saveHalfSize + 0x1434] = 5;
	c[saveHalfSize + 0x1435] = 0;
	c[saveHalfSize + 0x1436] = formats::noUnownForm;
	c[saveHalfSize + 0x1434 + formats::unownForms - 1] = 27;
	seal(c, 1, 0, 1);
	auto s = formats::readSave(c);
	PT_CHECK(s && s->unownSeen[0] == 5 && s->unownSeen[1] == 0 && s->unownSeen[2] == formats::noUnownForm &&
			 s->unownSeen[formats::unownForms - 1] == 27);
}

// A member's form: section B + 0x18 bits 3-7 (saves.md, Forms), which 770 reads for boxed Rotom.
void memberForm() {
	formats::PartyMember m;
	m.section(1)[0x18] = 5 << 3 | 0x04;
	PT_CHECK(m.form() == 5);
}

void picksTheNewerHalf() {
	Blob c = chip();
	fillHalf(c, 0, 9999, 2);
	auto s = formats::readSave(c);
	PT_CHECK(s && s->half == 0 && s->money == 9999);
	// A broken newer half falls back to the other.
	c[0x7C] ^= 1;
	s = formats::readSave(c);
	PT_CHECK(s && s->half == 1 && s->money == 3500);
	// Two valid halves with the same first word cannot be ordered.
	fillHalf(c, 0, 9999, 1);
	PT_CHECK(!formats::readSave(c));
}

// writeSave: the other half, the footer words one more, the fields read back, the party entries as they were.
void writes() {
	Blob base = chip();
	auto s = formats::readSave(base);
	PT_CHECK(s.has_value());
	if (!s)
		return;
	Blob e = entry(0x8F5A81AF, 6);
	auto member = formats::readPartyMember(e);
	PT_CHECK(member && std::ranges::equal(formats::writePartyMember(*member), e));

	s->money = 123456;
	s->coins = 9876;  // block 0 + 0x88
	s->swarmsStarted = 1;  // block 0 + 0x8072, 539's mark
	s->gardenPicks = {14, 0};  // block 0 + 0x7F30, the garden's picks
	s->badges = 0xFF;
	s->look = 70;  // block 0 +0x83
	s->zone = 415;
	s->previousZone = 412;  // block 0 + 0x12A8 and 0x12BC
	s->zoneByte = 4;  // block 0 + 0x12EA
	s->returnPoint = {139, 2, 18, 0xFFFFFFFF, 1};
	s->registeredItem = kBicycle;  // block 0 + 0xDA0
	s->x = 4;
	s->y = 6;
	s->facing = 2;
	s->variables[0x11F] = 0x1234;
	s->flags[0] = 0;
	s->pockets[0] = {{1, 5}};
	s->pockets[7].clear();
	s->party[0].battle[4] = 9;
	s->party[1].sections[1][0] = 0x55;  // whichever section is stored second
	s->party.pop_back();
	s->playHours = 999;
	s->playSeconds = 59;
	formats::setDexBit(s->dexCaught, 1);
	formats::setDexBit(s->dexSeen, 512);  // the last bit
	formats::setDexBit(s->dexSeen, 513);  // past the bits: nothing
	formats::setDexBit(s->dexSeen, 0);
	s->dexGiven = 1;
	s->dexGenders = 1;
	s->dexLanguages = 1;
	s->giftPhrase = 1;
	s->phraseWallpapers = 0x81;
	s->stoneWord = {0x12B, 0x12C, 0xFFFF};
	s->watch.front() = 0x03;  // the Pokétch's section 5, as stored
	s->watch.back() = 0xA5;
	s->groups[5] = formats::GroupRecord{{0x12C, 0xFFFF}, {0x130, 0xFFFF}, 1, 2, 0x12345678, 0x9ABCDEF0};
	s->specialSlot.fill(0x5A);
	s->phrase = {4, 0, 1105, 0xFFFF};
	s->greetingsUnlocked = 0x3F;
	s->trendyUnlocked = 0x80000001;
	s->dexNational = 5;
	s->profileMark = true;
	s->clearMark = true;
	s->options = 0x4ED2;
	s->repel = 150;
	s->records[0] = 0x5A;
	s->accessories[0] = 9;
	s->accessories[7] = 3;
	s->accessories[60] = 2;
	s->accessories[99] = 1;
	s->backdrops[17] = 0;
	s->store[3] = 21;
	s->storeSecond[0] = 5;
	s->storeThird[39] = 7;
	s->storeThirdPairs[39] = 3;
	s->sealCounts[79] = 99;
	s->battlePoints = 9999;
	s->patchRecords[14 * 5 + 1] = 4;
	s->poffins = 7;  // read only: not written, but counted from the case
	s->poffinCase.fill(formats::kNoPoffin);
	s->poffinCase[8] = 5;
	s->giftWord = 0x1A2B;
	s->clock = {true, {26, 1, 2, 5, 23, 59, 7}, 9498};
	s->frontier[0x0B] = 4321;
	s->factoryBits = 0x5A;
	s->hallBits = 0xA5;
	s->capsules[0] = 44;  // read only: not written
	auto out = formats::writeSave(base, *s);
	PT_CHECK(out.has_value());
	if (!out)
		return;
	PT_CHECK(out->size() == base.size() && std::equal(base.begin() + saveHalfSize, base.end(), out->begin() + saveHalfSize));
	auto r = formats::readSave(*out);
	PT_CHECK(r.has_value());
	if (!r)
		return;
	PT_CHECK(r->half == 0 && r->footers[0].first == 2 && r->footers[1].first == 2);
	PT_CHECK(r->money == 123456 && r->badges == 0xFF && r->look == 70 && r->zone == 415 && r->x == 4 && r->y == 6 && r->facing == 2);
	PT_CHECK(r->previousZone == 412 && r->returnPoint == s->returnPoint && rom::le32(rom::Bytes(*out), 0x12C8) == 0xFFFFFFFF && rom::le32(rom::Bytes(*out), 0x12A8) == 412);
	PT_CHECK(r->registeredItem == kBicycle && r->coins == 9876 && rom::le16(rom::Bytes(*out), 0x88) == 9876);
	PT_CHECK(r->swarmsStarted == 1 && (*out)[0x8072] == 1);
	PT_CHECK(r->gardenPicks == s->gardenPicks && rom::le16(rom::Bytes(*out), 0x7F30) == 14 && rom::le16(rom::Bytes(*out), 0x7F32) == 0);
	PT_CHECK(r->zoneByte == 4 && (*out)[0x12EA] == 4);
	PT_CHECK(rom::le32(rom::Bytes(*out), 0x1288) == 4 && rom::le32(rom::Bytes(*out), 0x128C) == 6);
	// A base with no player's record in section 11 (block 0 + 0x2858) gets one, as the game's first save holds it;
	// a record already in use is kept (saves.md, Saving from play).
	{
		const rom::Bytes o(*out);
		PT_CHECK(rom::le32(o, 0x2858) == 0x2000E431u && o[0x2860] == 0xFF && o[0x2861] == 1 && rom::le16(o, 0x2868) == 1 &&
				 rom::le16(o, 0x286A) == 0xC6 && rom::le16(o, 0x2878) == 4 && rom::le16(o, 0x287C) == 6);
		formats::Save moved = *r;
		moved.x = 9;  // the record is kept: its first tile (+ 0x20) stays, its tile (+ 0x26) follows
		auto again = formats::writeSave(*out, moved);
		PT_CHECK(again && r->half == 0);
		if (again) {
			const rom::Bytes upper = rom::Bytes(*again).subspan(saveHalfSize);
			PT_CHECK(rom::le16(upper, 0x2878) == 4 && rom::le16(upper, 0x287E) == 9);
		}
	}
	PT_CHECK(r->dexGiven == 1 && r->dexNational == 5 && r->profileMark && (rom::Bytes(*out)[0x1643] == 5));
	PT_CHECK(r->clearMark);
	PT_CHECK(r->dexGenders == 1 && rom::Bytes(*out)[0x1640] == 1);
	PT_CHECK(r->dexLanguages == 1 && rom::Bytes(*out)[0x1641] == 1);
	PT_CHECK(r->giftPhrase == 1 && rom::Bytes(*out)[0x48] == 1);
	// Section 17's last group record at block 0 + 0x5610 + 5 x 0x2C: the names, gender, byte, id and word.
	constexpr std::size_t kLastGroup = 0x5610 + 5 * 0x2C;
	PT_CHECK(r->groups[5] == s->groups[5] && rom::le16(rom::Bytes(*out), kLastGroup) == 0x12C &&
			 rom::le16(rom::Bytes(*out), kLastGroup + 0x10) == 0x130 && rom::Bytes(*out)[kLastGroup + 0x20] == 1 &&
			 rom::Bytes(*out)[kLastGroup + 0x21] == 2 && rom::le32(rom::Bytes(*out), kLastGroup + 0x24) == 0x12345678 &&
			 rom::le32(rom::Bytes(*out), kLastGroup + 0x28) == 0x9ABCDEF0);
	PT_CHECK(r->phraseWallpapers == 0x81 && rom::Bytes(*out)[saveBlockOffset[1] + 0x121C6] == 0x81);
	PT_CHECK(r->stoneWord == s->stoneWord && rom::le16(rom::Bytes(*out), 0x27F8) == 0x12B &&
			 rom::le16(rom::Bytes(*out), 0x27FA) == 0x12C);
	PT_CHECK(r->watch == s->watch && rom::Bytes(*out)[0x1160] == 0x03 && rom::Bytes(*out)[0x1160 + 0x117] == 0xA5);
	PT_CHECK(r->specialSlot.back() == 0x5A && rom::Bytes(*out)[0x27C4] == 0x5A && rom::Bytes(*out)[0x27C4 + 0x24] != 0x5A);
	PT_CHECK(r->phrase == s->phrase && rom::le16(rom::Bytes(*out), 0x281C) == 1105);
	PT_CHECK(r->greetingsUnlocked == 0x3F && rom::le32(rom::Bytes(*out), 0xCEB4) == 0x80000001);
	PT_CHECK(r->options == 0x4ED2 && r->repel == 150 && rom::Bytes(*out)[0x8073] == 150);
	PT_CHECK(r->records == s->records && r->accessories == s->accessories && r->backdrops == s->backdrops);
	PT_CHECK(rom::Bytes(*out)[0x4E38 + 0x20 + 4] == 0x40);  // accessory 99: bit 38 of the owned bits
	PT_CHECK(r->storeSecond[0] == 5 && r->storeThird[39] == 7 && r->storeThirdPairs[39] == 3);
	PT_CHECK(r->store[3] == 21 && r->sealCounts[79] == 99 && r->battlePoints == 9999 && r->capsules[0] != 44);
	PT_CHECK(r->clock == s->clock && rom::Bytes(*out)[0x10 + 4 + 4 * 4] == 23 && rom::Bytes(*out)[0x30] == 0x1A);
	PT_CHECK(r->patchRecords == s->patchRecords && rom::Bytes(*out)[0x20C4 + 14 * 5 + 1] == 4 && r->poffins == 1);
	PT_CHECK(r->poffinCase == s->poffinCase && rom::Bytes(*out)[0x52E8 + 8] == 5);
	const auto u16At = [&](std::size_t at) { return rom::Bytes(*out)[at] | rom::Bytes(*out)[at + 1] << 8; };
	PT_CHECK(u16At(0x4684) == 0xFFFF && u16At(0x4688) == 0x1A2B && u16At(0x468A) == 0xFFFF && !r->giftWord);
	PT_CHECK(r->frontier[0x0B] == 4321 && r->factoryBits == 0x5A && r->hallBits == 0xA5);
	PT_CHECK(rom::le16(rom::Bytes(*out), 0x68E0 + 2 * 0x0B) == 4321 && rom::Bytes(*out)[0x7EF8] == 0x5A);
	// Accessory 60's count is nibble 4 of the case's eighth word, the low half of its byte 2; the high half, past the
	// counted ids, is left as it was (the read took the upper half, the write went to the lower).
	PT_CHECK(rom::Bytes(*out)[0x4E38 + 0x1E] == ((rom::Bytes(base)[saveHalfSize + 0x4E38 + 0x1E] & 0xF0) | 2));
	PT_CHECK(rom::Bytes(*out)[0x4E38 + 0x28 + 17] == 0);
	PT_CHECK(r->variable(0x411F) == 0x1234 && r->flag(1) == false && r->flag(2911) == true);
	PT_CHECK((r->pockets[0] == std::vector<formats::ItemSlot>{{1, 5}}) && r->pockets[7].empty() &&
	         r->pockets[1] == s->pockets[1] && rom::le32(rom::Bytes(*out), 0x630 + 8) == 0);
	PT_CHECK(r->party.size() == 1 && r->party[0].level() == 9 && r->party[0].sections == s->party[0].sections);
	PT_CHECK(r->playHours == 999 && r->playMinutes == 34 && r->playSeconds == 59 && r->dexCaughtCount() == 2 &&
	         r->dexSeenCount() == 4 && r->dexSeen[63] == 0x80 && r->dexCaught == s->dexCaught);
	PT_CHECK(r->name == s->name && r->rivalName == s->rivalName && r->trainerId == s->trainerId && r->respawn == 2);

	// Written again, it goes back to the upper half; the place unchanged leaves the location tile as it is.
	test::put32(*out, 0x1288, 77);
	seal(*out, 0, 0, 2);
	formats::Save again = *r;
	auto second = formats::writeSave(*out, again);
	PT_CHECK(second.has_value());
	auto r2 = second ? formats::readSave(*second) : r;
	PT_CHECK(second && r2 && r2->half == 1 && r2->footers[0].first == 3 && rom::le32(rom::Bytes(*second), saveHalfSize + 0x1288) == 77);

	// A .dsv keeps DeSmuME's footer.
	Blob dsv = base;
	dsv.resize(dsv.size() + formats::desmumeFooterSize, 0x7C);
	auto d = formats::writeSave(dsv, *s);
	PT_CHECK(d && d->size() == dsv.size() && d->back() == 0x7C && formats::readSave(*d));

	formats::Save big = *s;
	big.party.assign(7, big.party[0]);
	PT_CHECK(!formats::writeSave(base, big));
	big = *s;
	big.pockets[2].assign(16, {4, 1});
	PT_CHECK(!formats::writeSave(base, big));
	PT_CHECK(!formats::writeSave(Blob(formats::saveChipSize, 0xFF), *s));
}

// Block 1's boxes: the current box and slots read, written back, and refused when broken.
void boxes() {
	using formats::boxStride, formats::boxEntrySize, formats::boxesAt;
	Blob c = chip();
	std::size_t block1 = saveHalfSize + saveBlockOffset[1];
	auto slotAt = [&](std::size_t box, std::size_t slot) { return block1 + boxesAt + box * boxStride + slot * boxEntrySize; };
	Blob e = entry(0x01020304, 12);
	std::copy_n(e.begin(), boxEntrySize, c.begin() + static_cast<std::ptrdiff_t>(slotAt(3, 2)));
	test::put32(c, block1, 3);
	seal(c, 1, 1, 1);
	auto s = formats::readSave(c);
	PT_CHECK(s.has_value());
	if (!s)
		return;
	PT_CHECK(s->currentBox == 3 && s->boxes.size() == formats::boxCount * formats::boxSlots);
	PT_CHECK(std::ranges::count_if(s->boxes, [](const auto &m) { return m.has_value(); }) == 1);
	const auto &boxed = s->boxes[3 * formats::boxSlots + 2];
	PT_CHECK(boxed && boxed->personality == 0x01020304 && boxed->sections == formats::readPartyMember(e)->sections);
	PT_CHECK(boxed && std::ranges::equal(formats::writeBoxMember(*boxed), std::span(e).first(boxEntrySize)));

	// Written: a slot moved to box 17's last and the current box 17.
	s->boxes[formats::boxCount * formats::boxSlots - 1] = boxed;
	s->boxes[3 * formats::boxSlots + 2].reset();
	s->currentBox = 17;
	// Box 2's name and wallpaper, read from block 1 + 0x11EE4 + 2 × 0x28 and + 0x121B4 + 2, written back.
	s->boxNames[2] = {0x12B, 0x12C, 0xFFFF};
	s->wallpapers[2] = 7;
	auto out = formats::writeSave(c, *s);
	PT_CHECK(out.has_value());
	if (!out)
		return;
	auto r = formats::readSave(*out);
	PT_CHECK(r && r->boxNames[2][1] == 0x12C && r->boxNames[2][2] == 0xFFFF && r->wallpapers[2] == 7 &&
	         r->wallpapers[3] == 0);
	PT_CHECK(out->at(saveBlockOffset[1] + formats::boxNamesAt + 2 * 0x28) == 0x2B &&
	         out->at(saveBlockOffset[1] + formats::boxWallpapersAt + 2) == 7);
	PT_CHECK(r && r->half == 0 && r->currentBox == 17 && !r->boxes[3 * formats::boxSlots + 2] &&
	         r->boxes.back() && r->boxes.back()->personality == 0x01020304);
	// A vacated slot holds the blank entry, as the game's empty slots do; so do the party's past its count.
	const auto blank = formats::writeBoxMember(formats::PartyMember{});
	PT_CHECK(std::ranges::equal(std::span(*out).subspan(saveBlockOffset[1] + boxesAt + 3 * boxStride + 2 * boxEntrySize, boxEntrySize), blank));
	PT_CHECK(blank[0] == 0 && blank[6] == 0 && blank[0x0A] != 0);
	const auto blankParty = formats::writePartyMember(formats::PartyMember{});
	PT_CHECK(std::ranges::equal(std::span(*out).subspan(0xA0 + 2 * formats::partyEntrySize, formats::partyEntrySize), blankParty));
	formats::Save bad = *s;
	bad.currentBox = formats::boxCount;
	PT_CHECK(!formats::writeSave(c, bad));
	bad = *s;
	bad.boxes.pop_back();
	PT_CHECK(!formats::writeSave(c, bad));

	// A current box past the last, or a slot with a bad checksum, refuses the half.
	Blob far = c;
	test::put32(far, block1, formats::boxCount);
	seal(far, 1, 1, 1);
	PT_CHECK(!formats::readSave(far));
	Blob broken = c;
	broken[slotAt(3, 2) + 6] ^= 1;
	seal(broken, 1, 1, 1);
	auto b = formats::readSave(broken);
	PT_CHECK(!b && b.error().message.find("box 3") != std::string::npos);
}

void refuses() {
	for (std::size_t n : {0uz, 4uz, formats::saveChipSize - 1, formats::saveChipSize + 1,
	                      formats::saveChipSize + formats::desmumeFooterSize + 1})
		PT_CHECK(!formats::readSave(Blob(n, 0xFF)));
	PT_CHECK(!formats::readSave(Blob(formats::saveChipSize, 0xFF)));  // nothing saved
	PT_CHECK(!formats::readSave(Blob(formats::saveChipSize, 0)));
	std::size_t up = saveHalfSize, foot0 = up + saveBlockSize[0] - saveFooterSize;
	auto refusedAfter = [](auto change) {
		Blob c = chip();
		change(c);
		return !formats::readSave(c).has_value();
	};
	PT_CHECK(refusedAfter([&](Blob &c) { c[up + 0x7C] ^= 1; }));  // data changed, CRC not
	PT_CHECK(refusedAfter([&](Blob &c) { c[foot0 + 18] ^= 1; }));  // CRC changed
	PT_CHECK(refusedAfter([&](Blob &c) { c[foot0 + 12] ^= 1; }));  // magic
	PT_CHECK(refusedAfter([&](Blob &c) { test::put32(c, foot0 + 8, 0xCF2B); }));
	PT_CHECK(refusedAfter([&](Blob &c) { test::put16(c, foot0 + 16, 1); }));
	PT_CHECK(refusedAfter([&](Blob &c) { c[up + saveBlockOffset[1] + 5] ^= 1; }));  // block 1's CRC
	PT_CHECK(refusedAfter([&](Blob &c) {
		test::put32(c, up + 0x9C, 7);
		seal(c, 1, 0, 1);
	}));
	PT_CHECK(refusedAfter([&](Blob &c) {
		c[up + 0xA0 + 8] ^= 1;  // a party entry's sections no longer sum to its checksum
		seal(c, 1, 0, 1);
	}));
	// A party entry alone.
	Blob e = entry(5, 7);
	PT_CHECK(formats::readPartyMember(e).has_value());
	for (std::size_t n : {0uz, 8uz, entrySize - 1})
		PT_CHECK(!formats::readPartyMember(Blob(e.begin(), e.begin() + static_cast<std::ptrdiff_t>(n))));
	Blob longer = e;
	longer.push_back(0);
	PT_CHECK(!formats::readPartyMember(longer));
	e[6] ^= 1;
	PT_CHECK(!formats::readPartyMember(e));
	PT_CHECK(!formats::readSaveFooter(Blob(saveBlockSize[0], 0), 2));
	PT_CHECK(!formats::readSaveFooter(Blob(saveBlockSize[0] - 1, 0), 0));
}

void playersSave() {
	const char *path = std::getenv("PT_SAVE");
	if (path == nullptr)
		return;
	std::ifstream in(path, std::ios::binary);
	PT_CHECK(in.good());
	if (!in) {
		std::fprintf(stderr, "save_test: cannot open PT_SAVE %s\n", path);
		return;
	}
	Blob data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	auto s = formats::readSave(data);
	PT_CHECK(s.has_value());
	if (!s) {
		std::fprintf(stderr, "save_test: %s\n", s.error().message.c_str());
		return;
	}
	std::size_t set = 0;
	for (std::uint16_t n = 0; n < 8 * formats::savedFlagBytes; ++n)
		set += s->flag(n).value_or(false);
	std::printf("save_test: player's save: half %zu, zone %u, tile (%u, %u), party of %zu, %zu flags set\n", s->half,
	            s->zone, s->x, s->y, s->party.size(), set);
	for (std::size_t p = 0; p < formats::pocketCount; ++p)
		for (const auto &slot : s->pockets[p])
			std::printf("save_test: pocket %zu: item %u x%u\n", p, slot.item, slot.count);
}

}  // namespace

// Sections A-D laid out in each of the 24 orders a personality value picks (saves.md, "Party entry").
void sectionOrders() {
	const char *orders[24] = {"ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC", "BCAD", "BCDA", "BDAC", "BDCA",
	                          "CABD", "CADB", "CBAD", "CBDA", "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"};
	for (std::uint32_t k = 0; k < 32; ++k) {
		const std::uint32_t personality = 0x80000123u | k << 13;
		Blob e(entrySize, 0);
		test::put32(e, 0, personality);
		const char *order = orders[k % 24];
		for (std::size_t slot = 0; slot < 4; ++slot) {
			const std::size_t at = 8 + 32 * slot;
			const char which = order[slot];
			test::put16(e, at + 30, static_cast<std::uint32_t>(0x7700 + which));  // a mark in every section
			if (which == 'A') {
				test::put16(e, at, 387);
				test::put16(e, at + 4, 0x7175);  // the trainer id
				test::put16(e, at + 6, 0xC8CE);
				test::put16(e, at + 8, 204);  // experience
				e[at + 0x13] = 2;           // speed's effort value
			}
			if (which == 'C') {
				test::put16(e, at, 0x13E);  // the name, one letter
				test::put16(e, at + 2, 0xFFFF);
			}
			if (which == 'B') {
				test::put16(e, at, 33);
				test::put16(e, at + 2, 110);
				e[at + 8] = 35;
				e[at + 9] = 40;
			}
		}
		std::uint32_t sum = 0;
		for (std::size_t i = 0; i < 0x80; i += 2)
			sum += static_cast<std::uint32_t>(e[8 + i] | e[9 + i] << 8);
		test::put16(e, 6, sum & 0xFFFF);
		crypt(e, 8, 0x80, sum & 0xFFFF);
		crypt(e, 0x88, 0x64, personality);
		auto m = formats::readPartyMember(e);
		PT_CHECK(m && m->species() == 387 && m->move(0) == 33 && m->move(1) == 110 && m->move(2) == 0 &&
		         m->pp(0) == 35 && m->pp(1) == 40);
		PT_CHECK(m && m->trainerId() == 0xC8CE7175 && m->experience() == 204 && m->effort(3) == 2 &&
		         m->nickname()[0] == 0x13E && m->nickname()[1] == 0xFFFF);
		for (std::size_t which = 0; m && which < 4; ++which)
			PT_CHECK(m->section(which)[30] == static_cast<std::uint8_t>('A' + which));
	}
}

// Block 0 alone, as the game's memory holds it: the trainer card's sources among its fields; a short block is refused.
void blockZero() {
	Blob b(formats::saveBlockSize[0] - formats::saveFooterSize);
	test::put32(b, 0x7C, 3500);
	b[0x81] = 2;
	test::put32(b, 0x34, 820584273);
	test::put32(b, 0x3C, 1005167133);
	test::put32(b, 0x40, 1);
	b[0x5B88] = 140;
	b[0x5B88 + 0x620 - 1] = 0xAB;
	b[0x61B0 + 0x1BB] = 0x12;
	test::put16(b, 0x68E0 + 8, 100);
	test::put32(b, 0x3CE8, 50);
	test::put16(b, 0x68E0 + 2 * 0x63, 777);  // the Frontier's last u16 record
	b[0x4470] = 9;
	b[0x4470 + 199] = 4;
	b[0x6374] = 5;                    // a seal 5 on capsule 0
	b[0x6374 + 0x120 + 4] = 7;        // 7 of seal 5 in the case
	test::put16(b, 0x7234, 1234);     // Battle Points
	test::put16(b, 0x723C, 0x2001);   // 480's bits
	b[0x74BB] = 9;                    // 484's byte
	b[0x7EFC] = 3;                    // the Hall's bits
	test::put32(b, 0x4E38, 0x90000003);  // accessory 0 has 3, accessory 7 has 9
	b[0x4E38 + 0x28] = 0x12;
	b[0x4E38 + 0x28 + 17] = 1;
	b[0x4E38 + 0x20 + 1] = 0x02;  // accessory 70 owned: bit 9
	test::put32(b, 0x4644, 0x2345);              // section 14's record 0 in use
	test::put32(b, 0x4644 + 0x74 * 10, 0x2345);  // and its last, 10
	test::put32(b, 0x4644 + 0x74 * 3, 0x2344);   // not the mark
	test::put32(b, 0x4B40 + 0x98 * 4, 0x2345);   // its last photo, 4
	test::put32(b, 0x27C4, 9);                   // section 10's special slot: tag 9
	b[0x27C4 + 0x23] = 7;
	for (std::size_t i = 0; i < 100; ++i) {
		b[0x52E8 + 8 * i] = i < 97 ? 0x1E : 0x01;  // the Poffin case: 3 slots in use
	}
	b[0x20C4 + 14 * 2] = 9;  // berry patch 2's berry
	auto s = formats::readBlockZero(b);
	PT_CHECK(s && s->money == 3500 && s->region == 2 && s->started == 820584273);
	PT_CHECK(s && s->fameEntered == (std::uint64_t{1} << 32 | 1005167133));
	PT_CHECK(s && s->cardCase[0] == 140 && s->cardCase.back() == 0xAB && s->records.back() == 0x12);
	PT_CHECK(s && s->starValues[4] == 100 && s->starWord == 50);
	PT_CHECK(s && s->frontier[4] == 100 && s->frontier[0x63] == 777);
	PT_CHECK(s && s->store.front() == 9 && s->store.back() == 4 && s->store[1] == 0);
	PT_CHECK(s && s->capsules[0] == 5 && s->sealCounts[4] == 7 && s->sealCounts[3] == 0 && s->battlePoints == 1234);
	PT_CHECK(s && s->frontierMarks == 0x2001 && s->frontierByte == 9 && s->hallBits == 3);
	PT_CHECK(s && s->accessories[0] == 3 && s->accessories[7] == 9 && s->accessories[1] == 0);
	PT_CHECK(s && s->accessories[70] == 1 && s->accessories[69] == 0 && s->accessories[99] == 0);
	PT_CHECK(s && s->backdrops[0] == 0x12 && s->backdrops[17] == 1);
	PT_CHECK(s && s->usedRecords == (1u | 1u << 10) && s->usedPhotos == 1u << 4);
	PT_CHECK(s && s->specialSlot[0] == 9 && s->specialSlot[1] == 0 && s->specialSlot.back() == 7);
	PT_CHECK(s && s->poffins == 3 && s->patchRecords[14 * 2] == 9 && s->patchRecords[0] == 0);
	b.pop_back();
	PT_CHECK(!formats::readBlockZero(b));
}

// A Hall of Fame copy of `count` entries ever made at `at`, its footer's counter `counter` (saves.md, The Hall of Fame).
void putFame(Blob &chip, std::size_t at, std::uint32_t count, std::uint32_t counter, std::uint32_t ring = 3) {
	test::put32(chip, at + 0x2AA8, ring);
	test::put32(chip, at + 0x2AAC, count);
	const std::size_t footer = at + formats::fameBytes;
	test::put32(chip, footer, formats::saveFooterMagic);
	test::put32(chip, footer + 4, counter);
	test::put32(chip, footer + 8, formats::fameBytes);
	test::put16(chip, footer + 12, 0);
	test::put16(chip, footer + 14, formats::saveCrc16(rom::Bytes(chip).subspan(at, formats::fameBytes + 14)));
}

// Extra block 1's copy `i` with key `key`, footer counter `counter` and `cells` (column, cell) set (saves.md).
void putHall(Blob &chip, std::size_t i, std::uint32_t key, std::uint32_t counter,
			 std::initializer_list<std::pair<std::size_t, std::size_t>> cells) {
	const std::size_t at = formats::hallAt[i], footer = at + formats::hallBytes;
	std::fill_n(chip.begin() + static_cast<std::ptrdiff_t>(at), formats::hallBytes, 0);
	test::put32(chip, at, key);
	for (const auto &[column, cell] : cells)
		test::put16(chip, at + formats::hallColumnsAt[column] + 2 * cell, 1);
	test::put32(chip, footer, formats::saveFooterMagic);
	test::put32(chip, footer + 4, counter);
	test::put32(chip, footer + 8, formats::hallBytes);
	test::put16(chip, footer + 12, 1);
	test::put16(chip, footer + 14, formats::saveCrc16(rom::Bytes(chip).subspan(at, formats::hallBytes + 14)));
}

// The species with a cell not 0 in the newer copy whose key is section 10's; 0 with none; a short chip refused.
void hallSpecies() {
	Blob chip(formats::saveChipSize, 0), block0(0x3000, 0);
	test::put32(block0, 0x2820, 0x11);
	test::put32(block0, 0x2834, 0x22);
	PT_CHECK(formats::readHallSpecies(chip, block0) == 0);
	putHall(chip, 0, 0x11, 1, {{0, 0}, {1, 0}, {2, 492}, {0, 493}});  // species 1 and 493; cell 493 is no species'
	PT_CHECK(formats::readHallSpecies(chip, block0) == 2);
	putHall(chip, 1, 0x22, 2, {{1, 24}});
	PT_CHECK(formats::readHallSpecies(chip, block0) == 1);
	putHall(chip, 1, 0x23, 2, {{1, 24}});  // B's key is not section 10's
	PT_CHECK(formats::readHallSpecies(chip, block0) == 2);
	chip[formats::hallAt[0] + 8] ^= 1;  // A's CRC no longer holds
	PT_CHECK(formats::readHallSpecies(chip, block0) == 0);
	PT_CHECK(!formats::readHallSpecies(Blob(formats::hallAt[1], 0), block0));
	PT_CHECK(!formats::readHallSpecies(chip, Blob(0x2830, 0)));
}

// The newer valid copy's count, 0 with none valid; a short chip and a ring past 30 are refused.
void fameEntries() {
	Blob chip(formats::saveChipSize, 0);
	PT_CHECK(formats::readFameEntries(chip) == 0u);
	putFame(chip, formats::fameAt[0], 7, 1);
	PT_CHECK(formats::readFameEntries(chip) == 7u);
	putFame(chip, formats::fameAt[1], 9, 2);
	PT_CHECK(formats::readFameEntries(chip) == 9u);
	putFame(chip, formats::fameAt[0], 7, 0);  // 0 comes after 0xFFFFFFFF
	putFame(chip, formats::fameAt[1], 9, 0xFFFFFFFF);
	PT_CHECK(formats::readFameEntries(chip) == 7u);
	putFame(chip, formats::fameAt[1], 9, 0);  // a tie keeps copy A
	PT_CHECK(formats::readFameEntries(chip) == 7u);
	chip[formats::fameAt[0] + 5] ^= 1;  // A's CRC no longer holds
	PT_CHECK(formats::readFameEntries(chip) == 9u);
	putFame(chip, formats::fameAt[1], 9, 0, formats::fameEntryCount);
	PT_CHECK(!formats::readFameEntries(chip));
	chip.resize(formats::fameAt[1] + formats::fameBytes + formats::fameFooterSize - 1);
	PT_CHECK(!formats::readFameEntries(chip));
}

// A party member for the Hall of Fame: personality 0 keeps sections A-D in order (saves.md, Party entry).
formats::PartyMember fameMon(std::uint16_t species, std::uint8_t level, bool egg = false) {
	formats::PartyMember m;
	m.section(0)[0] = static_cast<std::uint8_t>(species);
	m.section(0)[1] = static_cast<std::uint8_t>(species >> 8);
	m.section(0)[4] = 0x34;  // trainer id 0x1234
	m.section(0)[5] = 0x12;
	m.section(1)[0] = 33;  // move 0
	m.section(1)[0x13] = egg ? 0x40 : 0;
	m.section(2)[0] = 0x2B;  // nickname, first code
	m.section(3)[0] = 0x2C;  // trainer's name, first code
	m.battle[4] = level;
	return m;
}

// The game clear's entry (formats::addFameEntry; tools/harness/script_fame_write.py).
void fameEntryAdded() {
	using formats::fameAt, formats::fameBytes, formats::fameEntryBytes;
	const auto at32 = [](const Blob &c, std::size_t at) { return rom::le32(rom::Bytes(c), at); };
	const auto at16 = [](const Blob &c, std::size_t at) { return rom::le16(rom::Bytes(c), at); };
	const std::vector<formats::PartyMember> party{fameMon(387, 5), fameMon(390, 11, true), fameMon(390, 7)};
	const formats::FameDate date{26, 12, 11};
	// No copy: a cleared block; entry 0 holds 387 and 390, the egg left out, then the date; both copies hold.
	Blob chip(formats::saveChipSize, 0);
	PT_CHECK(formats::addFameEntry(chip, party, date, false).has_value());
	for (const std::size_t copy : fameAt) {
		PT_CHECK(at16(chip, copy) == 387 && chip[copy + 2] == 5 && at32(chip, copy + 8) == 0x1234);
		PT_CHECK(at16(chip, copy + 0xC) == 0x2B && at16(chip, copy + 0x22) == 0x2C && at16(chip, copy + 0x32) == 33);
		PT_CHECK(at16(chip, copy + 0x3C) == 390 && chip[copy + 0x3E] == 7 && at16(chip, copy + 0x78) == 0);
		PT_CHECK(at16(chip, copy + 0x168) == 26 && chip[copy + 0x16A] == 12 && chip[copy + 0x16B] == 11);
		PT_CHECK(at32(chip, copy + 0x2AA8) == 1 && at32(chip, copy + 0x2AAC) == 1);
		PT_CHECK(at32(chip, copy + fameBytes + 4) == 1);
	}
	PT_CHECK(formats::readFameEntries(chip) == 1u);
	// A second clear goes into entry 1, the counter one more.
	PT_CHECK(formats::addFameEntry(chip, party, date, false).has_value());
	PT_CHECK(at16(chip, fameAt[1] + fameEntryBytes) == 387 && at32(chip, fameAt[1] + fameBytes + 4) == 2);
	PT_CHECK(formats::readFameEntries(chip) == 2u);
	// A full ring: position 29 is written and wraps to 0, the oldest entry next.
	Blob full(formats::saveChipSize, 0);
	putFame(full, fameAt[0], 40, 4, 29);
	PT_CHECK(formats::addFameEntry(full, party, date, false).has_value());
	PT_CHECK(at16(full, fameAt[0] + fameEntryBytes * 29) == 387 && at32(full, fameAt[0] + 0x2AA8) == 0);
	PT_CHECK(at32(full, fameAt[1] + 0x2AAC) == 41 && at32(full, fameAt[1] + fameBytes + 4) == 5);
	// A corrupt copy B: copy A loads, and both are written from it.
	Blob torn(formats::saveChipSize, 0);
	putFame(torn, fameAt[0], 7, 3);
	putFame(torn, fameAt[1], 9, 8);
	torn[fameAt[1] + 5] ^= 1;
	PT_CHECK(formats::addFameEntry(torn, party, date, false).has_value());
	PT_CHECK(at32(torn, fameAt[1] + 0x2AAC) == 8 && at32(torn, fameAt[1] + fameBytes + 4) == 4);
	PT_CHECK(formats::readFameEntries(torn) == 8u);
	// A first clear clears the loaded block, but keeps its counter.
	Blob first(formats::saveChipSize, 0);
	putFame(first, fameAt[0], 7, 3);
	PT_CHECK(formats::addFameEntry(first, party, date, true).has_value());
	PT_CHECK(at32(first, fameAt[0] + 0x2AA8) == 1 && formats::readFameEntries(first) == 1u);
	PT_CHECK(at32(first, fameAt[0] + fameBytes + 4) == 4 && at16(first, fameAt[0] + fameEntryBytes * 3) == 0);
	// At the count's cap nothing is added; the copies are still written.
	Blob capped(formats::saveChipSize, 0);
	putFame(capped, fameAt[0], 9999, 3);
	PT_CHECK(formats::addFameEntry(capped, party, date, false).has_value());
	PT_CHECK(formats::readFameEntries(capped) == 9999u && at16(capped, fameAt[1] + fameEntryBytes * 3) == 0);
	PT_CHECK(at32(capped, fameAt[1] + fameBytes + 4) == 4);
	// A ring past 29 and a short chip are refused.
	Blob broken(formats::saveChipSize, 0);
	putFame(broken, fameAt[0], 7, 3, formats::fameEntryCount);
	PT_CHECK(!formats::addFameEntry(broken, party, date, false));
	Blob shortChip(fameAt[1], 0);
	PT_CHECK(!formats::addFameEntry(shortChip, party, date, false));
}

int main() {
	crc();
	fameEntries();
	hallSpecies();
	fameEntryAdded();
	sectionOrders();
	readsBack();
	picksTheNewerHalf();
	extraSaveBit();
	eggWaitingWord();
	unownList();
	memberForm();
	writes();
	boxes();
	refuses();
	playersSave();
	blockZero();
	return test::finish("save_test");
}
