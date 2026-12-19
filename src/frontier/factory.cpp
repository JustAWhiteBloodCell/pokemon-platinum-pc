#include "frontier/factory.h"

#include "frontier/engine.h"

#include <algorithm>
#include <format>
#include <utility>
#include <vector>

#include "script/tower_team.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// One draw of the field generator: its high half (docs/re/rng.md).
std::uint16_t fieldDraw(std::uint32_t &seed) {
	constexpr std::uint32_t kMultiplier = 0x41C64E6Du, kIncrement = 0x6073u, kHighShift = 16;
	seed = seed * kMultiplier + kIncrement;
	return static_cast<std::uint16_t>(seed >> kHighShift);
}

// The trainers' range for a round (frontier-factory.md, A new set): [lo, hi), the last battle's (positions 6 and 13)
// from its own row. Rounds past the last row use it. Round 0's are `confirmed`; the others are the explainer's
// reading (factory-battle-setup.txt part 2).
struct Range {
	std::uint16_t lo, hi;
};
constexpr std::array<Range, 8> kNormalTrainers{
	{{0, 99}, {80, 119}, {100, 139}, {120, 159}, {140, 179}, {160, 199}, {180, 219}, {200, 299}}};
constexpr std::array<Range, 8> kLastTrainers{
	{{100, 119}, {120, 139}, {140, 159}, {160, 179}, {180, 199}, {200, 219}, {220, 239}, {200, 299}}};
constexpr std::array<std::size_t, 2> kLastPositions{6, 13};
constexpr std::uint8_t kSetBattles = 7;
// Thorton, the Factory's leader, by battle number 7 × round + position + 1, in the modes without a partner (the
// explainer's reading, not run; whether his place still takes a draw is a `guess`).
struct Leader {
	unsigned number;
	std::uint16_t trainer;
};
constexpr std::array<Leader, 2> kLeaders{{{21, 309}, {49, 310}}};
constexpr std::uint8_t kFirstPartnerMode = 2;

// A row of sets: the sets lo-hi at IVs `ivs`; the rentals of a row that `promotes` take their last picks from the
// next row as the trades grow. A foe's row is the first whose `key` is above its trainer.
struct Row {
	std::uint16_t key, lo, hi;
	std::uint8_t ivs;
	bool promotes;
};
constexpr std::array<Row, 10> kLevel50{{{100, 1, 150, 0, true},
										{120, 151, 250, 4, true},
										{140, 251, 350, 8, true},
										{160, 351, 486, 12, true},
										{180, 487, 622, 16, true},
										{200, 623, 758, 20, true},
										{220, 759, 894, 24, true},
										{300, 351, 950, 31, false},
										{310, 351, 486, 12, false},
										{311, 351, 486, 31, false}}};
constexpr std::array<Row, 8> kOpenRentals{{{100, 351, 486, 0, true},
										   {120, 487, 622, 4, true},
										   {140, 623, 758, 8, true},
										   {160, 759, 894, 12, true},
										   {180, 623, 950, 16, true},
										   {200, 623, 950, 20, true},
										   {220, 623, 950, 24, true},
										   {300, 351, 950, 31, false}}};
constexpr std::array<Row, 10> kOpenFoes{{{100, 351, 486, 0, true},
										 {120, 487, 622, 4, true},
										 {140, 623, 758, 8, true},
										 {160, 759, 894, 12, true},
										 {180, 351, 950, 16, true},
										 {200, 351, 950, 20, true},
										 {220, 351, 950, 24, true},
										 {300, 351, 950, 31, false},
										 {310, 759, 950, 12, false},
										 {311, 759, 950, 31, false}}};
// The rentals' rows are read by round, at most this one (the < 300 row).
constexpr std::size_t kLastRentalRow = 7;
// How many of the six rentals come from the next row: the trades made, against these bounds.
constexpr std::array<std::uint16_t, 5> kPromotions{6, 13, 20, 27, 34};

std::uint16_t trainerAt(const FactoryWork &w, std::size_t position, std::uint16_t draw) {
	const std::size_t round = std::min<std::size_t>(w.setsCleared, kNormalTrainers.size() - 1);
	const unsigned number = static_cast<unsigned>(kSetBattles * round + position + 1);
	if (w.mode < kFirstPartnerMode) {
		if (const auto leader = std::ranges::find(kLeaders, number, &Leader::number); leader != kLeaders.end()) {
			return leader->trainer;
		}
	}
	const Range r = std::ranges::contains(kLastPositions, position) ? kLastTrainers[round] : kNormalTrainers[round];
	return static_cast<std::uint16_t>(r.lo + draw % (r.hi - r.lo));
}

// One pick from `row`: hi - rand % (hi - lo + 1).
std::uint16_t setIn(const Row &row, std::uint32_t &seed) {
	return static_cast<std::uint16_t>(row.hi - fieldDraw(seed) % (row.hi - row.lo + 1));
}

