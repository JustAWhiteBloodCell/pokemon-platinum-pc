#include "script/looks.h"

#include <limits>

namespace pt::script {

Result<LookTables> readLooks(rom::Bytes arm9) {
	constexpr std::size_t kWord = sizeof(std::uint32_t), kRecordSize = 12, kClassAt = 4;
	if (!rom::fits(arm9, kLookTable.offset, kWord * kLookRows * kLookTableRows) ||
		!rom::fits(arm9, kLookRecords.offset, kRecordSize * kLooksPerGender * kLookGenders)) {
		return std::unexpected(Error{"the looks' tables lie outside the ARM9 code"});
	}
	LookTables t;
	for (std::size_t r = 0; r < kLookTableRows; ++r) {
		for (std::size_t k = 0; k < kLookRows; ++k) {
			const std::uint32_t index = rom::le32(arm9, kLookTable.offset + kWord * (kLookRows * r + k));
			if (index >= kLooksPerGender) {
				return std::unexpected(Error{"a looks row names a look past the gender's eight"});
			}
			t.rows[r][k] = static_cast<std::uint8_t>(index);
		}
	}
	for (std::size_t g = 0; g < kLookGenders; ++g) {
		for (std::size_t i = 0; i < kLooksPerGender; ++i) {
			const std::size_t at = kLookRecords.offset + kRecordSize * (kLooksPerGender * g + i);
			const std::uint32_t id = rom::le32(arm9, at), cls = rom::le32(arm9, at + kClassAt);
			if (id > std::numeric_limits<std::uint8_t>::max() || cls > std::numeric_limits<std::uint16_t>::max()) {
				return std::unexpected(Error{"a look record past a byte's id or a u16's class"});
			}
			t.looks[g][i] = Look{static_cast<std::uint8_t>(id), static_cast<std::uint16_t>(cls)};
		}
	}
	return t;
}

std::array<Look, kLookRows> offeredLooks(const LookTables &t, std::uint32_t trainerId, std::uint8_t gender) {
	constexpr std::uint32_t kRowBits = kLookTableRows - 1;
	std::array<Look, kLookRows> out{};
	const auto &row = t.rows[trainerId & kRowBits];
	for (std::size_t k = 0; k < kLookRows; ++k) {
		out[k] = t.looks[gender][row[k]];
	}
	return out;
}

}  // namespace pt::script
