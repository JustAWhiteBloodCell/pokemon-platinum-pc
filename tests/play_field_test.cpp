// Play's field: warps back, doors, lifts, triggers, sounds stopped, messages at once, goods and trainer sight.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "sim/eggs.h"
#include "sim/options.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// The shops of goods from the player's ROM (tools/harness/shop_goods_buy.py): 329's list 0 starts with goods 7 at 500,
// 330's with seal 1 at 50, and 728's with item 333 at 32 points; buying takes the money or points and keeps the goods,
// and the game's state keeps what is held.
// A warp that leads back (field-movement.md, Warps that lead back): the door into a lift's car keeps itself as the
// return point, and the car's exit leads back to it; 283's return point is the field's. The ride's floor box (285)
// closes when its variable reads kFloorBoxClosed.
void warpsBack(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kFloor = 11, kCar = 18, kDoor = 2;  // a TV station floor, its lift's car, the car's door
	constexpr std::int32_t kDoorX = 18, kDoorZ = 3;
	apps::PlayOptions options = base;
	options.zone = kFloor;
	options.at = std::array<std::int32_t, 2>{kDoorX, kDoorZ + 1};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	for (int k = 0; k < 120 && g.state().zone != kCar; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	const formats::LocationRecord door{kFloor, kDoor, kDoorX, kDoorZ, static_cast<std::uint32_t>(sim::Facing::Up)};
	PT_CHECK(g.state().zone == kCar && g.state().returnPoint == door);
	for (int k = 0; k < 300 && g.state().zone == kCar; ++k) {
		PT_CHECK(g.step({.dz = 1}, k % 2 == 0).has_value());
	}
	PT_CHECK(g.state().zone == kFloor && g.state().x == kDoorX && g.state().z == kDoorZ);
	// Back in and riding: the attendant's menu picks another floor, which 283 makes the return point; the exit leads
	// there.
	constexpr std::int32_t kAttendantSide = 2, kExitX = 3;
	for (int k = 0; k < 30; ++k) {
		PT_CHECK(g.step({.dz = 1}).has_value());
	}
	for (int k = 0; k < 120 && g.state().zone != kCar; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	for (int k = 0; k < 40 && g.state().x > kAttendantSide; ++k) {
		PT_CHECK(g.step({.dx = -1}).has_value());
	}
	bool moved = false, boxed = false;
	for (int k = 0; k < 3000 && g.state().zone == kCar; ++k) {
		const script::ScriptState &sc = g.scripts();
		boxed = boxed || sc.floorBox.has_value();
		sim::FieldInput in{};
		const bool pick = sc.menu && sc.menu->shown && !moved;
		if (pick) {
			in.dz = 1;  // the next floor down the list
			moved = true;
		} else if (sc.contexts.empty() && k > 0) {
			in = g.state().x < kExitX ? sim::FieldInput{.dx = 1} : sim::FieldInput{.dz = 1};
		}
		PT_CHECK(g.step(in, !pick && k % 10 == 0).has_value());
	}
	const formats::LocationRecord rode = g.state().returnPoint;
	PT_CHECK(moved && g.state().zone == rode.zone && rode.zone != kFloor && rode.warp != formats::kNoWarp);
	// The floor box opened with the talk and closed as its script set the variable to kFloorBoxClosed.
	PT_CHECK(boxed && !g.scripts().floorBox);
	// With no warp in the record the exit leads to the zone's tile (0, 0), as the game passes on only zone and warp.
	apps::PlayOptions inCar = base;
	inCar.zone = kCar;
	inCar.at = std::array<std::int32_t, 2>{3, 6};
	inCar.facing = sim::Facing::Down;
	inCar.returnPoint = {kFloor, formats::kNoWarp, 12, 8, 1};
	if (auto car = apps::Game::create(image, inCar)) {
		for (int k = 0; k < 120 && (*car)->state().zone == kCar; ++k) {
			PT_CHECK((*car)->step({.dz = 1}).has_value());
		}
		PT_CHECK((*car)->state().zone == kFloor && (*car)->state().x == 0 && (*car)->state().z == 0);
	} else {
		PT_CHECK(false);
	}
	apps::PlayOptions pointed = base;
	pointed.scripts.returnPoint = script::ReturnPoint{kCar, 0, 1, 2, 3};
	auto set = apps::Game::create(image, pointed);
	PT_CHECK(set && (*set)->step({}).has_value() && !(*set)->scripts().returnPoint &&
			 ((*set)->state().returnPoint == formats::LocationRecord{kCar, 0, 1, 2, 3}));
}

// The walk out of a door (field-movement.md, Out of a door): out of the Pokémon Center onto its door in zone 418, the
// player is hidden on the door, walks one tile down on the field's frames while the pad is not read, and is free at
// kExitEnd; arriving inside on the mat starts no walk.
void walksOutOfDoor(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kTown = 418;
	constexpr std::int32_t kDoorX = 177, kDoorZ = 842;
	apps::PlayOptions options = base;
	options.zone = kTown;
	options.at = std::array<std::int32_t, 2>{kDoorX, kDoorZ + 1};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	for (int k = 0; k < 120 && g.state().zone == kTown; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	PT_CHECK(g.state().zone != kTown && !g.state().doorExit);
	for (int k = 0; k < 120 && g.state().zone != kTown; ++k) {
		PT_CHECK(g.step({.dz = 1}).has_value());
	}
	const sim::FieldState &s = g.state();
	PT_CHECK(s.zone == kTown && s.x == kDoorX && s.z == kDoorZ && s.doorExit && s.facing == sim::Facing::Down);
	PT_CHECK(sim::hiddenInWarp(s));
	if (!s.doorExit)
		return;
	// The Pokémon Center's door is a heavy one: 1544 as it opens, nothing as it closes (the harness heard the same).
	constexpr std::uint16_t kHeavyOpens = 1544;
	PT_CHECK(g.heard().sounds == std::vector<std::uint16_t>{kHeavyOpens});
	PT_CHECK(script::doorSound(s.doorExit->model, script::kDoorCloses) == std::nullopt);
	std::uint16_t was = s.doorExit->elapsed;
	bool walked = false;
	for (int k = 0; k < sim::kExitEnd && g.state().doorExit; ++k) {
		PT_CHECK(g.step({.dx = 1}).has_value());  // not read: the player goes only down
		const sim::FieldState &now = g.state();
		if (!now.doorExit)
			break;
		was = now.doorExit->elapsed;
		PT_CHECK(sim::hiddenInWarp(now) == (was < sim::kExitShown));
		PT_CHECK(now.x == kDoorX && now.z == (was < sim::kExitClose ? kDoorZ : kDoorZ + 1));
		walked = walked || now.motion == sim::Motion::Walk;
	}
	PT_CHECK(walked && was + 1 == sim::kExitEnd && !g.state().doorExit);
	PT_CHECK(g.state().x == kDoorX && g.state().z == kDoorZ + 1 && g.state().motion == sim::Motion::Stand);
	for (int k = 0; k < 4; ++k) {  // the pad is read again: right turns the player
		PT_CHECK(g.step({.dx = 1}).has_value());
	}
	PT_CHECK(g.state().facing == sim::Facing::Right);
}

// The lifts whose cars lead back (field-movement.md, Warps that lead back): in the TV station's and the Veilstone
// store's, the attendant's menu picks another floor, 283 makes that floor's door the return point and the exit leads
// there; Hearthome's car takes the player to its other floor by itself.
void liftsRide(const rom::Image &image, const apps::PlayOptions &base) {
	struct Lift {
		std::uint16_t floor, car;
		std::int32_t doorX, doorZ;
		std::int32_t talkX, talkZ;  // where the player stands to talk, facing `talk`
		std::int8_t talkDx, talkDz;
		bool asks;  // an attendant asks which floor; else the car's own script rides
	};
	constexpr std::int32_t kExitX = 3;
	for (const Lift l : {Lift{11, 18, 18, 3, 2, 6, -1, 0, true}, Lift{137, 142, 15, 2, 2, 6, -1, 0, true},
						 Lift{103, 105, 18, 2, 0, 0, 0, 0, false}}) {
		apps::PlayOptions options = base;
		options.zone = l.floor;
		options.at = std::array<std::int32_t, 2>{l.doorX, l.doorZ + 1};
		options.facing = sim::Facing::Up;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 120 && g.state().zone != l.car; ++k) {
			PT_CHECK(g.step({.dz = -1}).has_value());
		}
		for (int k = 0; l.asks && k < 60 && g.state().x > l.talkX; ++k) {
			PT_CHECK(g.step({.dx = -1}).has_value());
		}
		for (int k = 0; l.asks && k < 10; ++k) {
			PT_CHECK(g.step({.dx = l.talkDx, .dz = l.talkDz}).has_value());
		}
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		bool moved = false;
		const auto talking = [&] {
			return g.state().zone == l.car && !((moved || !l.asks) && g.scripts().contexts.empty());
		};
		for (int k = 0; k < 3000 && talking(); ++k) {
			const script::ScriptState &sc = g.scripts();
			const bool pick = sc.menu && sc.menu->shown && !moved;
			moved = moved || pick || sc.choice.has_value();  // a lift of two floors asks YES or NO
			PT_CHECK(g.step({.dz = static_cast<std::int8_t>(pick ? 1 : 0)}, l.asks && !pick && k % 10 == 0).has_value());
		}
		for (int k = 0; k < 200 && g.state().zone == l.car; ++k) {
			PT_CHECK(g.step(g.state().x < kExitX ? sim::FieldInput{.dx = 1} : sim::FieldInput{.dz = 1}).has_value());
		}
		const formats::LocationRecord rode = g.state().returnPoint;
		PT_CHECK((moved || !l.asks) && g.state().zone != l.floor && g.state().zone != l.car && g.scriptError().empty());
		PT_CHECK(!l.asks || (g.state().zone == rode.zone && !g.scripts().floorBox));
	}
}

// A trigger reached running or on the bike (field-movement.md, Step triggers): from (11, 20) down onto Iron Island's
// lift tile, the 604 comes 2 frames after the tile is reached, as tools/harness/field_trigger.py saw on frames 24 and
// 26 running, 17 and 19 on the bike. The field reads the pad every other frame (field-movement.md, Timings), and the
// harness's bike run pressed on the other parity from its walk and run: the engine's bike starts a frame later to match.
void triggerRunAndBike(const rom::Image &image, const apps::PlayOptions &base) {
	struct Way {
		bool bike;
		int reached;
	};
	for (const Way way : {Way{false, 24}, Way{true, 17}}) {
		apps::PlayOptions options = base;
		options.zone = 291;
		options.at = std::array<std::int32_t, 2>{11, 20};
		options.scripts.runningShoes = true;
		options.registered = apps::kBicycle;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		if (way.bike) {
			PT_CHECK(g.pressItem().has_value() && g.state().ride == sim::Ride::Bike);
			PT_CHECK(g.step({}).has_value());  // the other parity
		}
		const std::uint8_t floor = g.scripts().rideLift ? g.scripts().rideLift->floor : 0;
		int reached = -1, rode = -1;
		for (int k = 0; k < 100 && rode < 0; ++k) {
			PT_CHECK(g.step({.dz = 1, .run = !way.bike}).has_value());
			if (reached < 0 && g.state().z == 23)
				reached = k;
			if (g.scripts().rideLift && g.scripts().rideLift->floor != floor)
				rode = k;
		}
		std::printf("play_test: trigger %s: reached %d, 604 %d\n", way.bike ? "by bike" : "running", reached, rode);
		PT_CHECK(reached == way.reached && rode == reached + 2);
	}
}

// The Old Rod on Y before Twinleaf Town's water (field-movement.md, Fishing), where tools/harness/fishing_rods.py
// stands: the throw's sound, the field held, the "!", a press in time, the line, and the battle on water. Facing away
// from the water the rod's refusal shows.
void fishing(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 411, kOldRod = 445, kThrown = 0x650, kBitten = 0x5DD, kWater = 7;
	sim::battle::Battler lead;  // without one that can fight, a landed Pokémon starts no battle
	lead.species = 387;
	lead.level = 6;
	lead.attack = lead.defence = lead.speed = lead.spAttack = lead.spDefence = 11;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 0, 0, 0};
	lead.pp = {35, 0, 0, 0};
	const auto open = [&](sim::Facing facing, bool onBridge = false) {
		apps::PlayOptions options = base;
		options.party = {lead};
		options.zone = kZone;
		options.at = std::array<std::int32_t, 2>{107, 891};
		options.facing = facing;
		options.registered = kOldRod;
		options.onBridge = onBridge;
		return apps::Game::create(image, options);
	};
	std::optional<sim::Facing> water;
	for (const sim::Facing facing : {sim::Facing::Up, sim::Facing::Down, sim::Facing::Left, sim::Facing::Right}) {
		auto game = open(facing);
		PT_CHECK(game && (*game)->step({}).has_value());
		if (!game)
			return;
		auto check = (*game)->checkRod();
		PT_CHECK(check.has_value());
		if (check && *check == sim::fishing::Check::Allowed) {
			water = facing;
		} else {
			PT_CHECK((*game)->pressItem().has_value() && !(*game)->wild().cast && (*game)->scripts().message);
		}
	}
	PT_CHECK(water.has_value());
	if (!water)
		return;
	if (auto game = open(*water, true)) {
		PT_CHECK((*game)->checkRod() == sim::fishing::Check::NotHere);  // the same tile for a player on a bridge
	}
	bool landed = false;
	for (std::uint32_t seed = 1; seed < 40 && !landed; ++seed) {
		auto game = open(*water);
		if (!game)
			return;
		apps::Game &g = **game;
		g.pin({.field = seed});
		PT_CHECK(g.pressItem().has_value() && g.wild().cast);
		if (!g.wild().cast || !g.wild().cast->hooked)
			continue;
		const auto species = g.wild().cast->hooked->species;
		const auto stood = g.state();
		int thrown = 0, bitten = 0;
		for (int f = 1; f < 700 && !g.battle(); ++f) {
			const auto stage = g.wild().cast ? g.wild().cast->stage : sim::fishing::Stage::Packing;
			const bool press = stage == sim::fishing::Stage::Biting || stage == sim::fishing::Stage::Telling;
			const bool told = g.scripts().message.has_value(), reads = press && f % 8 == 0;
			PT_CHECK(g.step({.dx = static_cast<std::int8_t>(f % 4 / 2)}, reads).has_value());
			PT_CHECK(!told || reads || g.scripts().message);  // a direction does not close the line
			for (const std::uint16_t sound : g.heard().sounds) {
				thrown = sound == kThrown ? f : thrown;
				bitten = sound == kBitten ? f : bitten;
			}
			if (!g.battle())
				PT_CHECK(g.state().x == stood.x && g.state().z == stood.z && g.state().facing == stood.facing);
		}
		landed = g.battle().has_value();
		PT_CHECK(landed && thrown == 20 && bitten > thrown && !g.wild().cast);
		PT_CHECK(landed && g.battle()->battlers[1].species == species && g.battle()->terrain == kWater);
	}
	PT_CHECK(landed);
}

// A warp under a trigger (field-movement.md, Step triggers): onto zone 494's warp at (8, 13) from above, the warp
// leads to zone 497 while variable 0x410D is 0; while it is 1 the trigger's script starts instead, on the frame the
// tile is reached, and the player stays on the warp's tile (tools/harness/field_trigger.py). Zones 203 and 284, with
// the other warps under triggers, set their variable as the player enters. (Zone 494's own level script stops on 606,
// which has no meaning yet.)
void warpUnderTrigger(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 494, kVariable = 0x410D, kOtherZone = 497;
	constexpr std::int32_t kWarpX = 8, kWarpZ = 13;
	for (const std::uint16_t value : {std::uint16_t{0}, std::uint16_t{1}}) {
		apps::PlayOptions options = base;
		options.zone = kZone;
		options.at = std::array<std::int32_t, 2>{kWarpX, kWarpZ - 1};
		options.facing = sim::Facing::Down;
		PT_CHECK(script::setVariable(options.scripts, kVariable, value).has_value());
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		int reached = -1, started = -1;
		for (int k = 0; k < 120; ++k) {
			const bool idle = g.scripts().contexts.empty();
			PT_CHECK(g.step({.dz = 1}).has_value());
			if (reached < 0 && g.state().zone == kZone && g.state().z == kWarpZ)
				reached = k;
			if (started < 0 && idle && !g.scripts().contexts.empty())
				started = k;
		}
		if (value == 0) {
			PT_CHECK(g.state().zone == kOtherZone);
		} else {
			PT_CHECK(g.state().zone == kZone && g.state().x == kWarpX && g.state().z == kWarpZ && reached >= 0 &&
					 started == reached);
		}
	}
}

// Iron Island's lift (field-movement.md, Lifts): walking onto zone 291's lift tile, its step trigger (events.md,
// Triggers) runs script 2, whose 604 comes 2 frames after the tile is reached, as tools/harness/field_trigger.py saw;
// the player stays on the tile with the pad still held. The lift rides down from the top, or up from below; the
// player's height follows the ride, which plays its sounds, and the player is free when it ends, on the other floor.
void liftRidesInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 291;
	constexpr std::int32_t kLiftX = 11, kLiftZ = 23, kBelowZ = 26;  // 603 sets the lift below for an arrival at z 26
	constexpr std::int32_t kTop = 144 << 12, kBottom = 16 << 12;
	constexpr int kTriggerFrames = 2;  // from the frame the tile is reached to the 604's
	for (const bool fromTop : {true, false}) {
		apps::PlayOptions options = base;
		options.zone = kZone;
		options.at = std::array<std::int32_t, 2>{kLiftX, fromTop ? kLiftZ - 1 : kBelowZ};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		const std::int8_t dz = fromTop ? 1 : -1;
		const std::uint8_t floor = g.scripts().rideLift ? g.scripts().rideLift->floor : 0;
		int reached = -1, rode = -1;
		for (int k = 0; k < 100 && rode < 0; ++k) {
			PT_CHECK(g.step({.dz = dz}).has_value());
			if (reached < 0 && g.state().z == kLiftZ)
				reached = k;
			if (g.scripts().rideLift && g.scripts().rideLift->floor != floor)
				rode = k;
		}
		std::vector<std::uint16_t> started, stopped;
		int steps = 0;
		for (int k = 0; k < 600 && !g.scripts().contexts.empty(); ++k) {
			const std::int32_t y = g.state().y;
			PT_CHECK(g.step({.dz = dz}).has_value());
			steps += g.state().y != y ? 1 : 0;
			const auto &h = g.heard();
			started.insert(started.end(), h.sounds.begin(), h.sounds.end());
			stopped.insert(stopped.end(), h.stopped.begin(), h.stopped.end());
		}
		std::printf("play_test: lift %s: reached %d, 604 %d, at %d,%d y %d steps %d error [%s]\n",
					fromTop ? "down" : "up", reached, rode, g.state().x, g.state().z, g.state().y, steps,
					g.scriptError().c_str());
		PT_CHECK(reached >= 0 && rode == reached + kTriggerFrames && g.state().z == kLiftZ);
		PT_CHECK(g.scriptError().empty() && steps == 128 && g.state().y == (fromTop ? kBottom : kTop));
		PT_CHECK(std::ranges::contains(started, sim::kLiftArrivedSound) && std::ranges::contains(stopped, sim::kLiftSound));
	}
}

