// The Battle Factory's new set (frontier::newFactorySet, docs/re/frontier-factory.md) and commands 92 and 93, on
// synthetic sets built here; and, when PT_ROM names the player's ROM, the sets tools/harness/frontier_factory_set.py
// saw the game draw.

#include <algorithm>
#include <cstdlib>
#include <utility>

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

// A scene's script running 92 0 0 0, 93 0 and then `cases` (S, A, B, at most 6), each into variable 0x8000 + its
// index, after a wait (56) for the streak to be set; then 0x8007 := kDone and a wait. The variables then.
struct Ran {
	std::optional<script::ScriptState> field;
	std::array<std::uint16_t, 8> out{};
};
Ran runCases(const std::vector<std::array<std::uint8_t, 3>> &cases, const script::Input &input,
			 std::uint16_t streak = 0) {
	test::Blob b;
	test::append32(b, 4);
	test::append16(b, 0xFD13);
	test::append16(b, 0);
	constexpr std::uint16_t kDone = 0xD0, kWaited = 0x8006;
	for (const int v : {92, 0, 0, 0, 93, 0}) {
		test::append16(b, static_cast<std::uint32_t>(v));
	}
	for (const std::uint16_t v : {frontier::command::kRandom, kWaited, std::uint16_t{2}}) {
		test::append16(b, v);  // a frame for the streak to be set
	}
	for (std::size_t i = 0; i < cases.size(); ++i) {
		test::append16(b, 103);
		b.insert(b.end(), cases[i].begin(), cases[i].end());
		test::append16(b, static_cast<std::uint16_t>(0x8000 + i));
	}
	for (const std::uint16_t v : {frontier::command::kSet, std::uint16_t{0x8007}, kDone, frontier::command::kRandom,
								  kWaited, std::uint16_t{2}, frontier::command::kEnd}) {
		test::append16(b, v);
	}
	Ran out;
	script::ScriptState field;
	field.frontier = frontier::State{};
	const frontier::Commands commands = frontier::Commands::engine();
	auto first = frontier::stepScene(field, commands, b, frontier::kCommandsPerFrame, &input);
	if (!first || !field.frontier || !field.frontier->factory) {
		return out;
	}
	field.frontier->factory->streak = streak;
	for (int frame = 0; frame < 4 && field.frontier && field.frontier->contexts[0].locals[7] != kDone; ++frame) {
		if (!frontier::stepScene(field, commands, b, frontier::kCommandsPerFrame, &input)) {
			return out;
		}
	}
	if (!field.frontier || field.frontier->contexts[0].locals[7] != kDone) {
		return out;
	}
	std::copy_n(field.frontier->contexts[0].locals.begin(), 8, out.out.begin());
	out.field = field;
	return out;
}

// 103's cases on a new set of the crowded sets (tools/harness/frontier_factory_cases.py for the game's): the battle,
// the streak, a foe's species and move, the foes' type, the trainer's look, the mode, the points and the leader.
void cases() {
	const std::vector<FacilitySet> sets = crowdedSets();
	std::vector<FacilityTrainer> trainers(300);
	for (std::size_t t = 0; t < trainers.size(); ++t) {
		trainers[t].trainerClass = static_cast<std::uint16_t>(t % 5);
	}
	std::vector<std::array<std::uint8_t, 2>> types(21, std::array<std::uint8_t, 2>{3, 3});
	script::Input input;
	input.towerSets = script::Input::FacilitySets{trainers, sets};
	input.fieldSeed = kSeed;
	input.speciesTypes = types;
	input.factoryPoints = std::array<std::uint8_t, 8>{7, 3, 3, 3, 4, 4, 5, 5};
	script::ClassLooks looks{};
	looks[0] = {kTrainers[1] % 5, 77};
	input.classLooks = looks;
	Ran r = runCases({{0, 9, 0}, {14, 0, 0}, {23, 0, 0}, {15, 1, 0}, {16, 2, 0}, {18, 0, 0}}, input);
	PT_CHECK(r.field.has_value());
	if (r.field) {
		const frontier::FactoryWork &w = *r.field->frontier->factory;
		PT_CHECK(w.kept7 == 9 && r.out[1] == 1 && r.out[2] == 1);
		PT_CHECK(r.out[3] == w.foeMons[1].species && r.out[4] == w.foeMons[2].moves[0] && r.out[5] == 3);
	}
	// After 14, trainer 1's look; the points at no set cleared.
	r = runCases({{14, 0, 0}, {20, 0, 0}, {35, 0, 0}}, input);
	PT_CHECK(r.out[1] == 77 && r.out[2] == 7);
	// Each foe a different type: none is common.
	for (std::size_t s = 0; s < types.size(); ++s) {
		types[s] = {static_cast<std::uint8_t>(s), static_cast<std::uint8_t>(s)};
	}
	PT_CHECK(runCases({{18, 0, 0}}, input).out[0] == 0xFF);
	// The leader: next at streak 20 and 48, 20 points at 21.
	using Leader = std::array<std::uint16_t, 3>;  // streak, 37's answer, 35's
	for (const auto &[streak, leader, points] : {Leader{20, 1, 7}, Leader{21, 0, 20}}) {
		r = runCases({{37, 0, 0}, {35, 0, 0}}, input, streak);
		PT_CHECK(r.field && r.out[0] == leader && r.out[1] == points);
	}
	PT_CHECK(runCases({{37, 0, 0}}, input, 48).out[0] == 2);
	// The saves (frontier-factory.md, The save) need the Frontier's records; 41 gives 0, then 1.
	PT_CHECK(!runCases({{22, 0, 0}}, input).field);
	r = runCases({{41, 0, 0}, {41, 0, 0}}, input);
	PT_CHECK(r.field && r.out[0] == 0 && r.out[1] == 1);
}

