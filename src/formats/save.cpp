#include "formats/save.h"

#include <algorithm>
#include <bit>
#include <format>
#include <string>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16, rom::le32;

// Block 0 (docs/re/saves.md).
constexpr std::size_t coinsAt = 0x88;  // section 1 + 0x24 (section 1 starts at block 0 + 0x64)
// Section 0 + 0x48, the byte 684 sets (script-commands/600-699.md, Command 684).
constexpr std::size_t giftPhraseAt = 0x48;
// Block 1's byte of the wallpapers 585's phrases unlocked, a bit each (script-commands/500-599.md, Command 585).
constexpr std::size_t phraseWallpapersAt = 0x121C6;
// Section 17's records: the names at + 0 and + 0x10, the gender at + 0x20, the byte at + 0x21, the id at + 0x24 and
// the word at + 0x28.
constexpr std::size_t groupsAt = 0x5610, groupRecordBytes = 0x2C, groupLeaderAt = 0x10, groupGenderAt = 0x20,
					  groupVersionAt = 0x21, groupIdAt = 0x24, groupWordAt = 0x28;
constexpr std::size_t nameAt = 0x68, trainerIdAt = 0x78, moneyAt = 0x7C, genderAt = 0x80, badgesAt = 0x82, lookAt = 0x83;
constexpr std::size_t playTimeAt = 0x8A;  // hours u16, minutes, seconds (docs/re/saves.md)
constexpr std::size_t unownSeenAt = 0x1434;  // section 7 (block 0 + 0x1328) + 0x10C
constexpr std::size_t dexCaughtAt = 0x132C, dexSeenAt = 0x136C, dexGivenAt = 0x1642, dexNationalAt = 0x1643,
					  dexGendersAt = 0x1640, dexLanguagesAt = 0x1641;
constexpr std::size_t optionsAt = 0x64, regionAt = 0x81, startedAt = 0x34, fameEnteredAt = 0x3C, cardCaseAt = 0x5B88, recordsAt = 0x61B0,
                      starValuesAt = 0x68E0, starWordAt = 0x3CE8, storeAt = 0x4470,
                      storeSecondAt = 0x4538, storeThirdAt = 0x45B0, storeThirdPairsAt = 0x45D8;
// Section 29 (block 0 + 0x9BF8) + 0x40: the friend entries, and the bits of an entry's first u32 that say it is in use.
constexpr std::size_t friendsAt = 0x9C38, friendEntries = 32, friendEntryBytes = 12;
constexpr std::uint32_t friendInUse = 0x1800;
constexpr std::size_t birthdayAt = 0xE, clockAt = 0x10, clockReadingAt = 0x14, clockDaysAt = 0x30;
constexpr std::size_t poffinCaseAt = 0x52E8;
constexpr std::size_t capsulesAt = 0x6374, sealCountsAt = capsulesAt + kCapsuleBytes, battlePointsAt = 0x7234;
// Section 23 starts at starValuesAt (script-commands/400-499.md, Commands 480, 484, 709 and 721).
constexpr std::size_t frontierMarksAt = starValuesAt + 0x95C, frontierByteAt = starValuesAt + 0xBDB,
					  factoryBitsAt = starValuesAt + 0x1618, hallBitsAt = starValuesAt + 0x161C,
					  castleBitsAt = starValuesAt + 0x1620, arcadeBitsAt = starValuesAt + 0x1624;
constexpr std::size_t fashionAt = 0x4E38, backdropsAt = fashionAt + 0x28;
constexpr std::size_t accessoriesPerWord = 8, accessoryBits = 4, ownedAccessoriesAt = fashionAt + 0x20;
constexpr std::size_t profileFlagsAt = 0x85;  // the profile's byte + 0x1D
constexpr std::uint8_t profileMarkBit = 0x02, clearMarkBit = 0x01;
constexpr std::size_t respawnAt = 0x12E8;  // where a lost battle wakes the player (docs/re/saves.md)
constexpr std::size_t eggStepsAt = 0x1830;
// Save block 0x1F starts at block 0 + 0xB4C0 (the game's table of blocks, read in RAM); its first gift slot at + 0x100
// holds a u16 type and u16 flags, then the data (script-commands/500-599.md, Command 574).
constexpr std::size_t giftTypeAt = 0xB5C0, giftDataAt = 0xB5C4;  // the egg cycle's steps, section 8 + 0x1DC (field-movement.md, Egg cycles)
constexpr std::size_t extraSaveAt = 0x2811;  // section 10 + 0x74D, its bit 0 read by 727 (docs/re/saves.md)
constexpr std::uint8_t extraSaveBit = 0x01;
// The phrase 782 edits, section 10 + 0x754: four u16s; section 34's two u32s of unlocked words (field-menus.md, The
// phrase screen).
constexpr std::size_t phraseAt = 0x2818, phraseUnlocksAt = 0xCEB0;
// Section 14's records and photos, and the u32 that marks one in use (script-commands/300-399.md, Commands 302 and
// 303); section 10's special slot (script-commands/700-799.md, Command 754).
constexpr std::size_t recordsInUseAt = 0x4644, recordInUseBytes = 0x74, recordsInUse = 11, giftBlockAt = 0x4684;
constexpr std::size_t photosInUseAt = recordsInUseAt + 0x4FC, photoInUseBytes = 0x98, photosInUse = 5;
constexpr std::uint32_t inUseMark = 0x2345;
constexpr std::size_t specialSlotAt = 0x27C4;
constexpr std::size_t partyCountAt = 0x9C, partyAt = 0xA0, rivalNameAt = 0x27E8;
// The stone's word, section 10 + 0x734 (script-commands/600-699.md, Commands 625 and 626).
constexpr std::size_t stoneWordAt = 0x27F8;
constexpr std::size_t variablesAt = 0xDAC, flagsAt = variablesAt + 2 * savedVariableCount;
// The zone the game continues in, and the player's record: its facing byte and its tile (docs/re/saves.md).
constexpr std::size_t previousZoneAt = 0x12A8, bikeGearAt = 0x130C, registeredAt = 0xDA0, zoneByteAt = 0x12EA;
// Section 6's record 3, five words.
constexpr std::size_t returnPointAt = 0x12BC, kRecordWord = 4;
constexpr std::size_t zoneAt = 0x1280, locationXAt = 0x1288, locationYAt = 0x128C, facingAt = 0x2865, startXAt = 0x287E, startYAt = 0x2882;
// Section 11, the map's people (saves.md, The map's people): 64 records of 0x50 from 0x2858, saved from the field;
// CONTINUE makes the player of the first record of kind 1 and fails with none. Record 0 is the player's.
constexpr std::size_t peopleAt = 0x2858;
constexpr std::uint32_t kPersonInUse = 1;  // bit 0 of a record's status word
// The player's record as the game's first save in the new game's bedroom holds it: its status word, id 0xFF, kind 1,
// the bytes at + 0x0A and + 0x0B, and the u16s at + 0x10 and + 0x12; its tile at + 0x20 and + 0x24, as at + 0x26 and
// + 0x2A (tools/harness/save_new_game_load.py).
constexpr std::uint32_t kPlayerStatus = 0x2000E431;
constexpr std::uint8_t kPlayerId = 0xFF, kPlayerKind = 1, kPlayerByteA = 0xFF, kPlayerByteB = 0xFF;
constexpr std::uint16_t kPlayerWord10 = 1, kPlayerWord12 = 0xC6;
constexpr std::size_t personIdAt = 0x08, personKindAt = 0x09, personByteAAt = 0x0A, personByteBAt = 0x0B,
					  personWord10At = 0x10, personWord12At = 0x12, personFirstXAt = 0x20, personFirstZAt = 0x24;
