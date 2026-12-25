#pragma once

#include <cstdint>
#include <vector>

#include "rom/rom.h"

// The days of the year that change how often wild Pokémon are met (docs/re/encounters.md, The general check).
namespace pt::formats {

struct MeetingDay {
	std::uint8_t month = 0, day = 0;
	std::int8_t change = 0;  // added to the general check, in percent
	bool operator==(const MeetingDay &) const = default;
};
using MeetingDays = std::vector<MeetingDay>;

inline constexpr std::uint32_t kMeetingDaysOverlay = 6;
// Overlay 6's five changes (i32 each), then its row for each month: a u32 count and the address of that many u16s,
// the day in the high byte and which change in the low one.
inline constexpr rom::CodeTable kMeetingChanges{kMeetingDaysOverlay, 0xB3F8}, kMeetingMonths{kMeetingDaysOverlay, 0xB40C};

// The listed days from the overlay's bytes, which the game loads at `ramAddress`. Refused: a table or list past its
// end, a day no month has, a change past the five or past 100 percent.
[[nodiscard]] rom::Result<MeetingDays> parseMeetingDays(rom::Bytes overlay, std::uint32_t ramAddress);
// The same from the player's ROM.
[[nodiscard]] rom::Result<MeetingDays> readMeetingDays(const rom::Image &image);

}  // namespace pt::formats
