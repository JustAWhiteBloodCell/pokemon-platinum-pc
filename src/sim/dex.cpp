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

}  // namespace pt::sim::dex
