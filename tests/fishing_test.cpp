// Fishing's rules (docs/re/field-movement.md, Fishing) on a record built here: the bite's draws, and the course of a
// cast with a press too early, in time, too late and with nothing hooked.

#include <array>
#include <optional>

#include "rom_fixture.h"
#include "sim/fishing.h"

using namespace pt;
using namespace pt::sim;
using fishing::Cast;
using fishing::End;
using fishing::Event;
using fishing::Rod;
using fishing::Stage;

namespace {

constexpr std::uint16_t kFirst = 129;
constexpr std::uint32_t kBucket = 656;

formats::EncounterRecord record(std::uint32_t rate) {
	formats::EncounterRecord r;
	for (formats::WaterTable *table : {&r.oldRod, &r.goodRod, &r.superRod}) {
		table->rate = rate;
		for (std::uint8_t k = 0; k < table->slots.size(); ++k) {
			const auto low = static_cast<std::uint8_t>(10 * k + 1);
			table->slots[k] = {.maxLevel = static_cast<std::uint8_t>(low + 4), .minLevel = low,
							   .species = static_cast<std::uint16_t>(kFirst + k)};
		}
	}
	return r;
}

// A generator whose draw number `at` (from 1) is in `bucket`.
Lcg drawing(std::uint32_t bucket, int at) {
	for (std::uint32_t seed = 1;; ++seed) {
		Lcg rng{seed};
		std::uint32_t value = 0;
		for (int i = 0; i < at; ++i) {
			value = rng.next();
		}
		if (value / kBucket == bucket) {
			return Lcg{seed};
		}
	}
}

void rods() {
	PT_CHECK(fishing::rodOf(445) == Rod::Old && fishing::rodOf(446) == Rod::Good && fishing::rodOf(447) == Rod::Super);
	PT_CHECK(!fishing::rodOf(444) && !fishing::rodOf(450) && !fishing::rodOf(0));
}

// tools/harness/fishing_rods.py's slots: the slot on both sides of each weight's edge, and its level.
void bites() {
	struct Edge {
		std::uint32_t bucket;
		std::uint8_t old, other;
	};
	constexpr std::array<Edge, 8> kEdges{{{0, 0, 0}, {39, 0, 0}, {59, 0, 1}, {60, 1, 1}, {79, 1, 1}, {90, 2, 2}, {95, 3, 3}, {99, 4, 4}}};
	const formats::EncounterRecord always = record(100);
	for (const Edge &e : kEdges) {
		for (const Rod rod : {Rod::Old, Rod::Good, Rod::Super}) {
			Lcg rng = drawing(e.bucket, 2), again = rng;
			const auto met = fishing::bite(rng, always, rod);
			const std::uint8_t slot = rod == Rod::Old ? e.old : e.other;
			again.next();
			again.next();
			const auto level = static_cast<std::uint8_t>(10 * slot + 1 + again.next() % 5);
			PT_CHECK(met && met->slot == slot && met->species == kFirst + slot && met->level == level && rng == again);
		}
	}
	Lcg below = drawing(24, 1), at = drawing(25, 1), after = at;
	PT_CHECK(fishing::bite(below, record(25), Rod::Good) && !fishing::bite(at, record(25), Rod::Good));
	after.next();
	PT_CHECK(at == after);
	PT_CHECK(!fishing::bite(at, record(0), Rod::Old) && at == after);  // a rate of 0 draws nothing
}

// The frames from the use to each event, with A new on frame `press`.
struct Course {
	int thrown = 0, bitten = 0, told = 0, over = 0;
	End end = End::Nothing;
};
Course played(Cast cast, Lcg rng, int press) {
	Course c;
	for (int f = 1; f < 1000 && c.over == 0; ++f) {
		switch (fishing::step(cast, rng, f == press)) {
		case Event::None: break;
		case Event::Thrown: c.thrown = f; break;
		case Event::Bitten: c.bitten = f; break;
		case Event::Told:
			c.told = f;
			c.end = cast.end;
			PT_CHECK(fishing::step(cast, rng, true) == Event::None);  // it waits for the line to be read
			fishing::closed(cast);
			break;
		case Event::Over: c.over = f; break;
		}
	}
	return c;
}

void courses() {
	const auto hooked = [](Rod rod) { return Cast{.rod = rod, .hooked = battle::Battler{}}; };
	Course c = played({.rod = Rod::Old, .hooked = {}}, Lcg{1}, 100);
	PT_CHECK(c.thrown == 20 && c.bitten == 0 && c.told == 306 && c.end == End::Nothing && c.over == c.told + 41);

	for (std::uint32_t seed = 1; seed < 9; ++seed) {
		Lcg rng{seed};
		const int wait = 58 + 60 * static_cast<int>(rng.next() % 4), bitten = 68 + wait;
		c = played(hooked(Rod::Old), Lcg{seed}, 40);  // before the wait's draw: ignored
		PT_CHECK(c.bitten == bitten && c.end == End::Late);
		c = played(hooked(Rod::Old), Lcg{seed}, 90);
		PT_CHECK(c.bitten == 0 && c.told == 90 && c.end == End::Early);
		for (const auto &[rod, window] : {std::pair{Rod::Old, 87}, {Rod::Good, 57}, {Rod::Super, 27}}) {
			c = played(hooked(rod), Lcg{seed}, bitten + window);
			PT_CHECK(c.end == End::Landed && c.told == bitten + window + 34 && c.over == c.told + 11);
			c = played(hooked(rod), Lcg{seed}, bitten + window + 1);
			PT_CHECK(c.end == End::Late && c.told == bitten + window + 1);
		}
	}
	Cast late{.stage = Stage::Telling, .end = End::Late, .hooked = {}};
	PT_CHECK(fishing::marked(late) && !fishing::marked(hooked(Rod::Old)));
	late.stage = Stage::Biting;
	late.frames = 5;
	PT_CHECK(fishing::marked(late) == 5u);
}

// The rod's picture by stage and frame (tools/harness/character_acts.py; looks.md, The player's looks).
void pictures() {
	const auto shown = [](Stage stage, std::uint16_t frames, std::uint16_t wait = 0, bool hooked = true) {
		Cast cast{.stage = stage, .frames = frames, .wait = wait, .hooked = {}};
		if (hooked) {
			cast.hooked = battle::Battler{};
		}
		return fishing::rodPicture(cast);
	};
	PT_CHECK(!shown(Stage::Casting, 10) && shown(Stage::Casting, 11) == 0u && shown(Stage::Casting, 17) == 1u);
	PT_CHECK(shown(Stage::Casting, 24) == 1u && shown(Stage::Casting, 25) == 2u && shown(Stage::Casting, 33) == 3u);
	PT_CHECK(shown(Stage::Casting, 290, 0, false) == 3u && shown(Stage::Casting, 291, 0, false) == 2u);
	PT_CHECK(shown(Stage::Waiting, 42, 58) == 3u && shown(Stage::Waiting, 43, 58) == 2u);
	PT_CHECK(shown(Stage::Waiting, 51, 58) == 1u && shown(Stage::Biting, 0) == 0u && shown(Stage::Telling, 0) == 0u);
}

}  // namespace

int main() {
	rods();
	pictures();
	bites();
	courses();
	return test::finish("fishing_test");
}
