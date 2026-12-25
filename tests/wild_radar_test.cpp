// The Poké Radar in play (docs/re/encounters.md, The Poké Radar): a battle on a patch from its step to its end.

#include <cstddef>

#include "rom_fixture.h"
#include "wild_test.h"

namespace {

constexpr std::int32_t kX = 20, kZ = 30;

wild::RadarPlace onGrass() {
	return {.x = kX, .z = kZ, .isGrass = [](std::int32_t, std::int32_t) { return true; }};
}

// A walker with a chain of species 2, on a patch that carries it on or not.
wild::State chained(bool goesOn) {
	wild::State s = walker(0x1234);
	s.radar.active = true;
	s.radar.chain = {.length = 5, .species = 2, .level = 3};
	s.radar.patches[1] = {.x = kX, .z = kZ, .counts = true, .goesOn = goesOn};
	return s;
}

bool steps(wild::State &s, const wild::World &w) {
	const auto met = wild::patchStep(s, w, 0, grass, {12}, onGrass());
	PT_CHECK(met.has_value());
	return met.value_or(false);
}

void uses() {
	wild::State s = walker(1);
	s.radar.charge = radar::kFullCharge - 1;
	const wild::State before = s;
	PT_CHECK(wild::useRadar(s, onGrass()) == wild::RadarUse::NotCharged && s == before);
	s.radar.charge = radar::kFullCharge;
	PT_CHECK(wild::useRadar(s, onGrass()) == wild::RadarUse::Placed && s.radar.active && s.radar.charge == 0);
	s.radar.charge = radar::kFullCharge;
	const wild::RadarPlace bare{.x = kX, .z = kZ, .isGrass = [](std::int32_t, std::int32_t) { return false; }};
	PT_CHECK(wild::useRadar(s, bare) == wild::RadarUse::NoPatch && !s.radar.active && s.radar.charge == 0);
}

void chainGoesOn() {
	const wild::World w = world();
	wild::State s = chained(true);
	PT_CHECK(steps(s, w) && s.battle && s.onPatch && s.radar.chain.length == 6);
	PT_CHECK(s.battle && s.battle->battlers[1].species == 2 && s.battle->battlers[1].level == 3);
	PT_CHECK((s.radar.best[0] == radar::Best{.species = 2, .length = 6}));
	const auto back = wild::load(wild::save(s));
	PT_CHECK(back && *back == s);
	fight(s, w);
	PT_CHECK(s.last == wild::Outcome::Won && s.radar.active && s.radar.chain.length == 6 && !s.onPatch);
}

void chainEnds() {
	wild::World w = world();
	w.battle.species.resize(4);
	w.battle.learnsets.resize(4);
	w.battle.species[3] = w.battle.species[2];
	w.battle.learnsets[3] = w.battle.learnsets[2];
	for (auto &slot : w.records[0]->grass) {
		slot.species = 3;
	}
	w.records[0]->day = {3, 3};
	wild::State other = chained(false);
	PT_CHECK(steps(other, w) && other.battle && other.battle->battlers[1].species == 3 && !other.radar.active);
	fight(other, w);
	PT_CHECK(!other.radar.active && other.radar.chain == radar::Chain{});

	// Any battle that is not on a patch ends the chain too.
	wild::State away = chained(true);
	away.field.state = seedWhere(true);
	PT_CHECK(wild::arrive(away, w, 0, grass, {12}).value_or(false));
	fight(away, w);
	PT_CHECK(!away.radar.active);
}

void shinyOne() {
	const wild::World w = world();
	wild::State s = chained(true);
	s.trainerId = 0x7175C8CE;
	s.radar.patches[1].shiny = true;
	PT_CHECK(steps(s, w) && s.battle);
	if (s.battle) {
		constexpr std::uint32_t kShinyBelow = 8;
		const std::uint32_t mixed = s.battle->battlers[1].personality ^ s.trainerId;
		PT_CHECK(((mixed >> 16) ^ (mixed & 0xFFFF)) < kShinyBelow);
	}
}

void damaged() {
	const auto loads = [](auto damage) {
		wild::State s = chained(true);
		damage(s.radar);
		return wild::load(wild::save(s)).has_value();
	};
	PT_CHECK(loads([](radar::Radar &) {}));
	PT_CHECK(!loads([](radar::Radar &r) { r.charge = radar::kFullCharge + 1; }));
	PT_CHECK(!loads([](radar::Radar &r) { r.patches[0].kind = 2; }));
	PT_CHECK(!loads([](radar::Radar &r) { r.chain.kind = 2; }));
}

}  // namespace

void pokeRadar() {
	uses();
	chainGoesOn();
	chainEnds();
	shinyOne();
	damaged();
}
