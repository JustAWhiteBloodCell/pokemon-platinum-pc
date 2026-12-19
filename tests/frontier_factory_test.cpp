// The Battle Factory's new set (frontier::newFactorySet, docs/re/frontier-factory.md) and commands 92 and 93, on
// synthetic sets built here; and, when PT_ROM names the player's ROM, the sets tools/harness/frontier_factory_set.py
// saw the game draw.

#include <algorithm>
#include <cstdlib>

#include "frontier/commands.h"
#include "frontier/factory.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using formats::frontier::FacilitySet;
using formats::frontier::FacilityTrainer;

namespace {

constexpr std::uint32_t kSeed = 0x12345678u;
// The trainers the game drew for kSeed on round 0 (tools/harness/frontier_factory_set.py); they draw before any set.
constexpr std::array<std::uint16_t, frontier::kFactoryTrainers> kTrainers{58, 69, 52, 21, 59, 60, 114,
																		  27, 65, 56, 71, 49, 95, 116};

bool shiny(std::uint32_t id, std::uint32_t pid) {
	return ((id >> 16 ^ (id & 0xFFFF) ^ pid >> 16 ^ (pid & 0xFFFF)) & 0xFFFF) < 8;
}

// 951 sets, set n with species n % 20 + 1, item n % 30 + 1 and nature n % 25, so picks often repeat a species or an
// item and are drawn again.
std::vector<FacilitySet> crowdedSets() {
	std::vector<FacilitySet> sets(951);
	for (std::uint16_t n = 1; n < sets.size(); ++n) {
		sets[n] = {static_cast<std::uint16_t>(n % 20 + 1), 0, {n, 0, 0, 0}, 0x03, static_cast<std::uint8_t>(n % 25),
				   static_cast<std::uint16_t>(n % 30 + 1)};
	}
	return sets;
}

// Round 0 at Level 50: the trainers as the game drew them, positions 6 and 13 from 100-118; six rentals from sets
// 1-150 and three foes, no two of the nine sharing a species or an item; natures as the sets', not shiny, IVs 0.
void rules() {
	const std::vector<FacilitySet> sets = crowdedSets();
	const script::Input::FacilitySets data{{}, sets};
	for (std::uint32_t k = 0; k < 20; ++k) {
		frontier::FactoryWork w;
		std::uint32_t seed = k == 0 ? kSeed : k * 0x9E3779B9u;
		PT_CHECK(frontier::newFactorySet(w, seed, data).has_value());
		PT_CHECK(k != 0 || w.trainers == kTrainers);
		for (std::size_t p = 0; p < w.trainers.size(); ++p) {
			const bool last = p == 6 || p == 13;
			PT_CHECK(last ? w.trainers[p] >= 100 && w.trainers[p] < 119 : w.trainers[p] < 99);
			PT_CHECK(std::ranges::count(w.trainers, w.trainers[p]) == 1);
		}
		std::vector<std::uint16_t> species, items;
		const auto check = [&](std::uint16_t s, const script::TowerFoeMon &p) {
			PT_CHECK(s >= 1 && s <= 150 && p.species == sets[s].species && p.item == sets[s].item);
			PT_CHECK(p.moves == sets[s].moves && p.personality % 25 == sets[s].nature);
			PT_CHECK(!shiny(p.trainerId, p.personality) && p.ivs == 0 && p.effort[0] == 255 && p.effort[2] == 0);
			species.push_back(p.species);
			items.push_back(p.item);
		};
		for (std::size_t r = 0; r < frontier::kFactoryRentals; ++r) {
			check(w.rentals[r], w.rentalMons[r]);
		}
		for (std::size_t f = 0; f < frontier::kFactoryTeam; ++f) {
			check(w.foes[f], w.foeMons[f]);
		}
		std::ranges::sort(species);
		std::ranges::sort(items);
		PT_CHECK(std::ranges::adjacent_find(species) == species.end());
		PT_CHECK(std::ranges::adjacent_find(items) == items.end());
	}
	// Sets past the end are refused.
	const std::vector<FacilitySet> few(10);
	frontier::FactoryWork w;
	std::uint32_t seed = kSeed;
	PT_CHECK(!frontier::newFactorySet(w, seed, {{}, few}));
}

// 92 0 1 0 then 93 0 in a scene's script, and 56 to wait a frame: the block for mode 1 at Level 50, then a new
// set drawn with the field generator the input gives, kept in the field's state. 93 without a block, a resumed
// 92 and 93 1 fail.
void commands() {
	const auto file = [](std::initializer_list<std::uint16_t> words) {
		test::Blob b;
		test::append32(b, 4);
		test::append16(b, 0xFD13);
		test::append16(b, 0);
		for (const std::uint16_t v : words) {
			test::append16(b, v);
		}
		test::append16(b, frontier::command::kEnd);
		return b;
	};
	const std::vector<FacilitySet> sets = crowdedSets();
	script::Input input;
	input.towerSets = script::Input::FacilitySets{{}, sets};
	input.fieldSeed = kSeed;
	const frontier::Commands commands = frontier::Commands::engine();
	script::ScriptState field;
	field.frontier = frontier::State{};
	const test::Blob made = file({92, 0, 1, 0, 93, 0, frontier::command::kRandom, 0x8000, 2});
	PT_CHECK(frontier::stepScene(field, commands, made, frontier::kCommandsPerFrame, &input).has_value());
	PT_CHECK(field.frontier && field.frontier->factory && field.frontier->factory->mode == 1 &&
			 field.frontier->factory->level == 0 && field.frontier->factory->trainers == kTrainers);
	PT_CHECK(field.fieldSeed && *field.fieldSeed != kSeed);
	auto reloaded = script::load(script::save(field));
	PT_CHECK(reloaded && *reloaded == field);
	for (const test::Blob &bad : {file({93, 0}), file({92, 1, 0, 0}), file({92, 0, 0, 0, 93, 1})}) {
		script::ScriptState s;
		s.frontier = frontier::State{};
		PT_CHECK(!frontier::stepScene(s, commands, bad, frontier::kCommandsPerFrame, &input));
	}
}

// The ROM's sets with the three LCG states the harness pinned: rentals, their personalities and the first foes.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("frontier_factory_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	std::vector<FacilitySet> sets;
	for (std::size_t i = 0;; ++i) {
		auto m = tree.member("battle/b_pl_tower/pl_btdpm.narc", i);
		auto s = m ? formats::frontier::readFacilitySet(*m) : std::unexpected(m.error());
		if (!s) {
			break;
		}
		sets.push_back(*s);
	}
	struct Case {
		std::uint32_t seed;
		std::array<std::uint16_t, 6> rentals;
		std::array<std::uint32_t, 6> personality;
		std::array<std::uint16_t, 3> foes;
	};
	const std::array<Case, 3> kCases{{
		{0x12345678u, {39, 99, 92, 9, 144, 106},
		 {1729514627u, 1329517378u, 131859705u, 335881265u, 633379663u, 3706711463u}, {129, 150, 115}},
		{0x0BADF00Du, {35, 45, 17, 145, 29, 20},
		 {2006296453u, 908064553u, 608729328u, 3908284038u, 3655643615u, 1348811553u}, {65, 147, 120}},
		{0x77777777u, {72, 62, 80, 108, 27, 32},
		 {529232003u, 3561767192u, 3982027715u, 3704054378u, 875358903u, 4223574390u}, {57, 66, 68}},
	}};
	for (const Case &k : kCases) {
		frontier::FactoryWork w;
		std::uint32_t seed = k.seed;
		PT_CHECK(frontier::newFactorySet(w, seed, {{}, sets}).has_value());
		PT_CHECK(w.rentals == k.rentals && w.foes == k.foes);
		for (std::size_t r = 0; r < k.personality.size(); ++r) {
			PT_CHECK(w.rentalMons[r].personality == k.personality[r]);
		}
	}
	std::printf("frontier_factory_test: three of the game's Factory sets made again from the ROM\n");
}

}  // namespace

int main() {
	rules();
	commands();
	playersRom();
	return test::finish("frontier_factory_test");
}
