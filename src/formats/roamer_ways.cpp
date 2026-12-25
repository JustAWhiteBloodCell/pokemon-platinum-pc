#include "formats/roamer_ways.h"

#include <algorithm>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <utility>

namespace pt::formats {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{"the roaming Pokémon's zones: " + std::move(message)});
}

}  // namespace

rom::Result<RoamerWays> parseRoamerWays(rom::Bytes zones, rom::Bytes neighbours) {
	if (zones.size() < kRoamerZones * kRoamerZoneBytes || neighbours.size() < kRoamerZones * kRoamerNeighbourBytes) {
		return fail("a table is cut short");
	}
	RoamerWays ways;
	for (std::size_t entry = 0; entry < kRoamerZones; ++entry) {
		const std::uint32_t zone = rom::le32(zones, entry * kRoamerZoneBytes);
		const auto before = std::span(ways.zones).first(entry);
		if (zone > std::numeric_limits<std::uint16_t>::max() ||
			std::ranges::contains(before, static_cast<std::uint16_t>(zone))) {
			return fail(std::format("entry {} is zone {}, too large or there twice", entry, zone));
		}
		ways.zones[entry] = static_cast<std::uint16_t>(zone);
		const std::size_t row = entry * kRoamerNeighbourBytes;
		const std::uint16_t count = rom::le16(neighbours, row);
		if (count == 0 || count > kRoamerNeighbours) {
			return fail(std::format("entry {} has {} neighbours", entry, count));
		}
		std::vector<std::uint8_t> &near = ways.neighbours[entry];
		for (std::size_t i = 1; i <= count; ++i) {
			const std::uint16_t next = rom::le16(neighbours, row + 2 * i);
			if (next >= kRoamerZones || std::ranges::contains(near, static_cast<std::uint8_t>(next))) {
				return fail(std::format("entry {} has neighbour {}, past the table or there twice", entry, next));
			}
			near.push_back(static_cast<std::uint8_t>(next));
		}
	}
	return ways;
}

rom::Result<RoamerWays> readRoamerWays(const rom::Image &image) {
	auto zones = rom::codeAt(image, kRoamerZoneTable, kRoamerZones * kRoamerZoneBytes);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	auto neighbours = rom::codeAt(image, kRoamerNeighbourTable, kRoamerZones * kRoamerNeighbourBytes);
	if (!neighbours) {
		return std::unexpected(neighbours.error());
	}
	return parseRoamerWays(*zones, *neighbours);
}

}  // namespace pt::formats
