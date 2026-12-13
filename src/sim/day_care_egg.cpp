#include "sim/day_care_egg.h"

#include <algorithm>
#include <format>

#include "formats/species.h"
#include "sim/battle/party.h"

namespace pt::sim::day_care {
namespace {

Error fail(std::string why) { return Error{"the Day Care's egg: " + std::move(why)}; }

std::uint16_t u16(rom::Bytes b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }

constexpr std::size_t kIvBits = 5, kStats = 6;
constexpr std::uint32_t kIvMask = 0x1F;
constexpr std::size_t kMoves = 4;

std::uint8_t ivOf(std::uint32_t ivs, std::size_t stat) {
	return static_cast<std::uint8_t>(ivs >> (kIvBits * stat) & kIvMask);
}

// Into the first empty slot, or the first pushed out and the move added last; a move already known is not added
// (`guess`).
void teach(battle::Battler &b, std::uint16_t move) {
	if (move == 0 || std::ranges::find(b.moves, move) != b.moves.end()) {
		return;
	}
	for (std::size_t i = 0; i < kMoves; ++i) {
		if (b.moves[i] == 0) {
			b.moves[i] = move;
			return;
		}
	}
	std::shift_left(b.moves.begin(), b.moves.end(), 1);
	b.moves[kMoves - 1] = move;
}

bool canLearnMachine(const formats::SpeciesRecord &r, std::size_t machine) {
	return (r.machineMoves[machine / 8] >> machine % 8 & 1) != 0;
}

}  // namespace

Result<std::array<IncenseRow, kIncenseRows>> readIncense(rom::Bytes bytes) {
	constexpr std::size_t kRowBytes = 6;
	if (bytes.size() < kIncenseRows * kRowBytes) {
		return std::unexpected(fail("the incense table is cut short"));
	}
	std::array<IncenseRow, kIncenseRows> rows{};
	for (std::size_t i = 0; i < rows.size(); ++i) {
		rows[i] = {u16(bytes, kRowBytes * i), u16(bytes, kRowBytes * i + 2), u16(bytes, kRowBytes * i + 4)};
	}
	return rows;
}

Result<std::vector<std::uint16_t>> readEggMoves(rom::Bytes bytes) {
	if (bytes.size() < 2 * kEggMovesWords) {
		return std::unexpected(fail("the egg move table is cut short"));
	}
	std::vector<std::uint16_t> words(kEggMovesWords);
	for (std::size_t i = 0; i < words.size(); ++i) {
		words[i] = u16(bytes, 2 * i);
	}
	return words;
}

std::vector<std::uint16_t> eggMovesOf(const EggData &egg, std::uint16_t species) {
	std::vector<std::uint16_t> out;
	const auto mark = std::ranges::find(egg.eggMoves, static_cast<std::uint16_t>(species + kEggMovesMark));
	for (auto at = mark == egg.eggMoves.end() ? mark : mark + 1;
		 at != egg.eggMoves.end() && *at <= kEggMovesMark && out.size() < kEggMovesRead; ++at) {
		out.push_back(*at);
	}
	return out;
}

Result<EggData> readEggData(const rom::Image &image, const fs::Tree &tree,
							const std::array<std::uint16_t, 100> &machineMoves, std::size_t speciesCount) {
	EggData egg;
	egg.machineMoves = machineMoves;
	constexpr std::size_t kRowBytes = 6;
	auto incense = rom::codeAt(image, kIncenseTable, kIncenseRows * kRowBytes);
	auto rows = incense ? readIncense(*incense) : std::unexpected(incense.error());
	if (!rows) {
		return std::unexpected(rows.error());
	}
	egg.incense = *rows;
	auto moves = rom::codeAt(image, kEggMovesTable, 2 * kEggMovesWords);
	auto words = moves ? readEggMoves(*moves) : std::unexpected(moves.error());
	if (!words) {
		return std::unexpected(words.error());
	}
	egg.eggMoves = std::move(*words);
	auto archive = tree.archive("poketool/personal/evo.narc");
	if (!archive) {
		return std::unexpected(archive.error());
	}
	egg.preEvolution.assign(speciesCount, 0);
	for (std::size_t s = 1; s < speciesCount && s < archive->size(); ++s) {
		auto bytes = archive->member(s);
		auto evolutions = bytes ? formats::readEvolutions(*bytes, speciesCount - 1) : std::unexpected(bytes.error());
		if (!evolutions) {
			return std::unexpected(fail(std::format("species {}'s evolutions: {}", s, evolutions.error().message)));
		}
		for (const formats::Evolution &e : *evolutions) {
			if (e.target < speciesCount && egg.preEvolution[e.target] == 0) {
				egg.preEvolution[e.target] = static_cast<std::uint16_t>(s);
			}
		}
	}
	return egg;
}

Result<battle::Battler> makeEgg(const DayCare &d, Lcg &field, std::uint32_t trainerId, const battle::Data &data,
								const EggData &egg) {
	if (d.egg == 0 || !d.slots[0] || !d.slots[1]) {
		return std::unexpected(fail("no egg waits, or a slot is empty"));
	}
	const battle::Battler &a = d.slots[0]->pokemon, &b = d.slots[1]->pokemon;
	if (a.species >= data.species.size() || b.species >= data.species.size()) {
		return std::unexpected(fail("a parent's species is not in the data"));
	}
	// The mother: the one that is not Ditto, else the female.
	const bool bMother = a.species == kDitto      ? true
						 : b.species == kDitto    ? false
												  : battle::genderOf(b, data) == formats::kFemale;
	const battle::Battler &mother = bMother ? b : a, &father = bMother ? a : b;
	std::uint16_t species = mother.species;
	for (std::size_t i = 0; i < egg.preEvolution.size() && species < egg.preEvolution.size() &&
							egg.preEvolution[species] != 0;
		 ++i) {
		species = egg.preEvolution[species];
	}
	const bool otherHalf = (d.egg & kOtherHalf) != 0;
	if (species == kNidoranFemale && otherHalf) {
		species = kNidoranMale;
	} else if (species == kIllumise && otherHalf) {
		species = kVolbeat;
	} else if (species == kManaphy) {
		species = kPhione;
	}
	for (const IncenseRow &row : egg.incense) {
		if (species == row.baby && a.item != row.incense && b.item != row.incense) {
			species = row.other;
			break;
		}
	}
	if (species == 0 || species >= data.species.size() || data.species[species].growthRate >= data.growth.size()) {
		return std::unexpected(fail(std::format("no species {} or its growth table", species)));
	}
	const std::uint32_t ivWords = (field.next() & 0x7FFFu) | (field.next() & 0x7FFFu) << 15;
	auto made = battle::fixedPokemon(species, 1, d.egg, ivWords, data);
	if (!made) {
		return std::unexpected(made.error());
	}
	battle::Battler e = *made;
	// Three stats, each from a parent: the stats drawn first, then the parents.
	std::array<std::size_t, kStats> left{0, 1, 2, 3, 4, 5};
	std::size_t count = kStats;
	std::array<std::size_t, 3> stats{};
	for (std::size_t &stat : stats) {
		const std::size_t at = field.next() % count;
		stat = left[at];
		std::shift_left(left.begin() + static_cast<std::ptrdiff_t>(at), left.begin() + static_cast<std::ptrdiff_t>(count), 1);
		--count;
	}
	for (const std::size_t stat : stats) {
		const battle::Battler &from = field.next() % 2 == 0 ? a : b;
		e.ivs = (e.ivs & ~(kIvMask << (kIvBits * stat))) | std::uint32_t{ivOf(from.ivs, stat)} << (kIvBits * stat);
	}
	const formats::SpeciesRecord &record = data.species[species];
	battle::setStats(e, record);
	e.hp = e.maxHp;
	e.trainerId = trainerId;
	e.egg = true;
	e.friendship = record.eggCycles;
	e.form = mother.form;
	e.experience = data.growth[record.growthRate][1];
	// Moves: the father's egg moves, his TM and HM moves, the shared level-up ones, then Volt Tackle.
	const std::vector<std::uint16_t> eggMoves = eggMovesOf(egg, species);
	for (const std::uint16_t move : father.moves) {
		if (move == 0) {
			break;
		}
		if (std::ranges::find(eggMoves, move) != eggMoves.end()) {
			teach(e, move);
		}
	}
	for (const std::uint16_t move : father.moves) {
		if (move == 0) {
			break;
		}
		for (std::size_t m = 0; m < egg.machineMoves.size(); ++m) {
			if (egg.machineMoves[m] == move && canLearnMachine(record, m)) {
				teach(e, move);
			}
		}
	}
	const auto &learnset = species < data.learnsets.size() ? data.learnsets[species]
														   : std::vector<formats::LearnedMove>{};
	for (const std::uint16_t move : father.moves) {
		if (move != 0 && std::ranges::find(mother.moves, move) != mother.moves.end() &&
			std::ranges::find(learnset, move, &formats::LearnedMove::move) != learnset.end()) {
			teach(e, move);
		}
	}
	if (species == kPichu && (a.item == kLightBall || b.item == kLightBall)) {
		teach(e, kVoltTackle);
	}
	for (std::size_t i = 0; i < kMoves; ++i) {
		e.pp[i] = e.moves[i] != 0 && e.moves[i] < data.moves.size() ? data.moves[e.moves[i]].pp : 0;
	}
	return e;
}

}  // namespace pt::sim::day_care
