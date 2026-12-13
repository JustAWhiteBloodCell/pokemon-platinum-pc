#include "formats/encounters.h"

#include <format>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

constexpr std::size_t recordSize = 424;
constexpr std::size_t zoneSize = 24;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

// A species word: zero in an empty table, else the id in the low half with the high half zero.
Result<std::uint16_t> species(Bytes d, std::size_t at, std::size_t speciesCount, bool empty) {
	std::uint32_t v = le32(d, at);
	if (empty ? v != 0 : (v == 0 || v > speciesCount || v > 0xFFFF))
		return fail(std::format("encounters: species word {:#x} at {:#x} is not a species", v, at));
	return static_cast<std::uint16_t>(v);
}

Result<WaterTable> water(Bytes d, std::size_t at, std::size_t speciesCount) {
	WaterTable t;
	t.rate = le32(d, at);
	for (std::size_t k = 0; k < t.slots.size(); ++k) {
		std::size_t s = at + 4 + 8 * k;
		auto id = species(d, s + 4, speciesCount, t.rate == 0);
		if (!id)
			return std::unexpected(id.error());
		WaterSlot slot{d[s], d[s + 1], *id};
		bool empty = slot.maxLevel == 0 && slot.minLevel == 0 && slot.species == 0;
		if (d[s + 2] != 0 || d[s + 3] != 0 || (t.rate == 0) != empty ||
		    (!empty && (slot.minLevel < 1 || slot.minLevel > slot.maxLevel || slot.maxLevel > 100)))
			return fail(std::format("encounters: water slot at {:#x} is not a level range and a species", s));
		t.slots[k] = slot;
	}
	return t;
}

}  // namespace

Result<EncounterRecord> readEncounterRecord(Bytes d, std::size_t speciesCount) {
	if (d.size() != recordSize)
		return fail(std::format("encounters: a record of {} bytes, not 424", d.size()));
	EncounterRecord r;
	r.grassRate = le32(d, 0);
	bool none = r.grassRate == 0;
	for (std::size_t k = 0; k < 12; ++k) {
		std::uint32_t level = le32(d, 4 + 8 * k);
		auto id = species(d, 8 + 8 * k, speciesCount, none);
		if (!id)
			return std::unexpected(id.error());
		if (none ? level != 0 : (level < 1 || level > 100))
			return fail(std::format("encounters: grass slot {} level {}", k, level));
		r.grass[k] = {static_cast<std::uint8_t>(level), *id};
	}
	auto list = [&](auto &out, std::size_t at) -> Result<void> {
		for (std::size_t k = 0; k < out.size(); ++k) {
			auto id = species(d, at + 4 * k, speciesCount, none);
			if (!id)
				return std::unexpected(id.error());
			out[k] = *id;
		}
		return {};
	};
	for (auto r2 : {list(r.swarm, 0x64), list(r.day, 0x6C), list(r.night, 0x74), list(r.radar, 0x7C),
	                list(r.dualSlot, 0xA4)})
		if (!r2)
			return std::unexpected(r2.error());
	for (std::size_t k = 0; k < 2; ++k) {
		r.unknown8C[k] = le32(d, 0x8C + 4 * k);
		if (r.unknown8C[k] != 0 && r.unknown8C[k] != 100)
			return fail("encounters: word 0x8C or 0x90 not 0 or 100");
	}
	for (std::size_t at = 0x94; at < 0xA0; ++at)
		if (d[at] != 0)
			return fail("encounters: bytes 0x94-0x9F not zero");
	r.formIndex = le32(d, 0xA0);
	if (r.formIndex > 8)
		return fail("encounters: word 0xA0 past 8");
	WaterTable *tables[] = {&r.surf, &r.unusedF8, &r.oldRod, &r.goodRod, &r.superRod};
	for (std::size_t k = 0; k < 5; ++k) {
		auto t = water(d, 0xCC + 44 * k, speciesCount);
		if (!t)
			return std::unexpected(t.error());
		*tables[k] = *t;
	}
	return r;
}

