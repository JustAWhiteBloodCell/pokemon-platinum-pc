#include "formats/save.h"

#include <format>
#include <string>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

// Block 0 (docs/re/saves.md).
constexpr std::size_t nameAt = 0x68, trainerIdAt = 0x78, moneyAt = 0x7C, genderAt = 0x80, badgesAt = 0x82;
constexpr std::size_t respawnAt = 0x12E8;  // where a lost battle wakes the player (docs/re/saves.md)
constexpr std::size_t partyCountAt = 0x9C, partyAt = 0xA0, rivalNameAt = 0x27E8;
constexpr std::size_t variablesAt = 0xDAC, flagsAt = variablesAt + 2 * savedVariableCount;
// The zone the game continues in, and the player's record: its facing byte and its tile (docs/re/saves.md).
constexpr std::size_t zoneAt = 0x1280, facingAt = 0x2865, startXAt = 0x287E, startYAt = 0x2882;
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

}  // namespace

std::uint16_t saveCrc16(Bytes data) {
	std::uint32_t crc = 0xFFFF;
	for (std::uint8_t byte : data) {
		crc ^= static_cast<std::uint32_t>(byte) << 8;
		for (int bit = 0; bit < 8; ++bit)
			crc = (crc & 0x8000) != 0 ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
	}
	return static_cast<std::uint16_t>(crc);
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

	Bytes b = chip.subspan(s.half * saveHalfSize, saveBlockSize[0] - saveFooterSize);
	for (std::size_t i = 0; i < s.name.size(); ++i)
		s.name[i] = le16(b, nameAt + 2 * i);
	s.trainerId = le32(b, trainerIdAt);
	s.money = le32(b, moneyAt);
	s.gender = b[genderAt];
	s.badges = b[badgesAt];
	s.respawn = le16(b, respawnAt);
	for (std::size_t i = 0; i < s.rivalName.size(); ++i)
		s.rivalName[i] = le16(b, rivalNameAt + 2 * i);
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
	s.facing = b[facingAt];
	s.x = le16(b, startXAt);
	s.y = le16(b, startYAt);
	for (std::size_t i = 0; i < s.variables.size(); ++i)
		s.variables[i] = le16(b, variablesAt + 2 * i);
	for (std::size_t i = 0; i < s.flags.size(); ++i)
		s.flags[i] = b[flagsAt + i];
	return s;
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

}  // namespace pt::formats