// 74's stopped sounds leave the state with the step that heard them, for the audio to stop (play-audio.md).
void soundsStopped(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.scripts.soundsStopped = {0x5DC, 0x602};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	PT_CHECK(g.step({}).has_value());
	PT_CHECK((g.heard().stopped == std::vector<std::uint16_t>{0x5DC, 0x602}) && g.scripts().soundsStopped.empty());
	PT_CHECK(g.step({}).has_value() && g.heard().stopped.empty());
}

// 43's message is drawn whole at once: the box opens on its last page, every letter printed
// (script-commands/000-099.md, Command 43); 44's starts on its first page with none.
void messageAtOnce(const rom::Image &image, const apps::PlayOptions &base) {
	const auto boxOf = [&](script::Message m) -> std::optional<apps::MessageBox> {
		apps::PlayOptions options = base;
		options.scripts.message = m;
		auto game = apps::Game::create(image, options);
		if (!game || !(*game)->step({}).has_value()) {
			return std::nullopt;
		}
		return (*game)->box();
	};
	bool tried = false;
	for (std::uint16_t i = 0; i < 40 && !tried; ++i) {
		const auto typed = boxOf({213, i});
		if (!typed || typed->pages < 2) {
			continue;
		}
		tried = true;
		const auto whole = boxOf({213, i, false, true});
		PT_CHECK(typed->page == 0 && !typed->printed());
		PT_CHECK(whole && whole->page == whole->pages - 1 && whole->printed() && whole->out());
	}
	PT_CHECK(tried);
}