constexpr std::size_t partyMax = 6;
constexpr std::size_t sectionsAt = 0x08, sectionsSize = 0x80, battleAt = 0x88;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

// The game's LCG (docs/re/rng.md); each u16 is XORed with the high half of the next state.
void decrypt(Bytes in, std::uint32_t seed, std::uint8_t *out) {
	std::uint32_t x = seed;
	for (std::size_t i = 0; i + 1 < in.size(); i += 2) {
		x = x * 0x41C64E6Du + 0x6073u;
		auto v = static_cast<std::uint16_t>(le16(in, i) ^ (x >> 16));
		out[i] = static_cast<std::uint8_t>(v);
		out[i + 1] = static_cast<std::uint8_t>(v >> 8);
	}
}

void put16(std::uint8_t *at, std::uint32_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

void put32(std::uint8_t *at, std::uint32_t v) {
	put16(at, v & 0xFFFF);
	put16(at + 2, v >> 16);
}

// Both blocks of `half` whole, or the reason one is not valid.
Result<std::array<SaveFooter, 2>> readHalf(Bytes chip, std::size_t half) {
	std::array<SaveFooter, 2> footers;
	for (std::size_t id = 0; id < 2; ++id) {
		auto f = readSaveFooter(chip.subspan(half * saveHalfSize + saveBlockOffset[id], saveBlockSize[id]), id);
		if (!f)
			return fail(std::format("half {}: {}", half, f.error().message));
		footers[id] = *f;
	}
	return footers;
}

// Block 0's fields, from its bytes without the footer.
Result<void> readBlockInto(Bytes b, Save &s) {
	if (b.size() < saveBlockSize[0] - saveFooterSize)
		return fail(std::format("save: block 0 of {:#x} bytes, not {:#x}", b.size(), saveBlockSize[0] - saveFooterSize));
	for (std::size_t i = 0; i < s.name.size(); ++i)
		s.name[i] = le16(b, nameAt + 2 * i);
	s.trainerId = le32(b, trainerIdAt);
	s.money = le32(b, moneyAt);
	s.coins = le16(b, coinsAt);
	s.gender = b[genderAt];
	s.badges = b[badgesAt];
	s.look = b[lookAt];
	s.respawn = le16(b, respawnAt);
	s.eggSteps = b[eggStepsAt];
	if (auto read = readDayCare(b, s); !read)
		return std::unexpected(read.error());
	if (auto read = readDaily(b, s).and_then([&] { return readWatch(b, s); }); !read)
		return std::unexpected(read.error());
	s.giftType = le16(b, giftTypeAt);
	s.giftItem = le16(b, giftDataAt);
	s.extraSaveMade = (b[extraSaveAt] & extraSaveBit) != 0;
	s.playHours = le16(b, playTimeAt);
	s.playMinutes = b[playTimeAt + 2];
	s.playSeconds = b[playTimeAt + 3];
	std::copy_n(b.begin() + dexCaughtAt, dexBytes, s.dexCaught.begin());
	std::copy_n(b.begin() + dexSeenAt, dexBytes, s.dexSeen.begin());
	std::copy_n(b.begin() + unownSeenAt, unownForms, s.unownSeen.begin());
	s.dexGiven = b[dexGivenAt];
	s.dexGenders = b[dexGendersAt];
	s.giftPhrase = b[giftPhraseAt];
	s.birthday = {b[birthdayAt], b[birthdayAt + 1]};
	for (std::size_t r = 0; r < groupRecords; ++r) {
		const std::size_t at = groupsAt + groupRecordBytes * r;
		GroupRecord &g = s.groups[r];
		for (std::size_t i = 0; i < groupNameLength; ++i) {
			g.group[i] = le16(b, at + 2 * i);
			g.leader[i] = le16(b, at + groupLeaderAt + 2 * i);
		}
		g.gender = b[at + groupGenderAt];
		g.version = b[at + groupVersionAt];
		g.id = le32(b, at + groupIdAt);
		g.word = le32(b, at + groupWordAt);
	}
	s.dexLanguages = b[dexLanguagesAt];
	for (std::size_t i = 0; i < s.phrase.size(); ++i) {
		s.phrase[i] = le16(b, phraseAt + 2 * i);
	}
	s.greetingsUnlocked = le32(b, phraseUnlocksAt);
	for (std::size_t x = 0; x < recordsInUse; ++x) {
		if (le32(b, recordsInUseAt + recordInUseBytes * x) == inUseMark)
			s.usedRecords = static_cast<std::uint16_t>(s.usedRecords | 1u << x);
	}
	for (std::size_t x = 0; x < photosInUse; ++x) {
		if (le32(b, photosInUseAt + photoInUseBytes * x) == inUseMark)
			s.usedPhotos = static_cast<std::uint8_t>(s.usedPhotos | 1u << x);
	}
	std::copy_n(b.begin() + specialSlotAt, specialSlotBytes, s.specialSlot.begin());
	s.trendyUnlocked = le32(b, phraseUnlocksAt + 4);
	s.dexNational = b[dexNationalAt];
	s.profileMark = (b[profileFlagsAt] & profileMarkBit) != 0;
	s.clearMark = (b[profileFlagsAt] & clearMarkBit) != 0;
	s.region = b[regionAt];
	s.options = le16(b, optionsAt);
	s.started = std::uint64_t{le32(b, startedAt + 4)} << 32 | le32(b, startedAt);
	s.fameEntered = std::uint64_t{le32(b, fameEnteredAt + 4)} << 32 | le32(b, fameEnteredAt);
	std::copy_n(b.begin() + cardCaseAt, cardCaseBytes, s.cardCase.begin());
	std::copy_n(b.begin() + recordsAt, recordsBytes, s.records.begin());
	for (std::size_t id = 0; id < kCountedAccessories; ++id) {
		const std::uint32_t word = le32(b, fashionAt + 4 * (id / accessoriesPerWord));
		s.accessories[id] = static_cast<std::uint8_t>(word >> accessoryBits * (id % accessoriesPerWord) & 0xF);
	}
	for (std::size_t id = kCountedAccessories; id < kAccessories; ++id) {
		const std::size_t bit = id - kCountedAccessories;
		s.accessories[id] = static_cast<std::uint8_t>(b[ownedAccessoriesAt + bit / 8] >> bit % 8 & 1);
	}
	std::copy_n(b.begin() + backdropsAt, kBackdrops, s.backdrops.begin());
	for (std::size_t i = 0; i < s.starValues.size(); ++i)
		s.starValues[i] = le16(b, starValuesAt + 2 * i);
	for (std::size_t i = 0; i < s.frontier.size(); ++i)
		s.frontier[i] = le16(b, starValuesAt + 2 * i);
	s.starWord = le32(b, starWordAt);
	std::copy_n(b.begin() + storeAt, kStoreBytes, s.store.begin());
	std::copy_n(b.begin() + storeSecondAt, kStoreListBytes, s.storeSecond.begin());
	std::copy_n(b.begin() + storeThirdAt, kStoreListBytes, s.storeThird.begin());
	std::copy_n(b.begin() + storeThirdPairsAt, kStoreListBytes, s.storeThirdPairs.begin());
	for (std::size_t i = 0; i < friendEntries; ++i) {
		s.friends = static_cast<std::uint8_t>(s.friends + ((le32(b, friendsAt + friendEntryBytes * i) & friendInUse) != 0));
	}
	std::copy_n(b.begin() + berries::kPatchesAt, berries::kPatchRecordBytes, s.patchRecords.begin());
	s.clock.running = le32(b, clockAt) != 0;
	for (std::size_t i = 0; i < s.clock.reading.size(); ++i) {
		s.clock.reading[i] = static_cast<std::uint8_t>(le32(b, clockReadingAt + 4 * i));
	}
	s.clock.days = le32(b, clockDaysAt);
	std::copy_n(b.begin() + poffinCaseAt, kPoffinCaseBytes, s.poffinCase.begin());
	s.poffins = poffinsIn(s.poffinCase);
	std::copy_n(b.begin() + capsulesAt, kCapsuleBytes, s.capsules.begin());
	std::copy_n(b.begin() + sealCountsAt, kSealKinds, s.sealCounts.begin());
	s.battlePoints = le16(b, battlePointsAt);
	s.frontierMarks = le16(b, frontierMarksAt);
	s.frontierByte = b[frontierByteAt];
	s.factoryBits = b[factoryBitsAt];
	s.hallBits = b[hallBitsAt];
	s.castleBits = b[castleBitsAt];
	s.arcadeBits = b[arcadeBitsAt];
	for (std::size_t i = 0; i < s.rivalName.size(); ++i)
		s.rivalName[i] = le16(b, rivalNameAt + 2 * i);
	for (std::size_t i = 0; i < s.stoneWord.size(); ++i)
		s.stoneWord[i] = le16(b, stoneWordAt + 2 * i);
	std::uint32_t count = le32(b, partyCountAt);
	if (count > partyMax)
		return fail(std::format("save: a party of {}", count));
	for (std::size_t i = 0; i < count; ++i) {
		std::size_t at = partyAt + partyEntrySize * i;
		if (!fits(b, at, partyEntrySize))
			return fail("save: the party runs past block 0");
		auto m = readPartyMember(b.subspan(at, partyEntrySize));
		if (!m)
			return fail(std::format("party member {}: {}", i, m.error().message));
		s.party.push_back(*m);
	}
	for (std::size_t p = 0; p < pocketCount; ++p) {
		const std::size_t at = bagAt + pocketAt[p];
		if (!fits(b, at, 4 * pocketSlots[p]))
			return fail(std::format("save: pocket {} runs past block 0", p));
		for (std::size_t i = 0; i < pocketSlots[p]; ++i) {
			ItemSlot slot{le16(b, at + 4 * i), le16(b, at + 4 * i + 2)};
			if (slot.item != 0)
				s.pockets[p].push_back(slot);
		}
	}
	s.zone = le32(b, zoneAt);
	s.previousZone = le32(b, previousZoneAt);
	s.zoneByte = b[zoneByteAt];
	for (std::size_t k = 0; std::uint32_t *word : {&s.returnPoint.zone, &s.returnPoint.warp, &s.returnPoint.x,
												   &s.returnPoint.z, &s.returnPoint.facing}) {
		*word = le32(b, returnPointAt + kRecordWord * k++);
	}
	s.bikeGear = le16(b, bikeGearAt);
	s.registeredItem = le32(b, registeredAt);
	s.facing = b[facingAt];
	s.x = le16(b, startXAt);
	s.y = le16(b, startYAt);
	for (std::size_t i = 0; i < s.variables.size(); ++i)
		s.variables[i] = le16(b, variablesAt + 2 * i);
	for (std::size_t i = 0; i < s.flags.size(); ++i)
		s.flags[i] = b[flagsAt + i];
	return {};
}

}  // namespace

