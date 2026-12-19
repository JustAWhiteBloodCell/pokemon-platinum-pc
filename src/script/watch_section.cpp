// The Pokétch's save section 5 (docs/design/poketch.md, What the game keeps).

#include <algorithm>
#include <bit>

#include "script/watch.h"

namespace pt::script::watch {

namespace {

// The section's layout.
constexpr std::size_t kFlagsAt = 0, kCountAt = 1, kShownAt = 2, kAppsAt = 3, kStepsAt = 0x24, kAlarmAt = 0x28,
					  kDotsAt = 0x2A, kDaysAt = 0xA4, kMonthAt = 0xA8, kMarksAt = 0xA9, kHistoryAt = 0xB8,
					  kHistoryRecordBytes = 8;
// Byte 0's bits: given, the pedometer counts, a picture is kept, then the colour in three bits.
constexpr std::uint8_t kGiven = 1, kCounting = 2, kPicture = 4, kColourShift = 3, kColourMask = 7,
					   kFlagsKnown = 0x3F;
constexpr std::uint32_t kLargestForm = 0xFF;

std::uint32_t le(std::span<const std::uint8_t> b, std::size_t at, std::size_t n) {
	std::uint32_t v = 0;
	for (std::size_t i = 0; i < n; ++i) {
		v |= std::uint32_t{b[at + i]} << (8 * i);
	}
	return v;
}

void put(std::span<std::uint8_t> b, std::size_t at, std::size_t n, std::uint32_t v) {
	for (std::size_t i = 0; i < n; ++i) {
		b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
	}
}

}  // namespace

std::optional<Watch> readSection(std::span<const std::uint8_t> b) {
	if (b.size() < kSectionBytes) {
		return std::nullopt;
	}
	if (b[kCountAt] == 0) {
		return Watch{};
	}
	Watch w;
	const std::uint8_t flags = b[kFlagsAt];
	if ((flags & ~kFlagsKnown) != 0) {
		return std::nullopt;
	}
	w.given = (flags & kGiven) != 0;
	w.counting = (flags & kCounting) != 0;
	w.picture = (flags & kPicture) != 0;
	w.colour = static_cast<std::uint8_t>((flags >> kColourShift) & kColourMask);
	w.apps = 0;
	for (unsigned n = 0; n < kApps; ++n) {
		if (b[kAppsAt + n] > 1) {
			return std::nullopt;
		}
		w.apps |= std::uint32_t{b[kAppsAt + n]} << n;
	}
	if (b[kShownAt] >= kApps) {
		return std::nullopt;
	}
	w.shown = static_cast<App>(b[kShownAt]);
	w.steps = le(b, kStepsAt, 4);
	if (!holds(w, w.shown) || w.steps >= kPedometerWrap) {
		return std::nullopt;
	}
	w.alarm = static_cast<std::uint16_t>(le(b, kAlarmAt, 2));
	std::copy_n(b.begin() + kDotsAt, kDotBytes, w.dots.begin());
	w.days = le(b, kDaysAt, 4);
	w.month = b[kMonthAt];
	for (std::size_t k = 0; k < kMarks; ++k) {
		w.marks[k] = {b[kMarksAt + 2 * k], b[kMarksAt + 2 * k + 1]};
	}
	for (std::size_t k = 0; k < kHistoryRecords; ++k) {
		const std::size_t at = kHistoryAt + kHistoryRecordBytes * k;
		HistoryRecord &r = w.history[k];
		r = {static_cast<std::uint16_t>(le(b, at, 2)), static_cast<std::uint16_t>(le(b, at + 2, 2)), le(b, at + 4, 4)};
		if (r.form > kLargestForm) {
			return std::nullopt;
		}
	}
	return w;
}

void writeSection(const Watch &w, std::span<std::uint8_t, kSectionBytes> b) {
	const auto flags = static_cast<std::uint8_t>((w.given ? kGiven : 0) | (w.counting ? kCounting : 0) |
												 (w.picture ? kPicture : 0) | (w.colour & kColourMask) << kColourShift);
	b[kFlagsAt] = flags;
	b[kCountAt] = static_cast<std::uint8_t>(std::popcount(w.apps & ((1u << kApps) - 1)));
	b[kShownAt] = static_cast<std::uint8_t>(w.shown);
	for (unsigned n = 0; n < kApps; ++n) {
		b[kAppsAt + n] = static_cast<std::uint8_t>((w.apps >> n) & 1u);
	}
	put(b, kStepsAt, 4, w.steps);
	put(b, kAlarmAt, 2, w.alarm);
	std::copy(w.dots.begin(), w.dots.end(), b.begin() + kDotsAt);
	put(b, kDaysAt, 4, w.days);
	b[kMonthAt] = w.month;
	for (std::size_t k = 0; k < kMarks; ++k) {
		b[kMarksAt + 2 * k] = w.marks[k][0];
		b[kMarksAt + 2 * k + 1] = w.marks[k][1];
	}
	for (std::size_t k = 0; k < kHistoryRecords; ++k) {
		const std::size_t at = kHistoryAt + kHistoryRecordBytes * k;
		put(b, at, 2, w.history[k].species);
		put(b, at + 2, 2, w.history[k].icon);
		put(b, at + 4, 4, w.history[k].form);
	}
}

}  // namespace pt::script::watch