// 135's and 143's entries (script-commands/100-199.md, Commands 135 and 143) go in the first 0 of their list at the
// step's end, 143's paired byte at its index, and stay in the game's state and its save.
void storeListsFilled(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.name.fill(0xFFFF);
	save.storeSecond[0] = 9;
	save.storeThird[0] = 1;
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options));
	using script::StoreList;
	options.scripts.listAdds = {{StoreList::Second, 5, 0}, {StoreList::Third, 4, 8}, {StoreList::Third, 0, 2}};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game || !(*game)->step({}).has_value()) {
		PT_CHECK(false);
		return;
	}
	const formats::Save live = (*game)->liveSave();
	PT_CHECK(live.storeSecond[0] == 9 && live.storeSecond[1] == 5 && live.storeSecond[2] == 0);
	PT_CHECK(live.storeThird[1] == 4 && live.storeThirdPairs[1] == 8 && live.storeThird[2] == 0 && live.storeThirdPairs[2] == 2);
	PT_CHECK((*game)->scripts().listAdds.empty());
	const std::vector<std::uint8_t> state = (*game)->save();
	PT_CHECK((*game)->load(state).has_value() && (*game)->save() == state && (*game)->liveSave().storeThirdPairs[1] == 8);
}

void goodsShopSold(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.money = 1000;
	save.battlePoints = 100;
	save.name.fill(0xFFFF);
	const auto opened = [&](std::uint8_t kind) -> std::unique_ptr<apps::Game> {
		apps::PlayOptions options = base;
		if (!apps::startFromSave(save, options))
			return nullptr;
		options.scripts.goodsShop = script::GoodsShop{kind, 0};
		auto game = apps::Game::create(image, options);
		return game ? std::move(*game) : nullptr;
	};
	struct Case {
		std::uint8_t kind;
		std::uint16_t first;
		std::uint32_t price;
	};
	for (const Case c : {Case{1, 7, 500}, Case{2, 1, 50}, Case{3, 333, 32}}) {
		auto game = opened(c.kind);
		PT_CHECK(game != nullptr);
		if (!game)
			continue;
		auto stock = game->goodsStock();
		PT_CHECK(stock && !stock->numbers.empty() && stock->numbers[0] == c.first && stock->rows[0].price == c.price);
		const std::uint32_t before = game->goodsFunds();
		PT_CHECK(game->buyGoods(c.first, 1) == sim::mart::GoodsRefusal::None && game->goodsFunds() == before - c.price);
		const sim::mart::Holdings held = game->goodsHeld();
		PT_CHECK(c.kind != 1 || held.store[0] == 7);
		PT_CHECK(c.kind != 2 || held.seals[0] == 1);
		PT_CHECK(c.kind != 3 || (held.points == 68 && game->wild().money == 1000));
		const std::vector<std::uint8_t> state = game->save();
		PT_CHECK(game->load(state).has_value() && game->goodsHeld() == held && game->save() == state);
		game->closeGoodsShop();
		PT_CHECK(!game->scripts().goodsShop && !game->goodsStock());
	}
}

}  // namespace pt::play_test