Result<std::array<std::uint32_t, recordCount>> readRecords(Bytes section) {
	if (section.size() < recordsBytes)
		return fail(std::format("records: {} bytes, not {:#x}", section.size(), recordsBytes));
	std::array<std::uint8_t, recordsBytes> plain{};
	std::copy_n(section.begin(), recordsBytes, plain.begin());
	constexpr std::size_t from = 4, to = 0x1B8;
	decrypt(section.subspan(from, to - from), le32(section, to), plain.data() + from);
	std::uint16_t sum = 0;
	for (std::size_t i = from; i < to; ++i)
		sum = static_cast<std::uint16_t>(sum + plain[i]);
	if (sum != le16(section, to))
		return fail(std::format("records: checksum {:#x}, the bytes sum to {:#x}", le16(section, to), sum));
	const Bytes p(plain);
	std::array<std::uint32_t, recordCount> out{};
	constexpr std::size_t wide = 0x47, narrowAt = 0x11C;
	for (std::size_t id = 0; id < recordCount; ++id)
		out[id] = id < wide ? le32(p, 4 * id) : le16(p, narrowAt + 2 * (id - wide));
	return out;
}

Result<std::array<std::uint8_t, recordsBytes>> writeRecords(Bytes section, const std::array<std::uint32_t, recordCount> &records) {
	if (section.size() != recordsBytes)
		return fail(std::format("records: {} bytes, not {:#x}", section.size(), recordsBytes));
	constexpr std::size_t from = 4, to = 0x1B8, wide = 0x47, narrowAt = 0x11C;
	std::array<std::uint8_t, recordsBytes> out{};
	std::ranges::copy(section, out.begin());
	const bool blank = std::ranges::all_of(section, [](std::uint8_t b) { return b == 0; });
	if (!blank) {
		if (auto read = readRecords(section); !read)
			return std::unexpected(read.error());
		decrypt(section.subspan(from, to - from), le32(section, to), out.data() + from);
	}
	for (std::size_t id = 0; id < recordCount; ++id) {
		if (id < wide) {
			put32(out.data() + 4 * id, records[id]);
		} else if (records[id] > 0xFFFF) {
			return fail(std::format("records: record {:#x} is {}, past 16 bits", id, records[id]));
		} else {
			put16(out.data() + narrowAt + 2 * (id - wide), records[id]);
		}
	}
	std::uint16_t sum = 0;
	for (std::size_t i = from; i < to; ++i)
		sum = static_cast<std::uint16_t>(sum + out[i]);
	put16(out.data() + to, sum);
	const std::array<std::uint8_t, recordsBytes> plain = out;
	decrypt(Bytes(plain).subspan(from, to - from), le32(Bytes(out), to), out.data() + from);
	return out;
}