Result<std::vector<Zone>> readZones(Bytes arm9, const ZoneLimits &limits) {
	if (!fits(arm9, kZoneTable.offset, zoneSize * zoneCount))
		return fail("zones: the zone table is not inside the ARM9 code");
	std::vector<Zone> zones;
	for (std::size_t z = 0; z < zoneCount; ++z) {
		std::size_t at = kZoneTable.offset + zoneSize * z;
		Zone zone;
		zone.area = arm9[at];
		zone.unknown1 = arm9[at + 1];
		zone.matrix = le16(arm9, at + 2);
		zone.script = le16(arm9, at + 4);
		zone.levelScript = le16(arm9, at + 6);
		zone.messages = le16(arm9, at + 8);
		zone.music = {le16(arm9, at + 0x0A), le16(arm9, at + 0x0C)};
		zone.encounters = le16(arm9, at + 0x0E);
		zone.events = le16(arm9, at + 0x10);
		for (std::size_t k = 0; k < 6; ++k)
			zone.rest[k] = arm9[at + 0x12 + k];
		if (zone.area >= limits.areas || zone.matrix >= limits.matrices || zone.script >= limits.scripts ||
		    zone.levelScript >= limits.scripts || zone.messages >= limits.messageBanks ||
		    zone.events >= limits.eventFiles ||
		    (zone.encounters != Zone::noEncounters && zone.encounters >= limits.encounterRecords))
			return fail(std::format("zones: zone {} names a member past its archive", z));
		zones.push_back(zone);
	}
	return zones;
}

Result<std::array<std::uint16_t, kSwarmZones>> parseSwarmZones(Bytes table) {
	constexpr std::size_t kEntry = 4;
	if (table.size() < kSwarmZones * kEntry) {
		return std::unexpected(Error{"the swarm table is cut short"});
	}
	std::array<std::uint16_t, kSwarmZones> zones{};
	for (std::size_t i = 0; i < kSwarmZones; ++i) {
		const std::uint32_t zone = rom::le32(table, i * kEntry);
		if (zone >= zoneCount) {
			return std::unexpected(Error{std::format("swarm table entry {} names zone {}, past the zones", i, zone)});
		}
		zones[i] = static_cast<std::uint16_t>(zone);
	}
	return zones;
}

Result<std::array<std::uint16_t, kGardenSpecies>> parseGardenSpecies(Bytes table, std::size_t speciesCount) {
	constexpr std::size_t kEntry = 4;
	if (table.size() < kGardenSpecies * kEntry) {
		return std::unexpected(Error{"the garden's species are cut short"});
	}
	std::array<std::uint16_t, kGardenSpecies> species{};
	for (std::size_t i = 0; i < kGardenSpecies; ++i) {
		const std::uint32_t s = rom::le32(table, i * kEntry);
		if (s == 0 || s > speciesCount) {
			return std::unexpected(Error{std::format("the garden's species {} is {}, not a species", i, s)});
		}
		species[i] = static_cast<std::uint16_t>(s);
	}
	return species;
}

Result<std::array<std::uint16_t, kSwarmZones>> readSwarmZones(const rom::Image &image) {
	auto table = rom::codeAt(image, kSwarmTable, kSwarmZones * 4);
	if (!table) {
		return std::unexpected(table.error());
	}
	return parseSwarmZones(*table);
}

Result<std::vector<std::uint8_t>> readZoneBytes(const rom::Image &image) {
	auto table = rom::codeAt(image, kZoneTable, kZoneHeaderSize * zoneCount);
	if (!table) {
		return std::unexpected(table.error());
	}
	std::vector<std::uint8_t> bytes(zoneCount);
	for (std::size_t z = 0; z < zoneCount; ++z) {
		bytes[z] = (*table)[kZoneHeaderSize * z + kZoneByteAt];
	}
	return bytes;
}

}  // namespace pt::formats
