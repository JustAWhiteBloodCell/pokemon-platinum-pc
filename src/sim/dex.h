#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/dex.h"

// What the Pokédex screen lists from the seen and caught bits, and in what order (docs/re/pokedex.md, The list).
namespace pt::sim::dex {

using rom::Result;

// The save's seen or caught bits: species n at bit (n - 1) % 8 of byte (n - 1) / 8.
using Bits = std::array<std::uint8_t, 0x40>;

[[nodiscard]] bool marked(const Bits &bits, std::uint16_t species);
void mark(Bits &bits, std::uint16_t species, bool on = true);

enum class Sort : std::uint8_t { number, name, heaviest, lightest, tallest, shortest };

// The search page's choices. A filter of 0 keeps all; n picks formats::dex::Lists' group n - 1 (initials, types,
// shapes).
struct Search {
	Sort sort = Sort::number;
	std::uint8_t initials = 0, type1 = 0, type2 = 0, shape = 0;
	bool operator==(const Search &) const = default;
};

struct Entry {
	std::uint16_t species = 0;
	bool caught = false;  // else only seen
	bool operator==(const Entry &) const = default;
};

struct Listing {
	std::vector<Entry> entries;
	// The rows in order, each an index into `entries`, or none for a number not seen. With no search they follow the
	// whole order up to the last seen species; with one, they are the entries.
	std::vector<std::optional<std::uint16_t>> rows;
	[[nodiscard]] std::size_t caught() const;
	bool operator==(const Listing &) const = default;
};

// The regional order, or with `national` the national one, kept to the seen species; then the sort and the filters.
// The weight and height sorts and the type filters keep caught species only. `searching` is the screen's own
// search flag. Refused: a sort or filter number past its lists.
[[nodiscard]] Result<Listing> list(const formats::dex::Lists &lists, const Bits &seen, const Bits &caught,
                                   bool national, const Search &search, bool searching);

}  // namespace pt::sim::dex