Result<Save> readBlockZero(Bytes block) {
	Save s;
	if (auto read = readBlockInto(block, s); !read)
		return std::unexpected(read.error());
	return s;
}

std::uint16_t saveCrc16(Bytes data) {
	std::uint32_t crc = 0xFFFF;
	for (std::uint8_t byte : data) {
		crc ^= static_cast<std::uint32_t>(byte) << 8;
		for (int bit = 0; bit < 8; ++bit)
			crc = (crc & 0x8000) != 0 ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
	}
	return static_cast<std::uint16_t>(crc);
}

namespace {

constexpr std::size_t kFameRingAt = 0x2AA8, kFameCountAt = 0x2AAC;
constexpr std::size_t kFameCounterAt = 4, kFameSizeAt = 8, kFameIdAt = 12, kFameCrcAt = 14;

// The Hall of Fame copy the game loads: where it starts and its footer's counter, or none when neither holds.
struct FameCopy {
	std::size_t at;
	std::uint32_t counter;
};

Result<std::optional<FameCopy>> loadedFameCopy(Bytes chip) {
	if (chip.size() < fameAt[1] + fameBytes + fameFooterSize)
		return fail(std::format("save: {:#x} bytes hold no second Hall of Fame copy", chip.size()));
	// A copy's counter, when its footer and CRC hold.
	const auto valid = [&](std::size_t at) -> std::optional<std::uint32_t> {
		const Bytes copy = chip.subspan(at, fameBytes + fameFooterSize);
		const std::size_t footer = fameBytes;
		if (le32(copy, footer) != saveFooterMagic || le32(copy, footer + kFameSizeAt) != fameBytes ||
			le16(copy, footer + kFameIdAt) != 0 ||
			saveCrc16(copy.first(footer + kFameCrcAt)) != le16(copy, footer + kFameCrcAt))
			return std::nullopt;
		return le32(copy, footer + kFameCounterAt);
	};
	const auto a = valid(fameAt[0]), b = valid(fameAt[1]);
	if (!a && !b)
		return std::optional<FameCopy>{};
	// The higher counter wins, counted round as the game counts (0 after 0xFFFFFFFF); a tie keeps copy A.
	if (b && (!a || static_cast<std::int32_t>(*b - *a) > 0))
		return std::optional<FameCopy>{FameCopy{fameAt[1], *b}};
	return std::optional<FameCopy>{FameCopy{fameAt[0], *a}};
}

}  // namespace

