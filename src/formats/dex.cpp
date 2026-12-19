#include "formats/dex.h"

#include <algorithm>
#include <format>

#include "rom/bytes.h"

namespace pt::formats::dex {
namespace {

std::unexpected<rom::Error> fail(std::string what) { return std::unexpected(rom::Error{"dex: " + std::move(what)}); }

// A list of species words: each 1-493 and once.
Result<Species> speciesList(Bytes data, std::string_view what) {
	if (data.size() % 2 != 0) {
		return fail(std::format("{} has an odd size", what));
	}
	Species out;
	std::vector<bool> listed(speciesCount + 1, false);
	for (std::size_t at = 0; at < data.size(); at += 2) {
		const std::uint16_t s = rom::le16(data, at);
		if (s == 0 || s > speciesCount || listed[s]) {
			return fail(std::format("{} lists species {} out of range or twice", what, s));
		}
		listed[s] = true;
		out.push_back(s);
	}
	return out;
}

}  // namespace

Result<Lists> readLists(std::span<const Bytes> m) {
	if (m.size() != listMembers) {
		return fail(std::format("{} list members, not {}", m.size(), listMembers));
	}
	constexpr std::size_t bySpecies = speciesCount + 1;
	for (std::size_t i = 0; i < 2; ++i) {
		if (m[i].size() != 4 * bySpecies) {
			return fail(std::format("member {} is not a u32 a species", i));
		}
	}
	if (m[2].size() != bySpecies) {
		return fail("member 2 is not a byte a species");
	}
	constexpr std::size_t kFirstSize = 3;
	for (std::size_t i = kFirstSize; i < kFirstSize + Lists{}.sizes.size(); ++i) {
		if (m[i].size() != 2 * bySpecies) {
			return fail(std::format("member {} is not a u16 a species", i));
		}
	}
	Lists l;
	for (std::size_t s = 0; s < bySpecies; ++s) {
		l.height.push_back(rom::le32(m[0], 4 * s));
		l.weight.push_back(rom::le32(m[1], 4 * s));
		if (m[2][s] >= shapeCount) {
			return fail(std::format("species {} has shape {}", s, m[2][s]));
		}
		l.shape.push_back(m[2][s]);
		for (std::size_t k = 0; k < l.sizes.size(); ++k) {
			l.sizes[k].push_back(rom::le16(m[kFirstSize + k], 2 * s));
		}
	}
	const auto list = [&](std::size_t i, Species &into) -> Result<void> {
		auto r = speciesList(m[i], std::format("member {}", i));
		if (!r) {
			return std::unexpected(r.error());
		}
		into = std::move(*r);
		return {};
	};
	const std::array<std::pair<std::size_t, Species *>, 7> named{
		{{11, &l.national}, {12, &l.regional}, {13, &l.byName}, {14, &l.heaviest}, {15, &l.lightest}, {16, &l.tallest},
		 {17, &l.shortest}}};
	for (const auto &[i, into] : named) {
		if (auto r = list(i, *into); !r) {
			return std::unexpected(r.error());
		}
	}
	std::size_t i = 18;
	for (const std::span<Species> groups :
		 std::array{std::span<Species>(l.initials), std::span<Species>(l.types), std::span<Species>(l.shapes)}) {
		for (Species &g : groups) {
			if (auto r = list(i++, g); !r) {
				return std::unexpected(r.error());
			}
		}
	}
	return l;
}

Result<Species> readRegionalOrder(Bytes data) {
	if (data.size() < 4) {
		return fail("the regional order is shorter than two words");
	}
	return speciesList(data.subspan(2), "the regional order");
}

Result<Areas> readAreas(std::span<const Bytes> m) {
	if (m.size() != areaFirst + areaGroups * areaSpecies) {
		return fail(std::format("{} area members, not {}", m.size(), areaFirst + areaGroups * areaSpecies));
	}
	Areas out;
	for (std::size_t g = 0; g < areaGroups; ++g) {
		out[g].resize(areaSpecies);
		for (std::size_t s = 0; s < areaSpecies; ++s) {
			const Bytes b = m[areaFirst + g * areaSpecies + s];
			if (b.empty() || b.size() % 4 != 0 || rom::le32(b, b.size() - 4) != 0) {
				return fail(std::format("area list {} of group {} does not end in a 0 word", s, g));
			}
			auto &list = out[g][s];
			for (std::size_t at = 0; at + 4 < b.size(); at += 4) {
				const std::uint32_t area = rom::le32(b, at);
				if (area == 0 || area >= areaLimit || (!list.empty() && area <= list.back())) {
					return fail(std::format("area list {} of group {} holds {} out of range or order", s, g, area));
				}
				list.push_back(static_cast<std::uint8_t>(area));
			}
		}
	}
	return out;
}

Record::Record() {
	caught.back() = seen.back() = 0xFF;  // Deoxys: no form seen
	unown.fill(0xFF);
}

Result<Record> readRecord(Bytes b) {
	if (b.size() != recordSize) {
		return fail(std::format("a Pokédex section of {} bytes, not {}", b.size(), recordSize));
	}
	if (rom::le32(b, 0) != recordMark) {
		return fail("the Pokédex section lacks its mark");
	}
	Record r;
	const auto copy = [&](std::size_t at, auto &to) { std::copy_n(b.begin() + static_cast<std::ptrdiff_t>(at), to.size(), to.begin()); };
	copy(0x04, r.caught);
	copy(0x44, r.seen);
	copy(0x84, r.gender);
	copy(0xC4, r.otherGender);
	r.spinda = rom::le32(b, 0x104);
	r.shellos = b[0x108];
	r.gastrodon = b[0x109];
	r.burmy = b[0x10A];
	r.wormadam = b[0x10B];
	copy(0x10C, r.unown);
	copy(0x128, r.languages);
	r.genderPage = b[0x318];
	r.foreignEntries = b[0x319];
	r.given = b[0x31A];
	r.national = b[0x31B];
	r.rotom = rom::le32(b, 0x31C);
	r.shaymin = b[0x320];
	r.giratina = b[0x321];
	copy(0x322, r.rest);
	return r;
}

std::array<std::uint8_t, recordSize> writeRecord(const Record &r) {
	std::array<std::uint8_t, recordSize> b{};
	const auto put32 = [&](std::size_t at, std::uint32_t v) {
		for (std::size_t i = 0; i < 4; ++i) {
			b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
		}
	};
	const auto copy = [&](std::size_t at, const auto &from) { std::ranges::copy(from, b.begin() + static_cast<std::ptrdiff_t>(at)); };
	put32(0, recordMark);
	copy(0x04, r.caught);
	copy(0x44, r.seen);
	copy(0x84, r.gender);
	copy(0xC4, r.otherGender);
	put32(0x104, r.spinda);
	b[0x108] = r.shellos;
	b[0x109] = r.gastrodon;
	b[0x10A] = r.burmy;
	b[0x10B] = r.wormadam;
	copy(0x10C, r.unown);
	copy(0x128, r.languages);
	b[0x318] = r.genderPage;
	b[0x319] = r.foreignEntries;
	b[0x31A] = r.given;
	b[0x31B] = r.national;
	put32(0x31C, r.rotom);
	b[0x320] = r.shaymin;
	b[0x321] = r.giratina;
	copy(0x322, r.rest);
	return b;
}

}  // namespace pt::formats::dex
