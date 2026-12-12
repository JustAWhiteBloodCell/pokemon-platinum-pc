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

}  // namespace pt::script