Result<std::uint32_t> readFameEntries(Bytes chip) {
	auto copy = loadedFameCopy(chip);
	if (!copy)
		return std::unexpected(copy.error());
	if (!*copy)
		return std::uint32_t{0};
	const Bytes block = chip.subspan((*copy)->at, fameBytes);
	if (const std::uint32_t ring = le32(block, kFameRingAt); ring >= fameEntryCount)
		return fail(std::format("save: the Hall of Fame's ring at {}, past its {} entries", ring, fameEntryCount));
	return le32(block, kFameCountAt);
}

FameMember fameMember(const PartyMember &m) {
	constexpr std::size_t kFormAt = 0x18, kFormShift = 3, kTrainerNameLength = 8;
	FameMember f;
	f.species = m.species();
	f.level = m.level();
	f.form = static_cast<std::uint8_t>(m.section(1)[kFormAt] >> kFormShift);
	f.personality = m.personality;
	f.trainerId = m.trainerId();
	f.nickname = m.nickname();
	const auto &d = m.section(3);
	for (std::size_t i = 0; i < kTrainerNameLength; ++i)
		f.trainerName[i] = static_cast<std::uint16_t>(d[2 * i] | d[2 * i + 1] << 8);
	for (std::size_t i = 0; i < f.moves.size(); ++i)
		f.moves[i] = m.move(i);
	return f;
}

Result<void> addFameEntry(std::span<std::uint8_t> chip, std::span<const PartyMember> party, FameDate date,
                          bool firstClear) {
	constexpr std::size_t kRecordBytes = 0x3C, kRecords = 6, kNicknameAt = 0xC, kTrainerNameAt = 0x22,
	                      kMovesAt = 0x32, kYearAt = 0x168, kMonthAt = 0x16A, kDayAt = 0x16B;
	constexpr std::uint32_t kCountCap = 9999;
	auto copy = loadedFameCopy(chip);
	if (!copy)
		return std::unexpected(copy.error());
	std::vector<std::uint8_t> block(fameBytes, 0);
	if (*copy && !firstClear) {
		const auto from = chip.subspan((*copy)->at, fameBytes);
		std::copy(from.begin(), from.end(), block.begin());
	}
	const std::uint32_t ring = le32(block, kFameRingAt), count = le32(block, kFameCountAt);
	if (ring >= fameEntryCount)
		return fail(std::format("save: the Hall of Fame's ring at {}, past its {} entries", ring, fameEntryCount));
	if (count < kCountCap) {
		std::uint8_t *entry = block.data() + fameEntryBytes * ring;
		std::fill(entry, entry + kRecordBytes * kRecords, std::uint8_t{0});
		std::size_t record = 0;
		for (const PartyMember &m : party) {
			if (m.egg() || record == kRecords)
				continue;
			const FameMember f = fameMember(m);
			std::uint8_t *r = entry + kRecordBytes * record++;
			put16(r, f.species);
			r[2] = f.level;
			r[3] = f.form;
			put32(r + 4, f.personality);
			put32(r + 8, f.trainerId);
			for (std::size_t i = 0; i < f.nickname.size(); ++i)
				put16(r + kNicknameAt + 2 * i, f.nickname[i]);
			for (std::size_t i = 0; i < f.trainerName.size(); ++i)
				put16(r + kTrainerNameAt + 2 * i, f.trainerName[i]);
			for (std::size_t i = 0; i < f.moves.size(); ++i)
				put16(r + kMovesAt + 2 * i, f.moves[i]);
		}
		put16(entry + kYearAt, date.year);
		entry[kMonthAt] = date.month;
		entry[kDayAt] = date.day;
		put32(block.data() + kFameRingAt, ring + 1 == fameEntryCount ? 0 : ring + 1);
		put32(block.data() + kFameCountAt, count + 1);
	}
	// Both copies, each with the loaded copy's counter and 1 (1 where none was loaded).
	const std::uint32_t counter = *copy ? (*copy)->counter + 1 : 1;
	for (const std::size_t at : fameAt) {
		std::uint8_t *c = chip.data() + at;
		std::copy(block.begin(), block.end(), c);
		put32(c + fameBytes, saveFooterMagic);
		put32(c + fameBytes + kFameCounterAt, counter);
		put32(c + fameBytes + kFameSizeAt, fameBytes);
		put16(c + fameBytes + kFameIdAt, 0);
		put16(c + fameBytes + kFameCrcAt, saveCrc16(Bytes(c, fameBytes + kFameCrcAt)));
	}
	return {};
}

Result<SaveFooter> readSaveFooter(Bytes block, std::size_t id) {
	if (id >= saveBlockSize.size())
		return fail(std::format("save: there is no block {}", id));
	if (block.size() != saveBlockSize[id])
		return fail(std::format("save: block {} of {:#x} bytes, not {:#x}", id, block.size(), saveBlockSize[id]));
	std::size_t at = block.size() - saveFooterSize;
	SaveFooter f{le32(block, at), le32(block, at + 4), le32(block, at + 8), le32(block, at + 12),
	             le16(block, at + 16), le16(block, at + 18)};
	if (f.magic != saveFooterMagic)
		return fail(std::format("save: block {}'s footer has {:#x} where {:#x} belongs", id, f.magic, saveFooterMagic));
	if (f.size != block.size() || f.block != id)
		return fail(std::format("save: block {}'s footer names block {} of {:#x} bytes", id, f.block, f.size));
	if (std::uint16_t crc = saveCrc16(block.first(at)); crc != f.crc)
		return fail(std::format("save: block {}'s CRC is {:#06x}, its footer says {:#06x}", id, crc, f.crc));
	return f;
}

