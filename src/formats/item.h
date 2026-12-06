#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "rom/bytes.h"
#include "rom/rom.h"

// Item records (docs/re/items.md). Which record an item number reads is a harness question; records are by their
// number in the archive. Fields are named by what the layout shows; their effects are mostly unknown.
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
};

[[nodiscard]] Result<Item> readItem(Bytes record);

}  // namespace pt::formats::item
