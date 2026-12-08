#include "formats/species.h"

#include <format>

namespace pt::formats {
namespace {

using rom::le16;
using rom::le32;

constexpr std::size_t recordSize = 44;
constexpr std::uint8_t typeCount = 18;
constexpr std::uint16_t methodCount = 27;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

bool knownGenderRatio(std::uint8_t v) {
	for (int ok : {0, 31, 63, 127, 191, 254, 255})
		if (v == ok)
			return true;
	return false;
}

}  // namespace

Result<SpeciesRecord> readSpecies(Bytes d, std::size_t itemCount) {
	if (d.size() != recordSize)
		return fail(std::format("species: a record of {} bytes, not 44", d.size()));
	SpeciesRecord r;
	for (std::size_t k = 0; k < 6; ++k)
		r.baseStats[k] = d[k];
	r.types = {d[6], d[7]};
	r.catchRate = d[8];
	r.experienceYield = d[9];
	r.effortYield = le16(d, 0x0A);
	r.heldItems = {le16(d, 0x0C), le16(d, 0x0E)};
	r.genderRatio = d[0x10];
	r.eggCycles = d[0x11];
	r.friendship = d[0x12];
	r.growthRate = d[0x13];
	r.eggGroups = {d[0x14], d[0x15]};
	r.abilities = {d[0x16], d[0x17]};
	r.safariFlee = d[0x18];
	r.colour = d[0x19];
	for (std::size_t k = 0; k < 13; ++k)
		r.machineMoves[k] = d[0x1C + k];
	if (r.types[0] >= typeCount || r.types[1] >= typeCount)
		return fail("species: a type id past 17");
	if (r.effortYield >= 0x1000 || r.heldItems[0] >= itemCount || r.heldItems[1] >= itemCount)
		return fail("species: effort yield past 12 bits, or a held item past the items");
	if (!knownGenderRatio(r.genderRatio) || r.growthRate > 5 || r.eggGroups[0] > 15 || r.eggGroups[1] > 15)
		return fail("species: gender ratio, growth rate or egg group outside the values the ROM uses");
	if (d[0x1A] != 0 || d[0x1B] != 0 || r.machineMoves[12] >= 16 || d[0x29] != 0 || d[0x2A] != 0 || d[0x2B] != 0)
		return fail("species: bytes the spec says are zero are not");
	return r;
}

Result<ExperienceTable> readExperienceTable(Bytes d) {
	ExperienceTable t{};
	if (d.size() != 4 * t.size())
		return fail("experience: a table is not 101 words");
	for (std::size_t k = 0; k < t.size(); ++k)
		t[k] = le32(d, 4 * k);
	if (t[0] != 0 || t[1] != 0)
		return fail("experience: levels 0 and 1 need experience");
	for (std::size_t k = 2; k < t.size(); ++k)
		if (t[k] <= t[k - 1])
			return fail(std::format("experience: level {} needs no more than level {}", k, k - 1));
	return t;
}

Result<std::vector<std::uint16_t>> readRegionalDex(Bytes d, std::size_t speciesCount) {
	if (d.size() != 2 * (speciesCount + 1))
		return fail(std::format("regional Pokédex: not {} words", speciesCount + 1));
	std::vector<std::uint16_t> out(speciesCount + 1);
	std::vector<bool> taken(speciesCount + 1);
	for (std::size_t k = 0; k < out.size(); ++k) {
		out[k] = le16(d, 2 * k);
		if (out[k] == 0)
			continue;
		if (k == 0 || out[k] > speciesCount || taken[out[k]])
			return fail(std::format("regional Pokédex: species {} has number {}, not a free one", k, out[k]));
		taken[out[k]] = true;
	}
	return out;
}

Result<std::vector<Evolution>> readEvolutions(Bytes d, std::size_t speciesCount) {
	if (d.size() != recordSize || d[42] != 0 || d[43] != 0)
		return fail("evolutions: not seven 6-byte entries and two zero bytes");
	std::vector<Evolution> out;
	bool ended = false;
	for (std::size_t k = 0; k < 7; ++k) {
		Evolution e{le16(d, 6 * k), le16(d, 6 * k + 2), le16(d, 6 * k + 4)};
		if ((e.method == 0) != (e.target == 0) || e.method >= methodCount || e.target > speciesCount)
			return fail(std::format("evolutions: entry {} has a bad method or target", k));
		if (e.method == 0) {
			ended = true;
		} else if (ended) {
			return fail("evolutions: a used entry after an empty one");
		} else {
			out.push_back(e);
		}
	}
	return out;
}

Result<std::vector<LearnedMove>> readLearnset(Bytes d, std::size_t moveCount) {
	std::vector<LearnedMove> out;
	for (std::size_t at = 0; at + 2 <= d.size(); at += 2) {
		std::uint16_t w = le16(d, at);
		if (w == 0xFFFF) {
			std::size_t end = at + 2;
			if (d.size() != (end + 3) / 4 * 4)
				return fail("learnset: padding after the end is not up to a multiple of 4");
			for (std::size_t k = end; k < d.size(); ++k)
				if (d[k] != 0)
					return fail("learnset: padding after the end is not zero");
			return out;
		}
		LearnedMove m{static_cast<std::uint8_t>(w >> 9), static_cast<std::uint16_t>(w & 0x1FF)};
		if (m.level < 1 || m.level > 100 || m.move == 0 || m.move >= moveCount)
			return fail(std::format("learnset: entry {:#06x} is not a level 1-100 and a move", w));
		out.push_back(m);
	}
	return fail("learnset: no FFFF end");
}

std::uint8_t genderOf(std::uint8_t ratio, std::uint32_t personality) {
	constexpr std::uint32_t kGenderByte = 0xFF;
	if (ratio == kNoGender) {
		return kGenderless;
	}
	if (ratio == kAlwaysFemale || ratio == kAlwaysMale) {
		return ratio == kAlwaysFemale ? kFemale : kMale;
	}
	return (personality & kGenderByte) < ratio ? kFemale : kMale;
}

}  // namespace pt::formats