const std::array<std::uint8_t, 32> &PartyMember::section(std::size_t which) const {
	// For each order, where sections A, B, C and D are stored.
	static constexpr std::array<std::array<std::uint8_t, 4>, 24> where{{
		{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}, {0, 3, 1, 2}, {0, 2, 3, 1}, {0, 3, 2, 1},
		{1, 0, 2, 3}, {1, 0, 3, 2}, {2, 0, 1, 3}, {3, 0, 1, 2}, {2, 0, 3, 1}, {3, 0, 2, 1},
		{1, 2, 0, 3}, {1, 3, 0, 2}, {2, 1, 0, 3}, {3, 1, 0, 2}, {2, 3, 0, 1}, {3, 2, 0, 1},
		{1, 2, 3, 0}, {1, 3, 2, 0}, {2, 1, 3, 0}, {3, 1, 2, 0}, {2, 3, 1, 0}, {3, 2, 1, 0},
	}};
	return sections[where[(personality >> 13 & 31) % 24][which & 3]];
}

Result<PartyMember> readPartyMember(Bytes entry) {
	if (entry.size() != partyEntrySize)
		return fail(std::format("save: a party entry of {} bytes, not {}", entry.size(), partyEntrySize));
	PartyMember m;
	m.personality = le32(entry, 0);
	m.flags = le16(entry, 4);
	m.checksum = le16(entry, 6);
	std::array<std::uint8_t, sectionsSize> plain{};
	decrypt(entry.subspan(sectionsAt, sectionsSize), m.checksum, plain.data());
	std::uint16_t sum = 0;
	for (std::size_t i = 0; i < plain.size(); i += 2)
		sum = static_cast<std::uint16_t>(sum + le16(plain, i));
	if (sum != m.checksum)
		return fail(std::format("save: party entry sums to {:#06x}, its checksum is {:#06x}", sum, m.checksum));
	for (std::size_t s = 0; s < m.sections.size(); ++s)
		for (std::size_t i = 0; i < 32; ++i)
			m.sections[s][i] = plain[32 * s + i];
	decrypt(entry.subspan(battleAt, m.battle.size()), m.personality, m.battle.data());
	return m;
}

std::array<std::uint8_t, partyEntrySize> writePartyMember(const PartyMember &m) {
	std::array<std::uint8_t, partyEntrySize> e{};
	std::array<std::uint8_t, sectionsSize> plain{};
	for (std::size_t s = 0; s < m.sections.size(); ++s)
		for (std::size_t i = 0; i < 32; ++i)
			plain[32 * s + i] = m.sections[s][i];
	std::uint16_t sum = 0;
	for (std::size_t i = 0; i < plain.size(); i += 2)
		sum = static_cast<std::uint16_t>(sum + le16(plain, i));
	put32(e.data(), m.personality);
	put16(e.data() + 4, m.flags);
	put16(e.data() + 6, sum);
	// The XOR that decrypts also encrypts.
	decrypt(plain, sum, e.data() + sectionsAt);
	decrypt(m.battle, m.personality, e.data() + battleAt);
	return e;
}

Result<PartyMember> readBoxMember(Bytes entry) {
	if (entry.size() != boxEntrySize)
		return fail(std::format("save: a box entry of {} bytes, not {}", entry.size(), boxEntrySize));
	std::array<std::uint8_t, partyEntrySize> whole{};
	std::copy(entry.begin(), entry.end(), whole.begin());
	auto m = readPartyMember(whole);
	if (m)
		m->battle.fill(0);
	return m;
}

std::array<std::uint8_t, boxEntrySize> writeBoxMember(const PartyMember &m) {
	const auto whole = writePartyMember(m);
	std::array<std::uint8_t, boxEntrySize> e{};
	std::copy_n(whole.begin(), boxEntrySize, e.begin());
	return e;
}

Result<Save> readSave(Bytes file) {
	if (file.size() != saveChipSize && file.size() != saveChipSize + desmumeFooterSize)
		return fail(std::format("save: {} bytes, not a chip of {:#x} (or that and DeSmuME's {} more)", file.size(),
		                        saveChipSize, desmumeFooterSize));
	Bytes chip = file.first(saveChipSize);
	auto lower = readHalf(chip, 0), upper = readHalf(chip, 1);
	if (!lower && !upper)
		return fail(std::format("save: no valid half ({}; {})", lower.error().message, upper.error().message));
	Save s;
	if (lower && upper) {
		if ((*lower)[0].first == (*upper)[0].first)
			return fail(std::format("save: both halves are valid with the same first footer word {}",
			                        (*lower)[0].first));
		s.half = (*upper)[0].first > (*lower)[0].first ? 1 : 0;
	} else {
		s.half = upper ? 1 : 0;
	}
	s.footers = s.half == 1 ? *upper : *lower;
	const auto fame = readFameEntries(chip);
	s.fameEntries = fame ? std::optional(*fame) : std::nullopt;
	Bytes b = chip.subspan(s.half * saveHalfSize, saveBlockSize[0] - saveFooterSize);
	s.hallSpecies = readHallSpecies(chip, b).value_or(0);
	if (auto read = readBlockInto(b, s); !read)
		return std::unexpected(read.error());
	Bytes storage = chip.subspan(s.half * saveHalfSize + saveBlockOffset[1], saveBlockSize[1] - saveFooterSize);
	s.currentBox = le32(storage, currentBoxAt);
	if (!fits(storage, phraseWallpapersAt, 1))
		return fail("save: block 1 ends before its wallpapers' byte");
	s.phraseWallpapers = storage[phraseWallpapersAt];
	if (s.currentBox >= boxCount)
		return fail(std::format("save: the current box is {}, past the last", s.currentBox));
	for (std::size_t i = 0; i < s.boxes.size(); ++i) {
		const std::size_t at = boxesAt + boxStride * (i / boxSlots) + boxEntrySize * (i % boxSlots);
		if (!fits(storage, at, boxEntrySize))
			return fail("save: the boxes run past block 1");
		const Bytes e = storage.subspan(at, boxEntrySize);
		if (std::all_of(e.begin(), e.end(), [](std::uint8_t v) { return v == 0; }))
			continue;
		auto m = readBoxMember(e);
		if (!m)
			return fail(std::format("box {} slot {}: {}", i / boxSlots, i % boxSlots, m.error().message));
		if (m->species() != 0)
			s.boxes[i] = *m;
	}
	return s;
}