// Picks `count` sets, the k-th from rowOf(k), drawn again while its species or item is one in `taken` or an earlier
// pick's; adds each pick's species and item to `taken`.
template <class RowOf>
Result<std::vector<std::uint16_t>> pickSets(std::size_t count, RowOf rowOf, std::uint32_t &seed,
											const script::Input::FacilitySets &data,
											std::vector<std::pair<std::uint16_t, std::uint16_t>> &taken) {
	std::vector<std::uint16_t> out;
	while (out.size() < count) {
		const std::uint16_t s = setIn(rowOf(out.size()), seed);
		if (s >= data.sets.size()) {
			return fail(std::format("93: set {} is past the sets", s));
		}
		const formats::frontier::FacilitySet &set = data.sets[s];
		if (std::ranges::any_of(taken, [&](const auto &t) { return t.first == set.species || t.second == set.item; })) {
			continue;
		}
		out.push_back(s);
		taken.emplace_back(set.species, set.item);
	}
	return out;
}

// The member built from set `s` at `ivs`: its own trainer id (two draws, low half first), then facilityMember.
script::TowerFoeMon memberOf(std::uint16_t s, std::uint8_t ivs, std::uint32_t &seed,
							 const script::Input::FacilitySets &data) {
	constexpr unsigned kHalf = 16;
	const std::uint32_t low = fieldDraw(seed);
	const std::uint32_t trainerId = low | std::uint32_t{fieldDraw(seed)} << kHalf;
	return script::facilityMember(data.sets[s], trainerId, ivs, [&seed] { return fieldDraw(seed); });
}

// The foe's three for the battle's trainer (frontier-factory.md, A new set, step 6): its row by its trainer, three
// picks that also avoid the species and items in `taken`, and their members.
Result<void> drawFoes(FactoryWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data,
					  std::vector<std::pair<std::uint16_t, std::uint16_t>> &taken) {
	const std::span<const Row> foeRows = w.level == 0 ? std::span<const Row>(kLevel50) : kOpenFoes;
	const std::uint16_t trainer = w.trainers[w.battle];
	const auto foeRow = std::ranges::find_if(foeRows, [&](const Row &r) { return r.key > trainer; });
	if (foeRow == foeRows.end()) {
		return fail(std::format("trainer {} has no row of Factory sets", trainer));
	}
	auto foes = pickSets(kFactoryTeam, [&](std::size_t) -> const Row & { return *foeRow; }, seed, data, taken);
	if (!foes) {
		return std::unexpected(foes.error());
	}
	for (std::size_t k = 0; k < kFactoryTeam; ++k) {
		w.foes[k] = (*foes)[k];
		w.foeMons[k] = memberOf(w.foes[k], foeRow->ivs, seed, data);
	}
	return {};
}

}  // namespace

Result<void> nextFactoryFoe(FactoryWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	if (w.battle >= w.trainers.size()) {
		return fail(std::format("100: battle {} is past the set", w.battle));
	}
	std::vector<std::pair<std::uint16_t, std::uint16_t>> taken;
	for (const auto *team : {&w.party, &w.foeParty}) {
		for (const script::TowerFoeMon &p : *team) {
			taken.emplace_back(p.species, p.item);
		}
	}
	std::copy_n(w.foes.begin(), kFactoryTeam, w.rentals.begin());
	return drawFoes(w, seed, data, taken);
}

Result<void> newFactorySet(FactoryWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data) {
	for (std::size_t p = 0; p < w.trainers.size(); ++p) {
		do {
			w.trainers[p] = trainerAt(w, p, fieldDraw(seed));
		} while (std::ranges::contains(std::span(w.trainers).first(p), w.trainers[p]));
	}
	const std::span<const Row> rentalRows = w.level == 0 ? std::span<const Row>(kLevel50) : kOpenRentals;
	const std::size_t row = std::min<std::size_t>(w.setsCleared, kLastRentalRow);
	const auto promoted = static_cast<std::size_t>(std::ranges::count_if(kPromotions, [&](std::uint16_t bound) {
		return w.trades > bound;
	}));
	const auto rentalRow = [&](std::size_t k) -> const Row & {
		const bool next = rentalRows[row].promotes && k >= kFactoryRentals - promoted;
		return rentalRows[next ? row + 1 : row];
	};
	std::vector<std::pair<std::uint16_t, std::uint16_t>> taken;
	auto rentals = pickSets(kFactoryRentals, rentalRow, seed, data, taken);
	if (!rentals) {
		return std::unexpected(rentals.error());
	}
	for (std::size_t k = 0; k < kFactoryRentals; ++k) {
		w.rentals[k] = (*rentals)[k];
		w.rentalMons[k] = memberOf(w.rentals[k], rentalRow(k).ivs, seed, data);
	}
	for (const std::size_t slot : {std::size_t{4}, std::size_t{5}}) {
		const std::size_t r = fieldDraw(seed) % kFactoryRentals;
		std::swap(w.rentals[slot], w.rentals[r]);
		std::swap(w.rentalMons[slot], w.rentalMons[r]);
	}
	return drawFoes(w, seed, data, taken);
}

}  // namespace pt::frontier
