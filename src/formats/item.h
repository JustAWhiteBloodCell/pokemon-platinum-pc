#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// Item records (docs/re/items.md), and the ARM9 table from an item number to its record. Fields are named by what the
// layout shows; their effects are mostly unknown.
namespace pt::formats::item {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr std::size_t recordSize = 34;

struct Item {
	std::uint16_t price = 0;
	std::uint8_t holdEffect = 0, holdParameter = 0;
	std::uint8_t byte4 = 0, byte5 = 0;  // small numbers, mostly 0 (items.md)
	std::uint8_t throwPower = 0;
	std::uint8_t naturalPower = 0;
	std::optional<std::uint8_t> naturalType;  // a type when naturalPower is not 0
	std::uint16_t flags = 0;                  // bits 5-15 of the word at 8
	std::uint8_t fieldUse = 0, battleUse = 0;
	bool partyUse = false;
	std::array<std::uint8_t, 18> partyParameters{};  // bytes 14-31
	// The bag pocket it goes in, as formats::Pocket numbers them (items.md, Bag pocket).
	std::uint8_t pocket() const { return static_cast<std::uint8_t>(flags >> 7 & 15); }
};

[[nodiscard]] Result<Item> readItem(Bytes record);

// Items 0-467, each an 8-byte entry of the ARM9 table whose first u16 is the item's record (items.md).
inline constexpr std::uint32_t tableAddress = 0x020F0CC4;
inline constexpr std::size_t itemCount = 468, tableEntrySize = 8;

// The move each TM and HM teaches, items 328-427 in order: a u16 each, just before the item table (items.md).
inline constexpr std::uint32_t machineMovesAddress = 0x020F0BFC;
inline constexpr std::uint16_t firstMachine = 328;
inline constexpr std::size_t machineCount = 100;

// Refuses a table outside the code, and a move of 0 or of `moves` or more.
[[nodiscard]] Result<std::array<std::uint16_t, machineCount>> readMachineMoves(Bytes arm9, std::uint32_t ramAddress,
                                                                               std::size_t moves);

// The mart lists command 328 opens (items.md, Mart lists): a word per list in this ARM9 table holds the RAM address of
// its item numbers, u16 each, ended by 0xFFFF.
inline constexpr rom::CodeTable kMartLists{std::nullopt, 0x100B1C};
inline constexpr std::size_t martListCount = 20, martListLimit = 64;

// List `list`'s items, from the ARM9 code, which loads at `ramAddress`. Refuses a list number of martListCount or more, a
// table or pointer outside the code, a list with no end within martListLimit items, and an item 0 or of itemCount or
// more.
[[nodiscard]] Result<std::vector<std::uint16_t>> readMartList(Bytes arm9, std::uint32_t ramAddress, std::size_t list);

// The record of each item, from the ARM9 code loaded at `ramAddress`. Refuses a table outside the code and a record
// number of `records` or more.
[[nodiscard]] Result<std::vector<std::uint16_t>> readTable(Bytes arm9, std::uint32_t ramAddress, std::size_t records);

}  // namespace pt::formats::item
