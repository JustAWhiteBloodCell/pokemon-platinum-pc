#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rom/rom.h"

// Save section 18, the journal (docs/re/saves.md, The journal): ten pages, the newest first.
namespace pt::formats {

inline constexpr std::size_t journalAt = 0x5720, journalPages = 10, journalPageBytes = 0x70, journalDeeds = 4;
inline constexpr std::size_t journalLinkBytes = 0x54;

// A line of a page's list: a kind (0 for none), a second value of 10 bits and a value.
struct JournalDeed {
	std::uint8_t kind = 0;
	std::uint16_t second = 0;
	std::uint16_t value = 0;
	bool operator==(const JournalDeed &) const = default;
};

struct JournalPage {
	// The page's day, the clock's reading: the year from 2000, the weekday from Sunday. Month 0: an empty page.
	std::uint8_t year = 0, month = 0, weekday = 0, day = 0;
	std::uint16_t zone = 0;                         // where the page was begun
	std::array<JournalDeed, journalDeeds> deeds{};  // oldest first
	// The last Pokémon met: 1 caught or 2 beaten, 0 for none; its wording (bits 0-1), time of day (2-5) and gender (6-7).
	std::uint8_t pokemonKind = 0, pokemonLook = 0;
	std::uint16_t pokemonSpecies = 0;
	std::uint16_t trainer = 0;  // the last trainer beaten: bit 0 set, the trainer from bit 1; 0 for none
	std::uint16_t trainerZone = 0;
	std::array<std::uint8_t, journalLinkBytes> link{};  // two lines only link play writes, kept as they are
	bool operator==(const JournalPage &) const = default;
};
using Journal = std::array<JournalPage, journalPages>;

// From and to block 0 without its footer; refuses one that ends before the section does.
[[nodiscard]] rom::Result<Journal> readJournal(rom::Bytes block0);
[[nodiscard]] rom::Result<void> writeJournal(std::span<std::uint8_t> block0, const Journal &journal);

}  // namespace pt::formats