namespace pt::play_test {

// Trainer sight (trainer-sight.md): on Route 202 (zone 343), 5 tiles below the trainer at (166, 813), range 5 and
// looking down, the sight test fills slot 0 and starts script 3928, whose 182 walks the trainer up to the tile above
// the player, and the player then faces it; its talk then runs to the battle. Beaten (flag 0x550 + 1), nobody sees
// the player.
void trainerSees(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoute202 = 343, kTrainer = 1, kTrainerScript = 3000;
	constexpr std::int32_t kX = 166, kZ = 818;
	constexpr int kFrames = 600, kTalkFrames = 2000, kPressEvery = 8;
	sim::battle::Battler lead;  // a level 6 Turtwig, as grassToBattle's
	lead.species = 387;
	lead.level = 6;
	lead.attack = 14;
	lead.defence = 13;
	lead.speed = 9;
	lead.spAttack = 11;
	lead.spDefence = 13;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	for (const bool beaten : {false, true}) {
		apps::PlayOptions options = base;
		options.party = {lead};
		options.zone = kRoute202;
		options.at = std::array<std::int32_t, 2>{kX, kZ};
		PT_CHECK(script::setFlag(options.scripts, sim::kFirstBeatenFlag + kTrainer, beaten).has_value());
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		bool seen = false;
		int turned = -1;
		for (int k = 0; k < kFrames && turned < 0; ++k) {
			PT_CHECK(g.step({}).has_value());
			if (!seen && g.scripts().sightings[0]) {
				seen = true;
				const script::ScriptState::Sighting &s = *g.scripts().sightings[0];
				PT_CHECK(g.scripts().number == sim::kSightScript && !g.scripts().sightings[1]);
				PT_CHECK(s.distance == 5 && s.direction == 1 && s.script == kTrainerScript && s.trainer == kTrainer);
				PT_CHECK(s.kind == script::SightKind::One && s.person == 0);
			}
			if (seen && g.state().facing == sim::Facing::Up)
				turned = k;
		}
		std::printf("play_test: trainer sight%s: seen %d, turned at %d\n", beaten ? " (beaten)" : "", seen, turned);
		PT_CHECK(seen == !beaten && (turned >= 0) == !beaten);
		if (!beaten) {
			const auto trainer = std::ranges::find_if(g.state().people, [](const sim::Person &p) { return p.index == 0; });
			PT_CHECK(trainer != g.state().people.end() && trainer->x == kX && trainer->z == kZ - 1);
			int battle = -1;
			for (int k = 0; k < kTalkFrames && battle < 0; ++k) {
				PT_CHECK(g.step({}, k % kPressEvery == 0).has_value());
				if (g.battle())
					battle = k;
			}
			std::printf("play_test: trainer sight: battle at %d\n", battle);
			PT_CHECK(battle >= 0);
		}
	}
}

// Cut and Rock Smash (talking.md, The person talked to): talked to from below with a party member that knows the
// move, Eterna's tree (zone 65, id 14, flag 32) and a rock of zone 199 (id 1, flag 32) run their script through the
// cut-in; the person goes and the hide flag is set. A talk puts the person's id in 0x800D, which 101 removes.
void cutAndSmash(const rom::Image &image, const apps::PlayOptions &base) {
	struct Obstacle {
		std::uint16_t zone, move;
		std::int32_t x, z;
	};
	constexpr std::uint16_t kCut = 15, kRockSmash = 249, kHideFlag = 32;
	constexpr std::uint8_t kAllBadges = 0xFF;
	for (const Obstacle o : {Obstacle{65, kCut, 304, 521}, Obstacle{199, kRockSmash, 19, 28}}) {
		sim::battle::Battler lead;
		lead.species = 387;
		lead.level = 30;
		lead.hp = lead.maxHp = 80;
		lead.moves = {o.move, 33, 0, 0};
		apps::PlayOptions options = base;
		options.party = {lead};
		options.badges = kAllBadges;
		options.zone = o.zone;
		options.at = std::array<std::int32_t, 2>{o.x, o.z + 1};
		options.facing = sim::Facing::Up;
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made)
			continue;
		apps::Game &g = **made;
		const auto standing = [&] {
			return std::ranges::any_of(g.state().people, [&](const sim::Person &p) { return p.x == o.x && p.z == o.z; });
		};
		PT_CHECK(standing() && g.step({}, true).has_value() && g.state().talking.has_value());
		bool cutIn = false;
		for (int k = 0; k < 3000 && !g.scripts().contexts.empty(); ++k) {
			cutIn = cutIn || g.scripts().cutIn.has_value();
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
		}
		const auto hidden = script::flag(g.scripts(), kHideFlag);
		std::printf("play_test: move %u in zone %u: cut-in %d, standing %d\n", o.move, o.zone, cutIn, standing());
		PT_CHECK(g.scriptError().empty() && cutIn && !standing() && hidden && *hidden);
	}
}

