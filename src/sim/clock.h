#pragma once

#include <cstdint>

// The game's clock (docs/design/berries.md, The state clock): the RTC reading is an input (architecture.md, D7); the
// save keeps the last reading the field ticked on and the day count, and each field frame's tick gives the whole days
// and minutes that passed since. No randomness, no host clock.
namespace pt::sim::clock {

// A reading of the RTC: year - 2000 (0-99), month 1-12, day 1-31, weekday 0-6 (0 Sunday), hour, minute, second.
struct Moment {
	std::uint8_t year = 26, month = 1, day = 1, weekday = 4, hour = 12, minute = 0, second = 0;
	bool operator==(const Moment &) const = default;
};

// What the save keeps at block 0 + 0x10 (saves.md, The clock): whether the clock runs (set after the introduction),
// the reading last ticked on, and the day count of the last day ticked on.
struct Stored {
	bool running = false;
	Moment last{};
	std::uint32_t days = 0;  // days since 1 January 2000
	bool operator==(const Stored &) const = default;
};

// What one tick passed: whole days forward (the daily routine runs once with the count) and whole minutes forward
// (the berry patches grow by them).
struct Passed {
	std::uint32_t days = 0, minutes = 0;
	bool operator==(const Passed &) const = default;
};

// Days since 1 January 2000 of the reading's date; its seconds since 1 January 2000 at 0:00.
[[nodiscard]] std::uint32_t dayCount(const Moment &m);
[[nodiscard]] std::uint64_t seconds(const Moment &m);

// The day's row in a table with one for each day of a leap year, from 0 (tools/harness/weather_calendar.py): without a
// 29 February its row is passed over.
inline constexpr std::uint16_t kCalendarRows = 366;
[[nodiscard]] std::uint16_t calendarRow(const Moment &m);

// The flags a new day clears (tools/harness/berry_clock.py): 0xAA0-0xB5F.
inline constexpr std::uint16_t kFirstDailyFlag = 0xAA0, kLastDailyFlag = 0xB5F;

// The reading at `seconds` since 1 January 2000 at 0:00, with its weekday; `seconds` after reading `m`.
[[nodiscard]] Moment fromSeconds(std::uint64_t seconds);
[[nodiscard]] Moment after(const Moment &m, std::uint64_t seconds);
// The whole seconds `frames` DS frames last: a frame is 560,190 cycles of the 33,513,982 Hz clock.
[[nodiscard]] std::uint64_t frameSeconds(std::uint64_t frames);

// One tick at reading `now` (tools/harness/berry_clock.py): with the clock not running, nothing. Days: a later day
// passes the difference, an earlier one none, and either is stored. Minutes, against the last reading's date and
// time: with now before it, now is only stored; otherwise the whole minutes since pass, and when one or more did, now
// is stored whole (its odd seconds are lost). Not modelled: the game also writes a new day's date into the save's
// record at once, keeping the time, which shows only in a save made under a minute after midnight.
[[nodiscard]] Passed tick(Stored &stored, const Moment &now);

}  // namespace pt::sim::clock
