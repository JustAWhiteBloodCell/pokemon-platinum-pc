#include "script/score.h"

#include <format>
#include <limits>

namespace pt::script {

Result<std::vector<std::uint16_t>> scorePoints(rom::Bytes arm9) {
	if (!rom::fits(arm9, kScorePoints.offset, sizeof(std::uint16_t) * kScoreEvents)) {
		return std::unexpected(Error{"608's points table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < kScoreEvents; ++i) {
		out.push_back(rom::le16(arm9, kScorePoints.offset + sizeof(std::uint16_t) * i));
	}
	return out;
}

Result<std::vector<std::uint32_t>> recordCaps(rom::Bytes arm9) {
	if (!rom::fits(arm9, kRecordCapFlags.offset, kRecordCount)) {
		return std::unexpected(Error{"485's record caps lie outside the ARM9 code"});
	}
	std::vector<std::uint32_t> out;
	for (std::size_t id = 0; id < kRecordCount; ++id) {
		const std::uint8_t larger = arm9[kRecordCapFlags.offset + id];
		if (larger > 1) {
			return std::unexpected(Error{std::format("record {:#x}'s cap flag is {}", id, larger)});
		}
		const bool wide = id < kWideRecords;
		out.push_back(wide ? (larger != 0 ? kWideLargerCap : kWideCap) : (larger != 0 ? kNarrowLargerCap : kNarrowCap));
	}
	return out;
}

Result<std::vector<std::uint16_t>> prizes(rom::Bytes arm9) {
	constexpr std::size_t kHalfwordBytes = 2;
	const std::size_t halfwords = kPrizeEntries * kPrizeHalfwords;
	if (!rom::fits(arm9, kPrizeTable.offset, halfwords * kHalfwordBytes)) {
		return std::unexpected(Error{"678's prize table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < halfwords; ++i) {
		out.push_back(rom::le16(arm9, kPrizeTable.offset + kHalfwordBytes * i));
	}
	return out;
}

Result<std::vector<std::uint16_t>> accessoryFinds(rom::Bytes arm9) {
	constexpr std::size_t kHalfwordBytes = 2;
	const std::size_t ids = kAccessoryGroups * kAccessoryBuckets;
	if (!rom::fits(arm9, kAccessoryFinds.offset, ids * kHalfwordBytes)) {
		return std::unexpected(Error{"535's accessory table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < ids; ++i) {
		out.push_back(rom::le16(arm9, kAccessoryFinds.offset + kHalfwordBytes * i));
	}
	return out;
}

Result<std::vector<HallReward>> hallRewards(rom::Bytes table) {
	constexpr std::size_t kPointsAt = 4;
	if (table.size() < kHallRewardRows * kHallRewardRowBytes) {
		return std::unexpected(Error{"the Battle Hall's reward table is cut short"});
	}
	std::vector<HallReward> out;
	for (std::size_t i = 0; i < kHallRewardRows; ++i) {
		const HallReward row{rom::le32(table, kHallRewardRowBytes * i), rom::le32(table, kHallRewardRowBytes * i + kPointsAt)};
		if (!out.empty() && row.wins <= out.back().wins) {
			return std::unexpected(Error{std::format("the Battle Hall's reward row {} is out of order", i)});
		}
		out.push_back(row);
	}
	return out;
}

Result<std::vector<TutorMove>> tutorMoves(rom::Bytes table) {
	constexpr std::size_t kCostsAt = 2, kGroupAt = 8;
	if (table.size() < kTutorRows * kTutorRowBytes) {
		return std::unexpected(Error{"the move tutor's table is cut short"});
	}
	std::vector<TutorMove> out;
	for (std::size_t i = 0; i < kTutorRows; ++i) {
		const std::size_t at = kTutorRowBytes * i;
		TutorMove row{rom::le16(table, at), {}, 0};
		for (std::size_t c = 0; c < row.costs.size(); ++c) {
			row.costs[c] = table[at + kCostsAt + c];
		}
		const std::uint32_t group = rom::le32(table, at + kGroupAt);
		if (group >= kTutorGroups) {
			return std::unexpected(Error{std::format("the move tutor's row {} has group {}", i, group)});
		}
		row.group = static_cast<std::uint8_t>(group);
		out.push_back(row);
	}
	return out;
}

Result<std::vector<TutorBits>> tutorSpecies(rom::Bytes table) {
	if (table.size() < kTutorSpeciesRows * std::tuple_size_v<TutorBits>) {
		return std::unexpected(Error{"the move tutor's species table is cut short"});
	}
	std::vector<TutorBits> out(kTutorSpeciesRows);
	for (std::size_t i = 0; i < kTutorSpeciesRows; ++i) {
		std::copy_n(table.begin() + static_cast<std::ptrdiff_t>(i * out[i].size()), out[i].size(), out[i].begin());
	}
	return out;
}

std::optional<std::size_t> tutorRowOf(std::uint16_t species, std::uint8_t form) {
	// A form's row: the first form's row, counted from kFormRowsFrom, for that species's forms 1 to `forms`.
	struct FormRows {
		std::uint16_t species;
		std::uint8_t forms;
		std::uint16_t first;
	};
	constexpr std::uint16_t kFormRowsFrom = 479;
	constexpr std::array<FormRows, 5> kFormRows{{{386, 3, 0xF}, {413, 2, 0x12}, {487, 1, 0x14}, {492, 1, 0x15}, {479, 5, 0x16}}};
	std::size_t number = species;
	for (const FormRows &f : kFormRows) {
		if (f.species == species && form >= 1 && form <= f.forms) {
			number = static_cast<std::size_t>(kFormRowsFrom + f.first + form - 1);
		}
	}
	if (number == 0 || number > kTutorSpeciesRows) {
		return std::nullopt;
	}
	return number - 1;
}

Result<std::vector<Footprint>> footprints(rom::Bytes table) {
	constexpr std::size_t kLeavesAt = 2;
	if (!rom::fits(table, 0, kFootprintRows * kFootprintRowBytes)) {
		return std::unexpected(Error{"570's footprint table is short"});
	}
	std::vector<Footprint> out;
	for (std::size_t i = 0; i < kFootprintRows; ++i) {
		const std::uint16_t kind = rom::le16(table, kFootprintRowBytes * i);
		const std::uint16_t leaves = rom::le16(table, kFootprintRowBytes * i + kLeavesAt);
		if (kind >= kFootprintKinds || leaves > 1) {
			return std::unexpected(Error{std::format("570's row {} has kind {} and {}", i, kind, leaves)});
		}
		out.push_back(Footprint{kind, leaves == 1});
	}
	return out;
}

Result<std::vector<std::uint16_t>> strollTable(rom::Bytes arm9) {
	if (!rom::fits(arm9, kStrollTable.offset, sizeof(std::uint16_t) * kStrollEntries)) {
		return std::unexpected(Error{"737's table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < kStrollEntries; ++i) {
		out.push_back(rom::le16(arm9, kStrollTable.offset + sizeof(std::uint16_t) * i));
	}
	return out;
}

Result<std::uint32_t> mapBlockBits(rom::Bytes arm9) {
	if (!rom::fits(arm9, kMapBlockTable.offset, kMapBlockTableBytes)) {
		return std::unexpected(Error{"371's table lies outside the ARM9 code"});
	}
	std::uint32_t bits = 0;
	for (std::size_t i = 0; i < kMapBlockTableBytes; ++i) {
		if (arm9[kMapBlockTable.offset + i] != 0) {
			bits |= 1u << i;
		}
	}
	return bits;
}

Result<std::vector<std::uint16_t>> ribbonFields(rom::Bytes arm9) {
	if (!rom::fits(arm9, kRibbonTable.offset, kRibbonCount * kRibbonRowBytes)) {
		return std::unexpected(Error{"the ribbon table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < kRibbonCount; ++i) {
		const std::uint32_t field = rom::le32(arm9, kRibbonTable.offset + kRibbonRowBytes * i);
		if (field > std::numeric_limits<std::uint16_t>::max()) {
			return std::unexpected(Error{std::format("ribbon {}'s field {} is past any field", i, field)});
		}
		out.push_back(static_cast<std::uint16_t>(field));
	}
	return out;
}

Result<std::vector<std::uint16_t>> ribbonNames(rom::Bytes arm9) {
	if (!rom::fits(arm9, kRibbonTable.offset, kRibbonCount * kRibbonRowBytes)) {
		return std::unexpected(Error{"the ribbon table lies outside the ARM9 code"});
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < kRibbonCount; ++i) {
		out.push_back(rom::le16(arm9, kRibbonTable.offset + kRibbonRowBytes * i + kRibbonNameAt));
	}
	return out;
}

Result<std::vector<RematchRow>> rematchRows(rom::Bytes table) {
	if (!rom::fits(table, 0, kRematchRows * kRematchWords * sizeof(std::uint16_t))) {
		return std::unexpected(Error{"the rematch table is short"});
	}
	std::vector<RematchRow> out(kRematchRows);
	for (std::size_t r = 0; r < kRematchRows; ++r) {
		for (std::size_t w = 0; w < kRematchWords; ++w) {
			out[r][w] = rom::le16(table, (r * kRematchWords + w) * sizeof(std::uint16_t));
		}
	}
	return out;
}

}  // namespace pt::script
