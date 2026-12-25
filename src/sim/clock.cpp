#include "sim/clock.h"

#include <array>

namespace pt::sim::clock {

namespace {

constexpr std::uint32_t kDaysInYear = 365, kFirstYear = 2000, kLeapEvery = 4, kSecondsInMinute = 60;
constexpr std::uint64_t kSecondsInDay = 86400, kSecondsInHour = 3600;
constexpr std::array<std::uint32_t, 12> kDaysBeforeMonth{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
constexpr std::uint8_t kFirstMonthAfterLeapDay = 3;

}  // namespace

std::uint32_t dayCount(const Moment &m) {
	// Years 2000-2099: every fourth is a leap year, 2000 included.
	const std::uint32_t year = m.year;
	const std::uint32_t leapDaysBefore = (year + kLeapEvery - 1) / kLeapEvery;
	const bool leap = (kFirstYear + year) % kLeapEvery == 0;
	const std::uint32_t month = m.month >= 1 && m.month <= kDaysBeforeMonth.size() ? m.month : 1;
	const std::uint32_t inYear = kDaysBeforeMonth[month - 1] + (leap && month >= kFirstMonthAfterLeapDay ? 1 : 0) +
								 (m.day >= 1 ? m.day - 1u : 0u);
	return year * kDaysInYear + leapDaysBefore + inYear;
}

std::uint16_t calendarRow(const Moment &m) {
	constexpr std::uint8_t kLeapYear = 0;  // 2000: every day has its own row
	return static_cast<std::uint16_t>(dayCount({.year = kLeapYear, .month = m.month, .day = m.day}));
}

std::uint64_t seconds(const Moment &m) {
	return std::uint64_t{dayCount(m)} * kSecondsInDay + std::uint64_t{m.hour} * kSecondsInHour +
		   std::uint64_t{m.minute} * kSecondsInMinute + m.second;
}

Moment fromSeconds(std::uint64_t total) {
	constexpr std::uint32_t kWeekdayOfDayZero = 6, kWeekdays = 7, kMonths = 12;  // 1 January 2000 was a Saturday
	auto days = static_cast<std::uint32_t>(total / kSecondsInDay);
	const auto inDay = static_cast<std::uint32_t>(total % kSecondsInDay);
	Moment m;
	m.weekday = static_cast<std::uint8_t>((kWeekdayOfDayZero + days) % kWeekdays);
	m.hour = static_cast<std::uint8_t>(inDay / kSecondsInHour);
	m.minute = static_cast<std::uint8_t>(inDay % kSecondsInHour / kSecondsInMinute);
	m.second = static_cast<std::uint8_t>(inDay % kSecondsInMinute);
	std::uint32_t year = 0;
	for (;;) {
		const std::uint32_t length = kDaysInYear + ((kFirstYear + year) % kLeapEvery == 0 ? 1 : 0);
		if (days < length) {
			break;
		}
		days -= length;
		++year;
	}
	const bool leap = (kFirstYear + year) % kLeapEvery == 0;
	std::uint32_t month = kMonths;
	while (month > 1 && days < kDaysBeforeMonth[month - 1] + (leap && month >= kFirstMonthAfterLeapDay ? 1 : 0)) {
		--month;
	}
	days -= kDaysBeforeMonth[month - 1] + (leap && month >= kFirstMonthAfterLeapDay ? 1 : 0);
	m.year = static_cast<std::uint8_t>(year);
	m.month = static_cast<std::uint8_t>(month);
	m.day = static_cast<std::uint8_t>(days + 1);
	return m;
}

Moment after(const Moment &m, std::uint64_t later) { return fromSeconds(seconds(m) + later); }

std::uint64_t frameSeconds(std::uint64_t frames) {
	constexpr std::uint64_t kFrameCycles = 560190, kCyclesPerSecond = 33513982;
	return frames * kFrameCycles / kCyclesPerSecond;
}

Passed tick(Stored &stored, const Moment &now) {
	Passed passed;
	if (!stored.running) {
		return passed;
	}
	const std::uint32_t today = dayCount(now);
	if (today > stored.days) {
		passed.days = today - stored.days;
	}
	stored.days = today;
	const std::uint64_t at = seconds(now), last = seconds(stored.last);
	if (at < last) {
		stored.last = now;
		return passed;
	}
	passed.minutes = static_cast<std::uint32_t>((at - last) / kSecondsInMinute);
	if (passed.minutes > 0) {
		stored.last = now;
	}
	return passed;
}

}  // namespace pt::sim::clock
