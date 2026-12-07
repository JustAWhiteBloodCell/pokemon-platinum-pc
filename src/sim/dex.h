#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/dex.h"

// What the Pokédex screen lists from the seen and caught bits, and in what order (docs/re/pokedex.md, The list).
namespace pt::sim::dex {

using rom::Result;

using formats::dex::Bits;
using formats::dex::Record;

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

// The area groups the area page loads, in order: by the time, 0-2; then 5 + the time; then 3, or with the national
// flag 4; then 8, or 9.
[[nodiscard]] std::array<std::uint8_t, 4> areaGroups(std::uint8_t time, bool national);

// The pl_msg banks the entry page reads, message = the species (docs/re/pokedex.md, The text).
struct EntryText {
	std::uint16_t entry = 0, category = 0, height = 0, weight = 0;
	bool operator==(const EntryText &) const = default;
};

// For an entry in `language` (a language code: 1, 2, 3, 4, 5 or 7; 2 the game's own). The height and weight follow
// Giratina's first-seen form. Refused: another code.
[[nodiscard]] Result<EntryText> entryText(const Record &r, std::uint8_t language);

// A Pokémon seen or caught: its gender 0 male, 1 female, 2 none; its form (Unown's letter); its language code.
struct Sighting {
	std::uint16_t species = 0;
	std::uint32_t personality = 0;
	std::uint8_t gender = 0, form = 0, language = 2;
	bool operator==(const Sighting &) const = default;
};

// The gender of a species with this ratio (species.md, gender ratio) and personality.
[[nodiscard]] std::uint8_t genderOf(std::uint8_t ratio, std::uint32_t personality);

// The records a sighting writes (docs/re/pokedex.md, The save): on the first, the gender into both gender bits and
// Spinda's personality; later, another gender into the second bit; then the form; then the seen bit. A catch also
// sets the language's bit and the caught bit. A species outside 1-493 changes nothing.
void see(Record &r, const Sighting &s);
void recordCatch(Record &r, const Sighting &s);

}  // namespace pt::sim::dex