// The saves (frontier-factory.md, The save) in mode 0 at level 50, with a best streak of 5 saved: 21 keeps the best
// and the last, 10 only the last; 22 wins the set, ends its battles and sets bit 0 of + 0x1618.
void saves() {
	const std::vector<FacilitySet> sets = crowdedSets();
	script::Input input;
	input.towerSets = script::Input::FacilitySets{{}, sets};
	input.fieldSeed = kSeed;
	std::array<std::uint16_t, script::kFrontierRecordIds> records{};
	constexpr std::size_t kBestStreak = 10, kLastStreak = 11, kBestTrades = 12, kLastTrades = 13;
	records[kBestStreak] = 5;
	records[kBestTrades] = 1;
	input.frontierRecords = records;
	Ran r = runCases({{21, 0, 0}}, input, 3);
	PT_CHECK(r.field);
	if (r.field) {
		const script::FrontierClears &c = r.field->frontierClears;
		PT_CHECK(c.values[kBestStreak] == 5 && c.values[kLastStreak] == 3 && c.values[kBestTrades] == 1 &&
				 c.values[kLastTrades] == 0);
		const auto &record = r.field->frontierChallenge;
		const frontier::FactoryWork &w = *r.field->frontier->factory;
		PT_CHECK(record[0] == 0x10 && record[1] == 0 && record[4] == (w.trainers[0] & 0xFF) && c.factory == 1);
		PT_CHECK(record[0x2C] == (w.party[0].personality & 0xFF) && record[0x3C] == (w.foes[0] & 0xFF) &&
				 record[0x20] == (w.partySets[0] & 0xFF));
	}
	r = runCases({{10, 0, 0}}, input, 7);
	PT_CHECK(r.field && r.field->frontierClears.values[kBestStreak] == std::nullopt &&
			 r.field->frontierClears.values[kLastStreak] == 7);
	r = runCases({{14, 0, 0}, {22, 0, 0}}, input, 7);
	PT_CHECK(r.field && r.field->frontierClears.values[kBestStreak] == 7 && r.field->frontierClears.factorySet == 1 &&
			 r.field->frontierClears.factory == 0);
	if (r.field) {
		const frontier::FactoryWork &w = *r.field->frontier->factory;
		PT_CHECK(w.setWon && w.setsCleared == 1 && w.battle == 0 && r.field->frontierChallenge[1] == 0);
	}
}

