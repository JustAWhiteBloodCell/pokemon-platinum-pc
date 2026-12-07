#include "formats/item.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::formats::item {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

constexpr std::uint8_t noType = 31;

}  // namespace

Result<Item> readItem(Bytes r) {
	if (r.size() != recordSize) {
		return fail("item: a record of " + std::to_string(r.size()) + " bytes, not 34");
	}
	Item it;
	it.price = rom::le16(r, 0);
	it.holdEffect = r[2];
	it.holdParameter = r[3];
	it.byte4 = r[4];
	it.byte5 = r[5];
	it.throwPower = r[6];
	it.naturalPower = r[7];
	const std::uint16_t word = rom::le16(r, 8);
	const auto type = static_cast<std::uint8_t>(word & 31);
	it.flags = static_cast<std::uint16_t>(word & ~31u);
	it.fieldUse = r[10];
	it.battleUse = r[11];
	it.partyUse = r[12] != 0;
	std::copy(r.begin() + 14, r.begin() + 32, it.partyParameters.begin());
	const bool empty = std::all_of(r.begin(), r.end(), [](std::uint8_t b) { return b == 0; });
	if (empty) {
		return it;  // record 0
	}
	if ((it.naturalPower == 0) != (type == noType) || (type != noType && type >= 18) || r[11] > 3 || r[12] > 1 ||
		r[13] != 0 || r[32] != 0 || r[33] != 0) {
		return fail("item: a field out of its range");
	}
	if (type != noType) {
		it.naturalType = type;
	}
	return it;
}

Result<std::vector<std::uint16_t>> readTable(Bytes arm9, std::uint32_t ramAddress, std::size_t records) {
	if (tableAddress < ramAddress || !rom::fits(arm9, tableAddress - ramAddress, itemCount * tableEntrySize)) {
		return fail("item: the item table lies outside the ARM9 code");
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < itemCount; ++i) {
		const std::uint16_t record = rom::le16(arm9, tableAddress - ramAddress + i * tableEntrySize);
		if (record >= records) {
			return fail("item: item " + std::to_string(i) + " names record " + std::to_string(record) + " of " +
						std::to_string(records));
		}
		out.push_back(record);
	}
	return out;
}

Result<std::array<std::uint16_t, machineCount>> readMachineMoves(Bytes arm9, std::uint32_t ramAddress, std::size_t moves) {
	if (machineMovesAddress < ramAddress || !rom::fits(arm9, machineMovesAddress - ramAddress, 2 * machineCount)) {
		return fail("item: the TMs' move table lies outside the ARM9 code");
	}
	std::array<std::uint16_t, machineCount> out{};
	for (std::size_t i = 0; i < machineCount; ++i) {
		out[i] = rom::le16(arm9, machineMovesAddress - ramAddress + 2 * i);
		if (out[i] == 0 || out[i] >= moves) {
			return fail("item: item " + std::to_string(firstMachine + i) + " teaches move " + std::to_string(out[i]) +
						" of " + std::to_string(moves));
		}
	}
	return out;
}

Result<std::vector<std::uint16_t>> readMartList(Bytes arm9, std::uint32_t ramAddress, std::size_t list) {
	if (list >= martListCount) {
		return fail("item: mart list " + std::to_string(list) + " of " + std::to_string(martListCount));
	}
	if (martListsAddress < ramAddress || !rom::fits(arm9, martListsAddress - ramAddress, 4 * martListCount)) {
		return fail("item: the mart lists' table lies outside the ARM9 code");
	}
	const std::uint32_t at = rom::le32(arm9, martListsAddress - ramAddress + 4 * list);
	if (at < ramAddress || (at - ramAddress) % 2 != 0) {
		return fail("item: mart list " + std::to_string(list) + " points outside the ARM9 code");
	}
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0;; ++i) {
		if (!rom::fits(arm9, at - ramAddress + 2 * i, 2)) {
			return fail("item: mart list " + std::to_string(list) + " runs past the ARM9 code");
		}
		const std::uint16_t item = rom::le16(arm9, at - ramAddress + 2 * i);
		if (item == 0xFFFF) {
			return out;
		}
		if (i == martListLimit) {
			return fail("item: mart list " + std::to_string(list) + " has no end within " +
			            std::to_string(martListLimit) + " items");
		}
		if (item == 0 || item >= itemCount) {
			return fail("item: mart list " + std::to_string(list) + " names item " + std::to_string(item));
		}
		out.push_back(item);
	}
}

}  // namespace pt::formats::item
