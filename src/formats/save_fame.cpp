#include "formats/save.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

// The Hall of Fame, extra save block 0 (docs/re/saves.md, The Hall of Fame).
namespace pt::formats {

namespace {

using rom::le16, rom::le32;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

void put16(std::uint8_t *at, std::uint32_t v) {
	at[0] = static_cast<std::uint8_t>(v);
	at[1] = static_cast<std::uint8_t>(v >> 8);
}

void put32(std::uint8_t *at, std::uint32_t v) {
	put16(at, v & 0xFFFF);
	put16(at + 2, v >> 16);
}

constexpr std::size_t kFameRingAt = 0x2AA8, kFameCountAt = 0x2AAC;
// An entry: six members' records, then the date. A record's level, form, personality and trainer's id follow its species.
constexpr std::size_t kRecordBytes = 0x3C, kRecords = 6, kLevelAt = 2, kFormAt = 3, kPersonalityAt = 4, kTrainerIdAt = 8,
					  kNicknameAt = 0xC, kTrainerNameAt = 0x22, kMovesAt = 0x32;
constexpr std::size_t kYearAt = 0x168, kMonthAt = 0x16A, kDayAt = 0x16B;
static_assert(kDayAt < fameEntryBytes && fameEntryCount * fameEntryBytes <= kFameRingAt);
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

FameMember memberOf(Bytes record) {
	FameMember f;
	f.species = le16(record, 0);
	f.level = record[kLevelAt];
	f.form = record[kFormAt];
	f.personality = le32(record, kPersonalityAt);
	f.trainerId = le32(record, kTrainerIdAt);
	const auto codes = [&](auto &out, std::size_t at) {
		for (std::size_t i = 0; i < out.size(); ++i)
			out[i] = le16(record, at + 2 * i);
	};
	codes(f.nickname, kNicknameAt);
	codes(f.trainerName, kTrainerNameAt);
	codes(f.moves, kMovesAt);
	return f;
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

Result<std::vector<FameEntry>> readFameRecords(Bytes chip) {
	auto copy = loadedFameCopy(chip);
	if (!copy)
		return std::unexpected(copy.error());
	std::vector<FameEntry> out;
	if (!*copy)
		return out;
	const Bytes block = chip.subspan((*copy)->at, fameBytes);
	const std::uint32_t ring = le32(block, kFameRingAt), count = le32(block, kFameCountAt);
	if (ring >= fameEntryCount)
		return fail(std::format("save: the Hall of Fame's ring at {}, past its {} entries", ring, fameEntryCount));
	// The ring's position is where the next entry goes: the newest is the one before it.
	for (std::uint32_t n = 0; n < std::min<std::uint32_t>(count, fameEntryCount); ++n) {
		const std::size_t slot = (ring + fameEntryCount - 1 - n) % fameEntryCount;
		const Bytes entry = block.subspan(slot * fameEntryBytes, fameEntryBytes);
		FameEntry e{.number = count - n, .date = {le16(entry, kYearAt), entry[kMonthAt], entry[kDayAt]}, .members = {}};
		for (std::size_t r = 0; r < kRecords; ++r) {
			if (FameMember m = memberOf(entry.subspan(r * kRecordBytes, kRecordBytes)); m.species != 0)
				e.members.push_back(m);
		}
		out.push_back(std::move(e));
	}
	return out;
}

FameMember fameMember(const PartyMember &m) {
	constexpr std::size_t kFormByteAt = 0x18, kFormShift = 3, kTrainerNameLength = 8;
	FameMember f;
	f.species = m.species();
	f.level = m.level();
	f.form = static_cast<std::uint8_t>(m.section(1)[kFormByteAt] >> kFormShift);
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
			r[kLevelAt] = f.level;
			r[kFormAt] = f.form;
			put32(r + kPersonalityAt, f.personality);
			put32(r + kTrainerIdAt, f.trainerId);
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

}  // namespace pt::formats