Result<std::vector<std::uint8_t>> writeSave(Bytes base, const Save &s) {
	auto old = readSave(base);
	if (!old)
		return std::unexpected(old.error());
	if (s.party.size() > partyMax)
		return fail(std::format("save: a party of {} cannot be written", s.party.size()));
	for (std::size_t p = 0; p < pocketCount; ++p)
		if (s.pockets[p].size() > pocketSlots[p])
			return fail(std::format("save: pocket {} holds {} items, it has {} slots", p, s.pockets[p].size(),
			                        pocketSlots[p]));
	if (s.currentBox >= boxCount || s.boxes.size() != boxCount * boxSlots)
		return fail(std::format("save: current box {} of {} boxes and {} box slots cannot be written", s.currentBox,
		                        boxCount, s.boxes.size()));

	std::vector<std::uint8_t> out(base.begin(), base.end());
	const std::size_t from = old->half * saveHalfSize, to = (1 - old->half) * saveHalfSize;
	std::copy_n(base.begin() + static_cast<std::ptrdiff_t>(from), saveHalfSize, out.begin() + static_cast<std::ptrdiff_t>(to));
	std::uint8_t *b = out.data() + to;

	for (std::size_t i = 0; i < s.name.size(); ++i)
		put16(b + nameAt + 2 * i, s.name[i]);
	put32(b + trainerIdAt, s.trainerId);
	put32(b + moneyAt, s.money);
	put16(b + coinsAt, s.coins);
	writeDayCare(b, s);
	for (const std::size_t i : {0u, 2u, 3u}) {  // 0xFFFF, + 0x42 kept, the word, 0xFFFF; none leaves the block
		if (s.giftWord) {
			put16(b + giftBlockAt + 2 * i, i == 2 ? *s.giftWord : 0xFFFF);
		}
	}
	std::ranges::copy(s.store, b + storeAt);
	std::ranges::copy(s.storeSecond, b + storeSecondAt);
	std::ranges::copy(s.storeThird, b + storeThirdAt);
	std::ranges::copy(s.storeThirdPairs, b + storeThirdPairsAt);
	std::ranges::copy(s.sealCounts, b + sealCountsAt);
	std::ranges::copy(s.patchRecords, b + berries::kPatchesAt);
	std::ranges::copy(s.poffinCase, b + poffinCaseAt);
	put32(b + clockAt, s.clock.running ? 1 : 0);
	for (std::size_t i = 0; i < s.clock.reading.size(); ++i) {
		put32(b + clockReadingAt + 4 * i, s.clock.reading[i]);
	}
	put32(b + clockDaysAt, s.clock.days);
	put16(b + battlePointsAt, s.battlePoints);
	for (std::size_t i = 0; i < s.frontier.size(); ++i)
		put16(b + starValuesAt + 2 * i, s.frontier[i]);
	b[factoryBitsAt] = s.factoryBits;
	b[hallBitsAt] = s.hallBits;
	b[castleBitsAt] = s.castleBits;
	b[arcadeBitsAt] = s.arcadeBits;
	b[genderAt] = s.gender;
	b[badgesAt] = s.badges;
	b[lookAt] = s.look;
	put16(b + respawnAt, s.respawn);
	b[eggStepsAt] = s.eggSteps;
	writeDaily(b, s);
	writeWatch(b, s);
	put16(b + playTimeAt, s.playHours);
	put16(b + optionsAt, s.options);
	b[playTimeAt + 2] = s.playMinutes;
	b[playTimeAt + 3] = s.playSeconds;
	std::ranges::copy(s.dexCaught, b + dexCaughtAt);
	std::ranges::copy(s.dexSeen, b + dexSeenAt);
	b[dexGivenAt] = s.dexGiven;
	b[dexGendersAt] = s.dexGenders;
	b[giftPhraseAt] = s.giftPhrase;
	for (std::size_t r = 0; r < groupRecords; ++r) {
		const std::size_t at = groupsAt + groupRecordBytes * r;
		const GroupRecord &g = s.groups[r];
		for (std::size_t i = 0; i < groupNameLength; ++i) {
			put16(b + at + 2 * i, g.group[i]);
			put16(b + at + groupLeaderAt + 2 * i, g.leader[i]);
		}
		b[at + groupGenderAt] = g.gender;
		b[at + groupVersionAt] = g.version;
		put32(b + at + groupIdAt, g.id);
		put32(b + at + groupWordAt, g.word);
	}
	b[dexLanguagesAt] = s.dexLanguages;
	for (std::size_t i = 0; i < s.phrase.size(); ++i) {
		put16(b + phraseAt + 2 * i, s.phrase[i]);
	}
	put32(b + phraseUnlocksAt, s.greetingsUnlocked);
	std::ranges::copy(s.specialSlot, b + specialSlotAt);
	put32(b + phraseUnlocksAt + 4, s.trendyUnlocked);
	b[dexNationalAt] = s.dexNational;
	std::ranges::copy(s.records, b + recordsAt);
	std::ranges::copy(s.cardCase, b + cardCaseAt);
	for (std::size_t id = 0; id < kCountedAccessories; ++id) {
		const std::size_t at = fashionAt + 4 * (id / accessoriesPerWord);
		const auto shift = static_cast<unsigned>(accessoryBits * (id % accessoriesPerWord));
		const std::uint32_t word = (le32(Bytes(b, saveBlockSize[0]), at) & ~(0xFu << shift)) | std::uint32_t{s.accessories[id] & 0xFu} << shift;
		put32(b + at, word);
	}
	for (std::size_t id = kCountedAccessories; id < kAccessories; ++id) {
		const std::size_t bit = id - kCountedAccessories;
		std::uint8_t &byte = b[ownedAccessoriesAt + bit / 8];
		const auto mask = static_cast<std::uint8_t>(1u << bit % 8);
		byte = static_cast<std::uint8_t>(s.accessories[id] != 0 ? byte | mask : byte & ~mask);
	}
	std::ranges::copy(s.backdrops, b + backdropsAt);
	b[profileFlagsAt] = static_cast<std::uint8_t>((b[profileFlagsAt] & ~profileMarkBit) | (s.profileMark ? profileMarkBit : 0));
	b[profileFlagsAt] = static_cast<std::uint8_t>((b[profileFlagsAt] & ~clearMarkBit) | (s.clearMark ? clearMarkBit : 0));
	for (std::size_t i = 0; i < s.rivalName.size(); ++i)
		put16(b + rivalNameAt + 2 * i, s.rivalName[i]);
	for (std::size_t i = 0; i < s.stoneWord.size(); ++i)
		put16(b + stoneWordAt + 2 * i, s.stoneWord[i]);
	put32(b + partyCountAt, static_cast<std::uint32_t>(s.party.size()));
	// An empty slot holds an all-zero entry, encrypted (saves.md, Empty slots).
	for (std::size_t i = 0; i < partyMax; ++i) {
		const auto e = writePartyMember(i < s.party.size() ? s.party[i] : PartyMember{});
		std::copy(e.begin(), e.end(), b + partyAt + partyEntrySize * i);
	}
	for (std::size_t p = 0; p < pocketCount; ++p) {
		std::uint8_t *at = b + bagAt + pocketAt[p];
		std::fill_n(at, 4 * pocketSlots[p], 0);
		for (std::size_t i = 0; i < s.pockets[p].size(); ++i) {
			put16(at + 4 * i, s.pockets[p][i].item);
			put16(at + 4 * i + 2, s.pockets[p][i].count);
		}
	}
	if (s.zone != old->zone || s.x != old->x || s.y != old->y) {
		put32(b + locationXAt, s.x);
		put32(b + locationYAt, s.y);
	}
	put32(b + zoneAt, s.zone);
	put32(b + previousZoneAt, s.previousZone);
	b[zoneByteAt] = s.zoneByte;
	for (std::size_t k = 0; const std::uint32_t word : {s.returnPoint.zone, s.returnPoint.warp, s.returnPoint.x,
													   s.returnPoint.z, s.returnPoint.facing}) {
		put32(b + returnPointAt + kRecordWord * k++, word);
	}
	put16(b + bikeGearAt, s.bikeGear);
	put32(b + registeredAt, s.registeredItem);
	// A save with no player's record (a new game's: its people are saved from the field at the first save) gets one,
	// or CONTINUE has no player.
	if ((le32(Bytes(b, saveBlockSize[0]), peopleAt) & kPersonInUse) == 0) {
		std::uint8_t *player = b + peopleAt;
		put32(player, kPlayerStatus);
		player[personIdAt] = kPlayerId;
		player[personKindAt] = kPlayerKind;
		player[personByteAAt] = kPlayerByteA;
		player[personByteBAt] = kPlayerByteB;
		put16(player + personWord10At, kPlayerWord10);
		put16(player + personWord12At, kPlayerWord12);
		put16(player + personFirstXAt, s.x);
		put16(player + personFirstZAt, s.y);
	}
	b[facingAt] = static_cast<std::uint8_t>(s.facing);
	put16(b + startXAt, s.x);
	put16(b + startYAt, s.y);
	for (std::size_t i = 0; i < s.variables.size(); ++i)
		put16(b + variablesAt + 2 * i, s.variables[i]);
	std::copy(s.flags.begin(), s.flags.end(), b + flagsAt);

	std::uint8_t *storage = b + saveBlockOffset[1];
	put32(storage + currentBoxAt, s.currentBox);
	storage[phraseWallpapersAt] = s.phraseWallpapers;
	for (std::size_t i = 0; i < s.boxes.size(); ++i) {
		std::uint8_t *at = storage + boxesAt + boxStride * (i / boxSlots) + boxEntrySize * (i % boxSlots);
		const auto e = writeBoxMember(s.boxes[i] ? *s.boxes[i] : PartyMember{});
		std::copy(e.begin(), e.end(), at);
	}
	for (std::size_t id = 0; id < 2; ++id) {
		std::uint8_t *block = b + saveBlockOffset[id];
		const std::size_t at = saveBlockSize[id] - saveFooterSize;
		put32(block + at, old->footers[id].first + 1);
		put16(block + at + 18, saveCrc16(Bytes(block, at)));
	}
	return out;
}