// Between battles (frontier-factory.md): 95's rental screen, answered with rentals 5, 0 and 2, and 99 takes them;
// 102 makes the foe's party; 14, 100 draws the next foe, offering the beaten one; 98's swap screen gives slot 1 for
// the foe's 2, and 101 makes the swap; 104 gives the result; then 94 frees the block. Saved and loaded at a screen.
void betweenBattles() {
	const std::vector<FacilitySet> sets = crowdedSets();
	script::Input input;
	const std::vector<std::uint32_t> caps(script::kRecordCount, 999999);
	input.recordCaps = caps;
	input.towerSets = script::Input::FacilitySets{{}, sets};
	input.fieldSeed = kSeed;
	test::Blob b;
	test::append32(b, 4);
	test::append16(b, 0xFD13);
	test::append16(b, 0);
	for (const int v : {92, 0, 0, 0, 93, 0, 95, 99, 102, 103}) {
		test::append16(b, static_cast<std::uint32_t>(v));
	}
	b.insert(b.end(), {14, 0, 0});
	for (const int v : {0x8000, 100, 98, 101, 102, 104, 0x8001, 56, 0x8007, 2, 94, 56, 0x8007, 2, 1}) {
		test::append16(b, static_cast<std::uint32_t>(v));
	}
	const frontier::Commands commands = frontier::Commands::engine();
	script::ScriptState field;
	field.frontier = frontier::State{};
	const auto frame = [&] { PT_CHECK(frontier::stepScene(field, commands, b, frontier::kCommandsPerFrame, &input)); };
	frame();
	PT_CHECK(field.frontier && field.frontier->factoryScreen &&
			 field.frontier->factoryScreen->kind == frontier::FactoryScreen::Rental);
	if (!field.frontier || !field.frontier->factory) {
		return;
	}
	auto reloaded = script::load(script::save(field));
	PT_CHECK(reloaded && *reloaded == field);
	frontier::FactoryWork &w = *field.frontier->factory;
	const frontier::FactoryWork set = w;
	w.picks = {5, 0, 2, 0, 0, 0};
	field.frontier->factoryScreen.reset();
	frame();
	PT_CHECK(w.party[0] == set.rentalMons[5] && w.party[1] == set.rentalMons[0] && w.party[2] == set.rentalMons[2]);
	PT_CHECK(w.partySets == (std::array<std::uint16_t, 3>{set.rentals[5], set.rentals[0], set.rentals[2]}));
	PT_CHECK(w.battle == 1 && field.frontier->factoryScreen &&
			 field.frontier->factoryScreen->kind == frontier::FactoryScreen::Swap);
	PT_CHECK(w.rentals[0] == set.foes[0] && w.rentals[2] == set.foes[2] && w.foes != set.foes);
	PT_CHECK(w.picks == (std::array<std::uint16_t, 6>{0, 1, 2, 3, 4, 5}));
	for (const script::TowerFoeMon &foe : w.foeMons) {
		for (const auto *team : {&std::as_const(w.party), &set.foeMons}) {
			for (const script::TowerFoeMon &p : *team) {
				PT_CHECK(foe.species != p.species && foe.item != p.item);
			}
		}
	}
	const frontier::FactoryWork before = w;
	w.picks[0] = 1;
	w.picks[1] = 2;
	w.result = 3;
	field.frontier->factoryScreen.reset();
	frame();
	PT_CHECK(before.foeParty == set.foeMons && w.party[1] == set.foeMons[2] && w.partySets[1] == set.foes[2]);
	PT_CHECK(w.party[0] == before.party[0] && w.trades == 1 && w.foeParty == w.foeMons && field.records[0x40] == 1);
	PT_CHECK(field.frontier->contexts[0].locals[1] == 3);
	for (int k = 0; k < 3; ++k) {
		frame();
	}
	PT_CHECK(field.frontier && !field.frontier->factory);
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
	// tools/harness/frontier_factory_swap.py: after seed 0x12345678's set, rentals 5, 0 and 2 taken, the beaten foe's
	// party, battle 1 and the generator at 0x0BADF00D, the next foe's sets.
	frontier::FactoryWork w;
	std::uint32_t seed = kCases[0].seed;
	PT_CHECK(frontier::newFactorySet(w, seed, {{}, sets}).has_value());
	w.party = {w.rentalMons[5], w.rentalMons[0], w.rentalMons[2]};
	w.foeParty = w.foeMons;
	w.battle = 1;
	seed = 0x0BADF00Du;
	PT_CHECK(frontier::nextFactoryFoe(w, seed, {{}, sets}).has_value());
	PT_CHECK(w.foes == (std::array<std::uint16_t, 3>{37, 144, 100}) &&
			 w.rentals[0] == 129 && w.rentals[1] == 150 && w.rentals[2] == 115);
	std::printf("frontier_factory_test: three of the game's Factory sets made again from the ROM\n");
}

}  // namespace

int main() {
	rules();
	commands();
	cases();
	saves();
	betweenBattles();
	playersRom();
	return test::finish("frontier_factory_test");
}
