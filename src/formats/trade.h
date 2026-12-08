#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "fs/tree.h"
#include "rom/bytes.h"

// The in-game trades' records (docs/re/trade.md): what the other trainer gives and wants.
namespace pt::formats::trade {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr const char *kArchive = "fielddata/pokemon_trade/fld_trade.narc";
inline constexpr std::size_t kRecordSize = 80;
inline constexpr std::size_t kTradeCount = 4;  // command 550's numbers 0-3
// The trainer's strings in message bank 370: the Pokémon's nickname at the trade's number, the trainer's name 4 on.
inline constexpr std::uint16_t kNameBank = 370;
inline constexpr std::size_t kTrainerNameOffset = 4;

struct Record {
	std::uint16_t species = 0;  // given
	std::array<std::uint8_t, 6> ivs{};  // HP, attack, defence, speed, special attack, special defence
	std::uint32_t trainerId = 0;
	std::array<std::uint8_t, 5> contest{};  // the five contest values, in the save's order
	std::uint32_t personality = 0;
	std::uint16_t item = 0;  // held
	std::uint8_t trainerGender = 0;  // 0 or 1, as the save's OT gender bit
	std::uint8_t language = 0;
	std::uint16_t wanted = 0;  // the species the trainer takes
	// Not read by the trade (trade.md): +0x1C, the ability the Pokémon gets in all four, and +0x44.
	std::uint32_t unread1C = 0, unread44 = 0;
	bool operator==(const Record &) const = default;
};

// Refuses a record of another size, a species of 0 or past the last, an IV past 31 and a field too wide for the save.
[[nodiscard]] Result<Record> readRecord(Bytes record);
// The kTradeCount records of kArchive. Refuses an archive with fewer members, and a record readRecord refuses.
[[nodiscard]] Result<std::vector<Record>> readRecords(const fs::Tree &tree);

}  // namespace pt::formats::trade
