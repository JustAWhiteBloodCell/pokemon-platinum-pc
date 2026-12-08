#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "formats/save.h"

// The trainer card's record (docs/re/trainer-card.md, The record): what the card shows, built from the save as the
// card opens.
namespace pt::sim::card {

using rom::Result;

inline constexpr std::size_t recordBytes = 0x66C;
inline constexpr std::uint8_t recordVersion = 12;
inline constexpr std::uint16_t fameFlag = 0x964;  // set once the player enters the Hall of Fame

struct Date {
	std::uint8_t year = 0, month = 0, day = 0;  // year from 2000; month 0 is no date
	bool operator==(const Date &) const = default;
};

struct Card {
	std::uint8_t version = recordVersion, region = 0, stars = 0;
	bool own = true, liveClock = true, female = false, dex = false;  // + 4's bits 0-3
	std::array<std::uint16_t, 8> name{};
	std::uint32_t money = 0, dexCount = 0, score = 0;
	std::uint16_t id = 0, hours = 0;
	std::uint8_t minutes = 0;
	Date started, fame;
	std::uint16_t fameHour = 0;
	std::uint8_t fameMinute = 0;
	std::uint32_t linked = 0, wins = 0, losses = 0, trades = 0;
	std::array<std::uint32_t, 8> badges{};  // bit 0 owned, the polish above it
	std::array<std::uint8_t, formats::signatureBytes> signature{};
	bool operator==(const Card &) const = default;
};

// A time in seconds from 2000-01-01 as a date, and its hour and minute.
struct Moment {
	Date date;
	std::uint16_t hour = 0;
	std::uint8_t minute = 0;
};
[[nodiscard]] Moment momentOf(std::uint64_t seconds);

// The stars, 0-5 (trainer-card.md, Stars): one each for flag 0x964; every species caught but the 11 the test leaves
// out; any of section 23's values 0, 2, 4, 6 and 8 at 100 or more; any of flags 0x968-0x96C; section 12's count at 50
// or more.
[[nodiscard]] std::uint8_t stars(const formats::Save &save);

// The card as the game builds it from `save`. `regional` holds each species' regional number (0 for none), which
// decides which seen species count without the national order. A records section of zeros (a new game's) counts
// as every record 0. Refused: records whose checksum does not match.
[[nodiscard]] Result<Card> build(const formats::Save &save, std::span<const std::uint16_t> regional);

// The game's record bytes as a Card, for checking against the game; the pointer at + 0x18 and the check at + 0x668
// are not read.
[[nodiscard]] Result<Card> readRecord(rom::Bytes record);

}  // namespace pt::sim::card
