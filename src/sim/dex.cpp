#include "sim/dex.h"

#include <algorithm>
#include <format>

namespace pt::sim::dex {
namespace {

std::unexpected<rom::Error> fail(std::string what) { return std::unexpected(rom::Error{"dex: " + std::move(what)}); }

// Keeps the working list's species that `by` holds and `keep` has, in the working order or, with `reorder`, in `by`'s.
void step(std::vector<std::uint16_t> &work, const formats::dex::Species &by, const Bits &keep, bool reorder) {
	std::array<bool, formats::dex::speciesCount + 1> in{}, listed{};
	const auto valid = [&](std::uint16_t s) { return s < in.size(); };
	for (const std::uint16_t s : work) {
		in[s] = true;
	}
	for (const std::uint16_t s : by) {
		if (valid(s)) {
			listed[s] = marked(keep, s);
		}
	}
	if (reorder) {
		work.clear();
		for (const std::uint16_t s : by) {
			if (valid(s) && in[s] && listed[s]) {
				work.push_back(s);
			}
		}
	} else {
		std::erase_if(work, [&](std::uint16_t s) { return !listed[s]; });
	}
}

}  // namespace

bool marked(const Bits &bits, std::uint16_t species) {
	const std::size_t i = species - 1u;
	return species >= 1 && i < bits.size() * 8 && (bits[i / 8] >> i % 8 & 1);
}

void mark(Bits &bits, std::uint16_t species, bool on) {
	const std::size_t i = species - 1u;
	if (species < 1 || i >= bits.size() * 8) {
		return;
	}
	const auto bit = static_cast<std::uint8_t>(1u << i % 8);
	auto &b = bits[i / 8];
	b = static_cast<std::uint8_t>(on ? b | bit : b & ~bit);
}

std::size_t Listing::caught() const { return static_cast<std::size_t>(std::ranges::count(entries, true, &Entry::caught)); }

Result<Listing> list(const formats::dex::Lists &lists, const Bits &seen, const Bits &caughtBits, bool national,
                     const Search &search, bool searching) {
	using formats::dex::Species;
	const auto sortIndex = static_cast<std::size_t>(search.sort);
	if (sortIndex > static_cast<std::size_t>(Sort::shortest) || search.initials > lists.initials.size() ||
	    search.type1 > lists.types.size() || search.type2 > lists.types.size() || search.shape > lists.shapes.size()) {
		return fail(std::format("no list for sort {}, initials {}, types {} and {}, shape {}", sortIndex,
		                        search.initials, search.type1, search.type2, search.shape));
	}
	Bits caught{};
	for (std::size_t i = 0; i < caught.size(); ++i) {
		caught[i] = static_cast<std::uint8_t>(caughtBits[i] & seen[i]);
	}
	const Species &base = national ? lists.national : lists.regional;
	std::vector<std::uint16_t> work;
	std::ranges::copy_if(base, std::back_inserter(work),
	                     [&](std::uint16_t s) { return s <= formats::dex::speciesCount && marked(seen, s); });
	const std::array<const Species *, 6> sorts{nullptr,          &lists.byName,  &lists.heaviest,
	                                           &lists.lightest, &lists.tallest, &lists.shortest};
	if (search.sort != Sort::number) {
		step(work, *sorts[sortIndex], search.sort == Sort::name ? seen : caught, true);
	}
	if (search.initials) {
		step(work, lists.initials[search.initials - 1u], seen, false);
	}
	for (const std::uint8_t t : {search.type1, search.type2}) {
		if (t) {
			step(work, lists.types[t - 1u], caught, false);
		}
	}
	if (search.shape) {
		step(work, lists.shapes[search.shape - 1u], seen, false);
	}

	Listing out;
	for (const std::uint16_t s : work) {
		out.entries.push_back({s, marked(caught, s)});
	}
	if (out.entries.empty()) {
		return out;
	}
	if (searching || search != Search{}) {
		for (std::size_t i = 0; i < out.entries.size(); ++i) {
			out.rows.emplace_back(static_cast<std::uint16_t>(i));
		}
		return out;
	}
	std::size_t next = 0;
	for (const std::uint16_t s : base) {
		if (next == out.entries.size()) {
			break;
		}
		if (out.entries[next].species == s) {
			out.rows.emplace_back(static_cast<std::uint16_t>(next++));
		} else {
			out.rows.emplace_back();
		}
	}
	return out;
}

namespace {

constexpr std::uint16_t unown = 201, spinda = 327, deoxys = 386, burmy = 412, wormadam = 413, shellos = 422,
                        gastrodon = 423, rotom = 479, giratina = 487, shaymin = 492;

// Two forms of a bit each: the first seen in both bits, another in the second.
void twoForms(std::uint8_t &b, std::uint8_t form, bool first) {
	const auto f = static_cast<std::uint8_t>(form & 1);
	if (first) {
		b = static_cast<std::uint8_t>((b & ~3u) | f | f << 1);
	} else if ((b & 1) == (b >> 1 & 1) && f != (b & 1)) {
		b = static_cast<std::uint8_t>((b & ~2u) | f << 1);
	}
}

// `count` slots of `width` bits from bit 0, all ones empty: the form goes in the first empty one unless a slot holds it.
template <class T> void slots(T &v, unsigned width, unsigned count, std::uint8_t form) {
	const auto mask = static_cast<T>((1u << width) - 1);
	for (unsigned i = 0; i < count; ++i) {
		const auto slot = static_cast<T>(v >> (i * width) & mask);
		if (slot == (form & mask)) {
			return;
		}
		if (slot == mask) {
			v = static_cast<T>((v & ~(mask << (i * width))) | (form & mask) << (i * width));
			return;
		}
	}
}

void forms(Record &r, const Sighting &s, bool first) {
	switch (s.species) {
	case unown:
		if (std::ranges::find(r.unown, s.form) == r.unown.end()) {
			if (auto empty = std::ranges::find(r.unown, std::uint8_t{0xFF}); empty != r.unown.end()) {
				*empty = s.form;
			}
		}
		break;
	case shellos: twoForms(r.shellos, s.form, first); break;
	case gastrodon: twoForms(r.gastrodon, s.form, first); break;
	case shaymin: twoForms(r.shaymin, s.form, first); break;
	case giratina: twoForms(r.giratina, s.form, first); break;
	case burmy: slots(r.burmy, 2, 3, s.form); break;
	case wormadam: slots(r.wormadam, 2, 3, s.form); break;
	case rotom: slots(r.rotom, 3, 6, s.form); break;
	case deoxys: {
		std::uint16_t v = static_cast<std::uint16_t>(r.caught.back() | r.seen.back() << 8);
		slots(v, 4, 4, s.form);
		r.caught.back() = static_cast<std::uint8_t>(v);
		r.seen.back() = static_cast<std::uint8_t>(v >> 8);
		break;
	}
	default: break;
	}
}

void sighted(Record &r, const Sighting &s) {
	const std::uint8_t g = s.gender == 1 ? 1 : 0;
	const bool first = !marked(r.seen, s.species);
	if (first) {
		mark(r.gender, s.species, g);
		mark(r.otherGender, s.species, g);
		if (s.species == spinda) {
			r.spinda = s.personality;
		}
	} else if (g != marked(r.gender, s.species)) {
		mark(r.otherGender, s.species, g);
	}
	forms(r, s, first);
}

}  // namespace

Result<EntryText> entryText(const Record &r, std::uint8_t language) {
	constexpr std::array<std::pair<std::uint8_t, std::uint16_t>, 6> entries{
		{{1, 705}, {2, 706}, {3, 701}, {4, 703}, {5, 702}, {7, 704}}};
	const auto at = std::ranges::find(entries, language, &std::pair<std::uint8_t, std::uint16_t>::first);
	if (at == entries.end()) {
		return fail(std::format("no entry text for language code {}", language));
	}
	const bool origin = marked(r.seen, 487) && (r.giratina & 1) != 0;  // first seen in form 1
	return EntryText{at->second, 711, static_cast<std::uint16_t>(origin ? 709 : 710),
	                 static_cast<std::uint16_t>(origin ? 707 : 708)};
}

std::array<std::uint8_t, 4> areaGroups(std::uint8_t time, bool national) {
	return {time, static_cast<std::uint8_t>(5 + time), static_cast<std::uint8_t>(national ? 4 : 3),
	        static_cast<std::uint8_t>(national ? 9 : 8)};
}

std::uint8_t genderOf(std::uint8_t ratio, std::uint32_t personality) {
	if (ratio == 255) {
		return 2;
	}
	return ratio == 254 ? 1 : ratio == 0 ? 0 : static_cast<std::uint8_t>((personality & 0xFF) < ratio);
}

void see(Record &r, const Sighting &s) {
	if (s.species < 1 || s.species > formats::dex::speciesCount) {
		return;
	}
	sighted(r, s);
	mark(r.seen, s.species);
}

void recordCatch(Record &r, const Sighting &s) {
	if (s.species < 1 || s.species > formats::dex::speciesCount) {
		return;
	}
	sighted(r, s);
	constexpr std::array<std::uint8_t, 6> codes{1, 2, 3, 5, 4, 7};  // Japanese, English, French, German, Italian, Spanish
	if (auto at = std::ranges::find(codes, s.language); at != codes.end()) {
		r.languages[s.species] |= static_cast<std::uint8_t>(1u << (at - codes.begin()));
	}
	mark(r.caught, s.species);
	mark(r.seen, s.species);
}

}  // namespace pt::sim::dex
