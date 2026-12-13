// The Day Care's rules on synthetic data (script-commands/400-499.md, The Day Care): compatibility, leaving and taking
// back, and a walking step's experience and egg roll (rom-files-daycare-2.txt, the explainer's reading).
#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "sim/day_care.h"
#include "sim/day_care_egg.h"

using namespace pt;
using test::failures;

namespace {

namespace dc = sim::day_care;
using sim::battle::Battler;

constexpr std::uint16_t kTurtwig = 387, kGrotle = 388;
constexpr std::uint8_t kMonsterGroup = 1, kGrassGroup = 7, kHalfFemale = 127;

// Species 387 and 388 in egg groups 1 and 7, half female; Ditto in group 13, genderless; one growth table of
// level × 100 experience.
sim::battle::Data data() {
	sim::battle::Data d;
	d.species.resize(400);
	for (const std::uint16_t s : {kTurtwig, kGrotle}) {
		d.species[s].eggGroups = {kMonsterGroup, kGrassGroup};
		d.species[s].genderRatio = kHalfFemale;
	}
	d.species[dc::kDitto].eggGroups = {dc::kDittoGroup, dc::kDittoGroup};
	d.species[dc::kDitto].genderRatio = formats::kNoGender;
	formats::ExperienceTable table{};
	for (std::size_t level = 1; level < table.size(); ++level) {
		table[level] = static_cast<std::uint32_t>((level - 1) * 100);
	}
	d.growth = {table};
	d.learnsets.resize(400);
	d.moves.resize(400);
	for (auto &m : d.moves) {
		m.pp = 10;
	}
	return d;
}

Battler pokemon(std::uint16_t species, std::uint32_t personality, std::uint32_t trainer) {
	Battler b;
	b.species = species;
	b.personality = personality;
	b.trainerId = trainer;
	b.level = 5;
	b.experience = 400;
	return b;
}

// The female's personality has a low byte below the ratio.
constexpr std::uint32_t kFemale = 0x10, kMale = 0xF0;

void compatibilities() {
	const auto d = data();
	const auto of = [&](Battler a, Battler b) {
		dc::DayCare care;
		care.slots = {dc::Slot{a, 0}, dc::Slot{b, 0}};
		return dc::compatibility(care, d);
	};
	PT_CHECK(of(pokemon(kTurtwig, kFemale, 1), pokemon(kTurtwig, kMale, 2)) == 70);
	PT_CHECK(of(pokemon(kTurtwig, kFemale, 1), pokemon(kTurtwig, kMale, 1)) == 50);
	PT_CHECK(of(pokemon(kTurtwig, kFemale, 1), pokemon(kGrotle, kMale, 2)) == 50);
	PT_CHECK(of(pokemon(kTurtwig, kFemale, 1), pokemon(kGrotle, kMale, 1)) == 20);
	PT_CHECK(of(pokemon(kTurtwig, kFemale, 1), pokemon(kTurtwig, kFemale, 2)) == 0);
	PT_CHECK(of(pokemon(dc::kDitto, 0, 1), pokemon(kTurtwig, kMale, 1)) == 20);
	PT_CHECK(of(pokemon(dc::kDitto, 0, 1), pokemon(kTurtwig, kMale, 2)) == 50);
	PT_CHECK(of(pokemon(dc::kDitto, 0, 1), pokemon(dc::kDitto, 0, 2)) == 0);
	PT_CHECK(dc::compatibilityMessage(70) == 0 && dc::compatibilityMessage(50) == 1);
	PT_CHECK(dc::compatibilityMessage(20) == 2 && dc::compatibilityMessage(0) == 3);
}

void leavesAndTakesBack() {
	const auto d = data();
	dc::DayCare care;
	std::vector<Battler> party{pokemon(kTurtwig, kFemale, 1), pokemon(kGrotle, kMale, 1)};
	PT_CHECK(dc::leave(care, party, 1) && party.size() == 1 && care.slots[0]->pokemon.species == kGrotle);
	PT_CHECK(dc::leave(care, party, 0) && party.empty() && care.slots[1]->pokemon.species == kTurtwig);
	PT_CHECK(dc::count(care) == 3 && !dc::leave(care, party, 0));
	care.slots[1]->gained = 500;  // 900 experience: level 10
	PT_CHECK(dc::levelWithGain(*care.slots[1], d) == 10 && dc::levelsGained(*care.slots[1], d) == 5);
	PT_CHECK(dc::price(5) == 600);
	auto taken = dc::takeBack(care, party, 0, d);
	PT_CHECK(taken && *taken == kGrotle && care.slots[0] && care.slots[0]->pokemon.species == kTurtwig);
	PT_CHECK(!care.slots[1] && party.size() == 1 && dc::count(care) == 2);
	PT_CHECK(!dc::takeBack(care, party, 1, d));
}

// Each step adds 1 to each slot; slot 1's gain reaching a low byte of 0xFF rolls once: with compatibility 70 a field
// draw of r gives an egg when 70 > r × 100 / 0xFFFF, its personality the twister's next draw.
void steps() {
	const auto d = data();
	dc::DayCare care;
	care.slots = {dc::Slot{pokemon(kTurtwig, kFemale, 1), 0}, dc::Slot{pokemon(kTurtwig, kMale, 2), 0xFD}};
	sim::Lcg field{0};
	sim::Twister twister(1);
	dc::step(care, field, twister, d);
	PT_CHECK(care.slots[0]->gained == 1 && care.slots[1]->gained == 0xFE && care.egg == 0 && field.state == 0);
	// Find a seed whose next draw passes and one whose next draw fails.
	const auto seedFor = [](bool passes) {
		for (std::uint32_t seed = 0;; ++seed) {
			sim::Lcg probe{seed};
			if ((70u > probe.next() * 100u / 0xFFFFu) == passes) {
				return seed;
			}
		}
	};
	dc::DayCare failing = care;
	sim::Lcg failField{seedFor(false)};
	dc::step(failing, failField, twister, d);
	PT_CHECK(failing.egg == 0 && failing.slots[1]->gained == 0xFF);
	sim::Lcg passField{seedFor(true)};
	sim::Twister expected = twister;
	dc::step(care, passField, twister, d);
	PT_CHECK(care.egg == expected.next() && care.egg != 0);
	// An egg waiting rolls no more, and its next roll is 256 steps on.
	const sim::Lcg before = passField;
	for (int i = 0; i < 256; ++i) {
		dc::step(care, passField, twister, d);
	}
	PT_CHECK(passField == before && care.slots[1]->gained == 0x1FF);
}

// The Everstone on the Ditto keeps the Ditto's nature: twister draws until one has it.
void everstone() {
	const auto d = data();
	Battler ditto = pokemon(dc::kDitto, 7, 1);
	ditto.item = dc::kEverstone;
	dc::DayCare care;
	care.slots = {dc::Slot{pokemon(kTurtwig, kMale, 2), 0}, dc::Slot{ditto, 0xFE}};
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		sim::Lcg probe{seed};
		const std::uint16_t roll = probe.next(), keep = probe.next();
		if (50u > roll * 100u / 0xFFFFu && keep < dc::kEverstoneDraw) {
			sim::Lcg field{seed};
			sim::Twister twister(3);
			dc::DayCare c = care;
			dc::step(c, field, twister, d);
			PT_CHECK(c.egg != 0 && c.egg % dc::kNatures == 7);
			return;
		}
	}
	PT_CHECK(!"no seed below 64 passes both draws");
}