// Route 207's trainers 34 and 35 (zone 353) see the player on one line. With two able members both come up and fight
// together (battle-doubles.md, Two single trainers): one battle, both beaten flags set by its win, and then a walk past
// both starts nothing.
void twoTrainersTogether(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 353, kFirst = 34, kSecond = 35;
	constexpr std::int32_t kLineX = 320, kAside = kLineX + 1, kNorth = 710, kSouth = 716;
	constexpr int kFrames = 12000, kWalkFrames = 600, kPressEvery = 8;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 100;
	member.hp = member.maxHp = 300;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 250;
	member.moves = {33, 0, 0, 0};
	member.pp = {35, 0, 0, 0};
	apps::PlayOptions options = base;
	options.party = {member, member};
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kLineX + 1, 713};
	options.facing = sim::Facing::Left;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 353: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	int battles = 0;
	bool together = false;
	bool inBattle = false;
	const auto frame = [&](sim::FieldInput input, bool a) {
		if (g.doubles()) {
			const sim::battle::BattleState &on = *g.doubles();
			inBattle = true;
			together = together || (on.twoTrainers && g.wild().trainer == kFirst && g.wild().secondTrainer == kSecond);
			const std::uint8_t foe = on.battlers[1].hp > 0 ? 1 : 3;
			auto turn = g.chooseDouble({sim::battle::Choice{0, foe}, sim::battle::Choice{0, foe}});
			PT_CHECK(turn.has_value());
			return turn.has_value();
		}
		if (inBattle) {
			inBattle = false;
			++battles;
		}
		auto stepped = g.step(input, a);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 353: %s\n", stepped.error().message.c_str());
		}
		return stepped.has_value();
	};
	for (int k = 0; k < kFrames && battles < 1; ++k) {
		const bool walking = g.state().x > kLineX;
		if (!frame(walking ? sim::FieldInput{.dx = -1} : sim::FieldInput{}, !walking && k % kPressEvery == 0)) {
			return;
		}
	}
	// A step aside, then up to 710 and down to 716: past both.
	int northmost = g.state().z, southmost = g.state().z;
	for (int k = 0; k < kWalkFrames && g.state().x != kAside; ++k) {
		const bool idle = g.scripts().contexts.empty() && !g.battle() && !g.doubles();
		if (!frame(idle ? sim::FieldInput{.dx = 1} : sim::FieldInput{}, !idle && k % kPressEvery == 0)) {
			return;
		}
	}
	for (const auto &[dz, end] : {std::pair<std::int8_t, std::int32_t>{-1, kNorth}, {1, kSouth}}) {
		for (int k = 0; k < kWalkFrames && g.state().z != end; ++k) {
			const bool idle = g.scripts().contexts.empty() && !g.battle() && !g.doubles();
			if (!frame(idle ? sim::FieldInput{.dz = dz} : sim::FieldInput{}, !idle && k % kPressEvery == 0)) {
				return;
			}
			northmost = std::min(northmost, g.state().z);
			southmost = std::max(southmost, g.state().z);
		}
	}
	const auto beaten = [&](std::uint16_t trainer) {
		const auto f = script::flag(g.scripts(), sim::kFirstBeatenFlag + trainer);
		return f && *f;
	};
	std::printf("play_test: Route 207's two trainers: %d battles, beaten %d %d, walked %d to %d\n", battles,
				beaten(kFirst), beaten(kSecond), northmost, southmost);
	PT_CHECK(battles == 1 && together && beaten(kFirst) && beaten(kSecond) && northmost == kNorth &&
			 southmost == kSouth && g.state().x == kAside);
}

