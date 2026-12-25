#include "formats/meeting_days.h"

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

namespace pt::formats {
namespace {

constexpr std::size_t kMonths = 12, kChanges = 5, kMonthBytes = 8, kChangeBytes = 4, kEntryBytes = 2;
constexpr std::uint32_t kDaysAtMost = 31;
constexpr std::int32_t kChangeAtMost = 100;

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{"the wild meetings' days: " + std::move(message)});
}

}  // namespace

rom::Result<MeetingDays> parseMeetingDays(rom::Bytes overlay, std::uint32_t ramAddress) {
	if (!rom::fits(overlay, kMeetingChanges.offset, kChanges * kChangeBytes) ||
		!rom::fits(overlay, kMeetingMonths.offset, kMonths * kMonthBytes)) {
		return fail("the tables lie outside overlay 6");
	}
	std::array<std::int8_t, kChanges> changes{};
	for (std::size_t i = 0; i < kChanges; ++i) {
		const auto change = static_cast<std::int32_t>(rom::le32(overlay, kMeetingChanges.offset + i * kChangeBytes));
		if (change < -kChangeAtMost || change > kChangeAtMost) {
			return fail(std::format("change {} is {}", i, change));
		}
		changes[i] = static_cast<std::int8_t>(change);
	}
	MeetingDays days;
	for (std::size_t m = 0; m < kMonths; ++m) {
		const std::size_t row = kMeetingMonths.offset + m * kMonthBytes;
		const std::uint32_t count = rom::le32(overlay, row), address = rom::le32(overlay, row + 4);
		if (count > kDaysAtMost) {
			return fail(std::format("month {} lists {} days", m + 1, count));
		}
		if (address < ramAddress || !rom::fits(overlay, address - ramAddress, count * kEntryBytes)) {
			return fail(std::format("month {}'s list lies outside overlay 6", m + 1));
		}
		for (std::uint32_t i = 0; i < count; ++i) {
			const std::uint16_t entry = rom::le16(overlay, address - ramAddress + i * kEntryBytes);
			const std::uint32_t day = entry >> 8, change = entry & 0xFF;
			if (day == 0 || day > kDaysAtMost || change >= kChanges) {
				return fail(std::format("month {} lists day {} with change {}", m + 1, day, change));
			}
			days.push_back({static_cast<std::uint8_t>(m + 1), static_cast<std::uint8_t>(day), changes[change]});
		}
	}
	return days;
}

rom::Result<MeetingDays> readMeetingDays(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kMeetingDaysOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("overlay 6 is missing");
	}
	auto code = rom::codeAt(image, {kMeetingDaysOverlay, 0}, ov->ramSize);
	if (!code) {
		return std::unexpected(code.error());
	}
	return parseMeetingDays(*code, ov->ramAddress);
}

}  // namespace pt::formats
