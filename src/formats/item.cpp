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

}  // namespace pt::formats::item