// Spear Pillar's two grunts (zone 220, script 3): with 0x4098 at 0 and two able members, the step onto (31, 48) starts
// the script, whose 229 asks for trainers 521 and 527 with no partner: both fight together, and after the win the
// script sets 0x4098 to 1, and the way up is open.
void spearPillarGrunts(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 220, kGate = 0x4098, kOpen = 1;
	constexpr std::int32_t kGateZ = 48;
	constexpr int kFrames = 12000, kPressEvery = 8;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 100;
	member.hp = member.maxHp = 300;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 250;
	member.moves = {33, 0, 0, 0};
	member.pp = {35, 0, 0, 0};
	apps::PlayOptions options = base;
	options.party = {member, member};
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{31, 52};
	options.facing = sim::Facing::Up;
	sim::options::Options set = sim::options::fromWord(options.scripts.options);
	set.values[static_cast<std::size_t>(sim::options::Row::Style)] = sim::options::kShiftStyle + 1;  // SET
	options.scripts.options = sim::options::toWord(set, options.scripts.options);
	PT_CHECK(script::setVariable(options.scripts, kGate, 0).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 220: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	bool fought = false;
	const auto gate = [&] { return script::variable(g.scripts(), kGate).value_or(0); };
	for (int k = 0; k < kFrames && gate() != kOpen; ++k) {
		if (g.doubles()) {
			fought = fought || g.doubles()->twoTrainers;
			const std::uint8_t foe = g.doubles()->battlers[1].hp > 0 ? 1 : 3;
			auto turn = g.chooseDouble({sim::battle::Choice{0, foe}, sim::battle::Choice{0, foe}});
			PT_CHECK(turn.has_value());
			if (!turn) {
				std::printf("play_test: zone 220 turn: %s\n", turn.error().message.c_str());
				return;
			}
			continue;
		}
		const bool walking = g.state().z > kGateZ && g.scripts().contexts.empty() && !fought;
		auto stepped = g.step(walking ? sim::FieldInput{.dz = -1} : sim::FieldInput{}, !walking && k % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 220: %s\n", stepped.error().message.c_str());
			return;
		}
	}
	std::printf("play_test: Spear Pillar's grunts: fought %d, 0x4098 %u, error '%s'\n", fought, gate(),
				g.scriptError().c_str());
	PT_CHECK(fought && gate() == kOpen && g.scriptError().empty());
}

// A zone's entry script moves a person before they are placed (tools/harness/entry_moves.py): person 30 of zone 373, with
// the badge and the flag the script asks for, and without the flag.
void entryMoves(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 373, kPerson = 30, kMoves = 259, kHides = 538;
	for (const bool moves : {true, false}) {
		apps::PlayOptions options = base;
		options.zone = kZone;
		options.at = std::array<std::int32_t, 2>{647, 812};
		options.badges = 0xFF;
		PT_CHECK(script::setFlag(options.scripts, kMoves, moves) && script::setFlag(options.scripts, kHides, false));
		auto game = apps::Game::create(image, options);
		PT_CHECK(game && (*game)->step({}));
		if (!game) {
			continue;
		}
		const auto &people = (*game)->state().people;
		const auto person = std::ranges::find(people, kPerson, &sim::Person::id);
		PT_CHECK(person != people.end() && person->x == (moves ? 654 : 683) && person->z == (moves ? 812 : 833));
	}
}

}  // namespace pt::play_test