Result<std::uint16_t> Save::variable(std::uint16_t id) const {
	if (id < firstSavedVariable || std::size_t{id} - firstSavedVariable >= variables.size())
		return fail(std::format("save: {:#x} is not a saved variable (0x4000-0x411F)", id));
	return variables[std::size_t{id} - firstSavedVariable];
}

std::uint32_t Save::itemCount(std::uint16_t item) const {
	std::uint32_t total = 0;
	for (const auto &pocket : pockets)
		for (const ItemSlot &slot : pocket)
			if (slot.item == item)
				total += slot.count;
	return total;
}

Result<bool> Save::flag(std::uint16_t n) const {
	if (n / 8u >= flags.size())
		return fail(std::format("save: flag {} is past the saved flags (0-2911)", n));
	return n != 0 && (flags[n / 8u] >> (n % 8u) & 1) != 0;
}

std::size_t Save::dexCaughtCount() const {
	return static_cast<std::size_t>(std::ranges::fold_left(dexCaught, 0, [](int n, std::uint8_t b) { return n + std::popcount(b); }));
}

std::size_t Save::dexSeenCount() const {
	return static_cast<std::size_t>(std::ranges::fold_left(dexSeen, 0, [](int n, std::uint8_t b) { return n + std::popcount(b); }));
}

void setDexBit(std::array<std::uint8_t, dexBytes> &bits, std::uint16_t species) {
	if (species == 0 || species > dexBytes * 8)
		return;
	bits[(species - 1u) / 8] = static_cast<std::uint8_t>(bits[(species - 1u) / 8] | 1u << ((species - 1u) % 8));
}

}  // namespace pt::formats