// 425's egg: the mother's first stage, the special species, the incense, and the moves in their order.
void eggs() {
	auto d = data();
	constexpr std::uint16_t kTackle = 33, kAbsorb = 71, kEggMove = 200, kSwordsDance = 14, kOther = 99;
	constexpr std::uint16_t kWynaut = 360, kWobbuffet = 202, kLaxIncense = 255;
	d.learnsets[kTurtwig] = {{1, kTackle}, {9, kAbsorb}};
	d.species[kTurtwig].machineMoves[0] = 1;
	for (const std::uint16_t s : {kWynaut, kWobbuffet, dc::kNidoranFemale, dc::kNidoranMale}) {
		d.species[s].eggGroups = {kMonsterGroup, kMonsterGroup};
		d.species[s].genderRatio = kHalfFemale;
	}
	dc::EggData egg;
	egg.preEvolution.assign(400, 0);
	egg.preEvolution[kGrotle] = kTurtwig;
	egg.incense[0] = {kWynaut, kLaxIncense, kWobbuffet};
	egg.eggMoves = {static_cast<std::uint16_t>(kTurtwig + dc::kEggMovesMark), kEggMove, 201, 20001, 5};
	egg.machineMoves[0] = kSwordsDance;
	PT_CHECK((dc::eggMovesOf(egg, kTurtwig) == std::vector<std::uint16_t>{kEggMove, 201}));
	const auto made = [&](Battler a, Battler b, std::uint32_t personality) {
		dc::DayCare care;
		care.slots = {dc::Slot{a, 0}, dc::Slot{b, 0}};
		care.egg = personality;
		sim::Lcg field{5};
		return dc::makeEgg(care, field, 77, d, egg);
	};
	Battler mother = pokemon(kGrotle, kFemale, 1), father = pokemon(kTurtwig, kMale, 2);
	mother.moves = {kAbsorb, 0, 0, 0};
	father.moves = {kEggMove, kSwordsDance, kAbsorb, kOther};
	auto e = made(father, mother, 0x1234);
	PT_CHECK(e && e->species == kTurtwig && e->egg && e->personality == 0x1234 && e->trainerId == 77);
	PT_CHECK(e && (e->moves == std::array<std::uint16_t, 4>{kTackle, kEggMove, kSwordsDance, kAbsorb}));
	const Battler ditto = pokemon(dc::kDitto, 0, 1);
	e = made(ditto, pokemon(kWynaut, kMale, 2), 0x1234);
	PT_CHECK(e && e->species == kWobbuffet);
	Battler holding = ditto;
	holding.item = kLaxIncense;
	e = made(holding, pokemon(kWynaut, kMale, 2), 0x1234);
	PT_CHECK(e && e->species == kWynaut);
	e = made(pokemon(dc::kNidoranFemale, kFemale, 2), ditto, 0x8000 | 0x1234);
	PT_CHECK(e && e->species == dc::kNidoranMale);
	e = made(pokemon(dc::kNidoranFemale, kFemale, 2), ditto, 0x1234);
	PT_CHECK(e && e->species == dc::kNidoranFemale);
	dc::DayCare none;
	sim::Lcg field{0};
	PT_CHECK(!dc::makeEgg(none, field, 0, d, egg));
	PT_CHECK(!dc::readIncense(std::vector<std::uint8_t>(53)) && dc::readIncense(std::vector<std::uint8_t>(54)));
	PT_CHECK(!dc::readEggMoves(std::vector<std::uint8_t>(2 * dc::kEggMovesWords - 1)));
}

}  // namespace

int main() {
	compatibilities();
	leavesAndTakesBack();
	steps();
	everstone();
	eggs();
	return test::finish("day_care_test");
}
