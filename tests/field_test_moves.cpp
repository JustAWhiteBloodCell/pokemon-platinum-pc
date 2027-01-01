// Movement lists, surfing, the bike, ledges, bridges, slopes, facing tiles, the waterfall, climbing and weather
// (field_test.cpp runs them).

#include "field_test_parts.h"

// Movement lists (94): the field takes a request on the frame it is made, plays it a frame later, and counts it done
// 2 frames after its repeats (tools/harness/script_movement.py). A walk moves a tile at the end of each repeat; a
// request for an id no one has is done at once. While the player's own list runs the pad is not read. A warp drops
// the lists (O40).
void scriptedMovement() {
	Run r;
	r.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	script::ScriptState scripts;
	const auto frame = [&](FieldInput in) {
		r.world.follow(r.state, scripts);
		auto next = r.field->step(r.state, in, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
	};
	scripts.moves = {{4, {{12, 2}, {1, 1}}}, {77, {{12, 1}}}};
	scripts.moving = 2;
	frame({});
	PT_CHECK(scripts.moves.empty() && scripts.moving == 1 && r.state.scripted.size() == 1);
	int done = 0;
	for (int k = 1; k < 100 && scripts.moving > 0; ++k) {
		frame({});
		const sim::Person &a = r.state.people[0];
		if (k == 16)
			PT_CHECK(a.z == 7 && a.facing == Facing::Up && a.motion == Motion::Walk);
		if (k == 17)
			PT_CHECK(a.z == 6);
		if (k == 20) {
			auto back = sim::load(sim::save(r.state));
			PT_CHECK(back && *back == r.state);
		}
		done = k;
	}
	PT_CHECK(done == 2 * 16 + 2 + 2 && r.state.scripted.empty());
	PT_CHECK(r.state.people[0].x == 7 && r.state.people[0].z == 5 && r.state.people[0].facing == Facing::Down);

	// 0xF2 names the person with movement code 0x30 (tools/harness/script_follower.py).
	r.state.people[1].movement = 0x30;
	const auto fx = r.state.people[1].x;
	const auto parity = r.state.frames & 1;
	scripts.moves = {{0xF2, {{14, 1}}}};
	scripts.moving = 1;
	for (int k = 0; k < 40 && scripts.moving > 0; ++k)
		frame({});
	PT_CHECK(scripts.moving == 0 && r.state.people[1].x == fx - 1 && r.state.people[1].facing == Facing::Left);
	r.state.people[1].x = fx;
	if ((r.state.frames & 1) != parity)
		frame({});  // the pad is read every other frame: keep the cases below on the frames they had

	// 776 makes 0xF1's hidden stand-in on its tile, 94 on 0xF1 walks it, and 777 deletes it; no one else moves
	// (tools/harness/script_standin.py).
	{
		const auto before = r.state.people;
		scripts.standIns = {{true, 4, 9}};
		scripts.moves = {{0xF1, {{14, 1}}}};
		scripts.moving = 1;
		for (int k = 0; k < 40 && scripts.moving > 0; ++k)
			frame({});
		const auto in = std::ranges::find_if(r.state.people, [](const sim::Person &p) { return p.index == 0xF1; });
		PT_CHECK(scripts.moving == 0 && scripts.standIns.empty() && in != r.state.people.end() && in->hidden &&
				 in->look == 0x2000 && in->x == 3 && in->z == 9);
		auto back = sim::load(sim::save(r.state));
		PT_CHECK(back && *back == r.state);
		PT_CHECK(sim::cameraPosition(r.state) == sim::position(r.state));
		scripts.standIns = {{}};
		frame({});
		PT_CHECK(r.state.people.size() == before.size() && scripts.standIns.empty());
		// 102 makes it with the camera on it; deleting it puts the camera back on the player
		// (tools/harness/script_camera.py).
		scripts.standIns = {{true, 4, 9, true}};
		frame({});
		const auto focus = std::ranges::find_if(r.state.people, [](const sim::Person &p) { return p.index == 0xF1; });
		PT_CHECK(r.state.focusStandIn && focus != r.state.people.end() && sim::cameraPosition(r.state) == sim::position(*focus));
		auto kept = sim::load(sim::save(r.state));
		PT_CHECK(kept && *kept == r.state);
		scripts.standIns = {{}};
		frame({});
		PT_CHECK(!r.state.focusStandIn && sim::cameraPosition(r.state) == sim::position(r.state));
		if ((r.state.frames & 1) != parity)
			frame({});
	}

	// The player's list: the pad held left is not read.
	scripts.moves = {{255, {{13, 1}}}};
	scripts.moving = 1;
	for (int k = 0; k < 30 && (scripts.moving > 0 || k == 0); ++k)
		frame(left);
	PT_CHECK(scripts.moving == 0 && r.state.x == 10 && r.state.z == 10 && r.state.facing == Facing::Down);

	// 71 locks the facing: a walk up moves the player but keeps them facing left, and a turn keeps it too; after 72
	// a walk faces its way (tools/harness/script_movement.py, the facing lock).
	r.state.facing = Facing::Left;
	scripts.moves = {{255, {{71, 1}, {12, 1}, {35, 1}}}};
	scripts.moving = 1;
	for (int k = 0; k < 60 && (scripts.moving > 0 || k == 0); ++k)
		frame({});
	PT_CHECK(scripts.moving == 0 && r.state.z == 9 && r.state.facing == Facing::Left && r.state.facingLocked);
	{
		auto back = sim::load(sim::save(r.state));
		PT_CHECK(back && back->facingLocked);
	}
	scripts.moves = {{255, {{72, 1}, {13, 1}}}};
	scripts.moving = 1;
	for (int k = 0; k < 60 && (scripts.moving > 0 || k == 0); ++k)
		frame({});
	PT_CHECK(scripts.moving == 0 && r.state.z == 10 && r.state.facing == Facing::Down && !r.state.facingLocked);

	// A list left running when the player warps is dropped.
	scripts.moves = {{4, {{66, 5}}}};
	scripts.moving = 1;
	r.state.x = 10, r.state.z = 9, r.state.facing = Facing::Down;
	for (int k = 0; k < 200 && r.state.zone == 0; ++k)
		frame(down);
	PT_CHECK(r.state.zone == 1 && r.state.scripted.empty());
}

// A walker bumps on water. 192's ask makes the player surf at once and hop onto the faced tile, on it 16 frames
// later; surfing, a step takes 8 frames, run or not, and the hop back to the bank 16; the player walks again the frame
// after (field-movement.md, Surfing).
void surfing() {
	Run r;
	r.state = {0, 3, 24, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.hold(down) == 34 && r.state.z == 24 && r.state.ride == sim::Ride::Walk);
	r.scripts.surfAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.surfAsked);
	PT_CHECK(r.state.ride == sim::Ride::Surf && r.state.motion == Motion::Hop);
	// The hop is drawn along its way, as a walk is (tools/harness/surf_draw.py: z grows steadily over the hop).
	bool along = true;
	std::int32_t drawnZ = sim::position(r.state)[2];
	for (int k = 0; k < 16; ++k) {
		r.step({});
		const std::int32_t z = sim::position(r.state)[2];
		along = along && z > drawnZ && z < fx(25 * 16 + 8);
		drawnZ = z;
	}
	PT_CHECK(along && r.state.z == 24 && r.state.motion == Motion::Hop && sim::load(sim::save(r.state)) == r.state);
	r.step({});
	PT_CHECK(r.state.z == 25 && r.state.motion == Motion::Stand && r.state.ride == sim::Ride::Surf);
	PT_CHECK(sim::position(r.state)[2] == fx(25 * 16 + 8));
	r.step({});  // the pad is read on even frames
	PT_CHECK(r.hold(down) == 8 && r.state.z == 26);
	PT_CHECK(r.hold({0, 1, true}) == 8 && r.state.z == 27);
	PT_CHECK(r.hold(down) == 16 && r.state.z == 28 && r.state.ride == sim::Ride::Surf);
	r.step({});
	PT_CHECK(r.state.ride == sim::Ride::Walk);
}

// The bike (field-movement.md, The bicycle; tools/harness/field_bike.py): 200 gets on and off; the steady gear takes 6
// frames a tile and stops when let go; a new B press switches gears; the other gear takes 12, 8, 6, then 4 frames a
// tile and, let go, rolls on a tile in 6 and one in 8 before it stops; a moving bike takes a new direction without a
// turn, and a bump stops it.
void bike() {
	Run r;
	r.state = {0, 0, 14, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.scripts.bikeAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.bikeAsked && r.state.ride == sim::Ride::Bike);
	PT_CHECK(r.hold(right) == 6 && r.state.x == 1 && r.state.speed == 2);
	PT_CHECK(r.hold(right) == 6 && r.state.x == 2);
	PT_CHECK(r.hold({}) == 1 && r.state.speed == 0);
	r.step({0, 0, true, true});  // B pressed: the gear switches, and B does not run
	PT_CHECK(r.state.fastGear && r.state.motion == Motion::Stand);
	std::vector<int> taken;
	for (int k = 0; k < 5; ++k)
		taken.push_back(r.hold(right));
	PT_CHECK((taken == std::vector<int>{12, 8, 6, 4, 4}) && r.state.x == 7 && r.state.speed == sim::kBikeTopSpeed);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	PT_CHECK(r.hold(down) == 4 && r.state.x == 7 && r.state.z == 15);  // no turn at speed
	PT_CHECK(r.hold({}) == 6 && r.hold({}) == 8 && r.state.z == 17 && r.state.speed == 1);
	PT_CHECK(r.hold({}) == 1 && r.state.speed == 0 && r.state.motion == Motion::Stand);
	r.step({});  // the pad is read on even frames
	PT_CHECK(r.hold(left) == 6 && r.state.facing == Facing::Left && r.state.x == 7);  // standing, a turn
	r.step({0, 0, false, true});
	PT_CHECK(!r.state.fastGear);
	r.scripts.bikeAsked = false;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Walk);
	r.step({});
	PT_CHECK(r.hold(left) == 16);
}

// Ledges (field-movement.md, Ledges): down onto a 0x3B tile jumps two tiles in 32 frames, walking or on the bike, and
// the bike's speeding gear gains a level; up from below, or onto it from the side, is a bump.
void ledges() {
	Run r;
	// The next step reads the pad (the field reads it on even frames).
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 14, 14, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(down) == 16 && r.state.z == 15);
	ready();
	r.step(down);
	constexpr std::int32_t tile = sim::FieldWorld::kTileUnits;
	PT_CHECK(r.state.motion == Motion::Jump && sim::position(r.state)[2] == 15 * tile + tile / 2);
	int taken = 1;
	for (; taken < 16; ++taken)
		r.step(down);
	const auto over = sim::position(r.state)[2];
	PT_CHECK(over > 16 * tile && over < 17 * tile);  // halfway, over the ledge
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	while (r.state.motion != Motion::Stand) {
		r.step(down);
		++taken;
	}
	PT_CHECK(taken == 32 && r.state.z == 17);
	ready();
	PT_CHECK(r.hold(up) == 6 && r.state.facing == Facing::Up);
	ready();
	PT_CHECK(r.hold(up) == 34 && r.state.z == 17);  // a bump
	r.state = {0, 13, 16, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(right) == 34 && r.state.x == 13);
	r.state = {0, 14, 13, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	r.scripts.bikeAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Bike);
	r.step({0, 0, true, true});  // the speeding gear
	PT_CHECK(r.state.fastGear);
	ready();
	PT_CHECK(r.hold(down) == 12 && r.hold(down) == 8 && r.state.z == 15 && r.state.speed == 2);
	PT_CHECK(r.hold(down) == 32 && r.state.z == 17 && r.state.speed == sim::kBikeTopSpeed);
}

// A warp into a zone that does not allow the bike takes the rider off, the gear kept; into one that does, not. The
// bike's music ends at both (field-movement.md, The bicycle; tools/harness/field_bike_zone.py).
void bikeThroughWarps() {
	constexpr std::uint16_t kAllowed = 0, kNotAllowed = 1;
	for (const std::uint16_t zone : {kAllowed, kNotAllowed}) {
		Run r;
		r.state = {0, 0, 14, 0, Facing::Right, Motion::Stand, 0, 0, 1};
		r.state.ride = sim::Ride::Bike;
		r.state.fastGear = true;
		r.state.speed = sim::kBikeTopSpeed;
		r.scripts.music = script::kBikeMusic;
		r.scripts.warpTo = script::WarpTo{zone, 2, 7, 0};
		PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.zone == zone && r.state.fastGear);
		const bool on = zone == kAllowed;
		PT_CHECK(r.state.ride == (on ? sim::Ride::Bike : sim::Ride::Walk));
		PT_CHECK(!r.scripts.music && (on || r.state.speed == 0));
	}
}

// Deep grass (6, 20) on the bike (field-movement.md, The bicycle): a bump of 34 frames that stops it; walking, a step.
void bikeBlocked() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 4, 20, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.scripts.bikeAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Bike);
	ready();
	PT_CHECK(r.hold(right) == 6 && r.state.x == 5);
	ready();
	PT_CHECK(r.hold(right) == 34 && r.state.x == 5 && r.state.speed == 0);
	r.scripts.bikeAsked = false;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Walk);
	ready();
	PT_CHECK(r.hold(right) == 16 && r.state.x == 6);
}

// A narrow bridge (field-movement.md, The bicycle): a walker bumps at its first plank; the bike rides along it, and a
// direction across it does nothing, not even a turn.
void narrowBridge() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 9, 22, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(right) == 16 && r.state.x == 10);
	ready();
	PT_CHECK(r.hold(right) == 34 && r.state.x == 10);
	r.state = {0, 9, 22, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.scripts.bikeAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Bike);
	ready();
	PT_CHECK(r.hold(right) == 6 && r.hold(right) == 6 && r.state.x == 11);
	ready();
	PT_CHECK(r.hold(up) == 1 && r.hold(up) == 1 && r.state.facing == Facing::Right && r.state.z == 22);
	ready();
	PT_CHECK(r.hold(right) == 6 && r.state.x == 12);
	PT_CHECK(r.world.bikeCheck(r.state, r.scripts) == sim::BikeCheck::CantGetOff);  // no getting off on a bridge
	// Under it, not from its end, the plank stops nobody.
	r.state = {0, 12, 21, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(down) == 16 && r.state.z == 22 && !r.state.onBridge);
	ready();
	PT_CHECK(r.hold(down) == 16 && r.state.z == 23);
}

// A bridge over water (field-movement.md, Bridges): from its end the player walks over it, off it the mark goes; not on
// the bridge its tiles are water, and Surf is offered only then.
void bridgeOverWater() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 2, 23, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	for (const bool on : {true, true, true, true, false}) {
		ready();
		PT_CHECK(r.hold(right) == 16 && r.state.onBridge == on);
	}
	PT_CHECK(r.state.x == 7);
	r.state = {0, 4, 22, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(down) == 34 && r.state.z == 22);
	PT_CHECK(sim::isWater(0x73, false) && !sim::isWater(0x73, true) && sim::isWater(0x10, true) && !sim::isWater(0x76, false));
}

// The Cycling Road (script-commands/200-299.md, Command 201): with 201's bit, the bike with no direction held is
// pulled down its slope tiles, 4 frames a tile, facing down, and off them stops; the bike cannot be got off. Without
// the bit, or with a direction held, nothing pulls.
void cyclingRoad() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 26, 2, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.scripts.bikeAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Bike);
	PT_CHECK(r.world.bikeCheck(r.state, r.scripts) == sim::BikeCheck::Allowed);
	ready();
	PT_CHECK(r.hold({}) == 1 && r.state.z == 2 && r.state.motion == Motion::Stand);  // no bit: no pull
	r.scripts.slopeRide = true;
	PT_CHECK(r.world.bikeCheck(r.state, r.scripts) == sim::BikeCheck::CantGetOff);
	ready();
	PT_CHECK(r.hold({}) == 1 && r.state.z == 2);  // put on the road, not ridden on over its end: no pull either
	r.state.onBridge = true;
	ready();
	PT_CHECK(r.hold({}) == 4 && r.state.z == 3 && r.state.facing == Facing::Down);
	ready();
	PT_CHECK(r.hold({}) == 4 && r.hold({}) == 4 && r.state.z == 5);
	ready();
	PT_CHECK(r.hold({}) == 1 && r.state.z == 5 && r.state.motion == Motion::Stand);  // off the slope tiles: stays
}

// Deep mud (field-movement.md, Deep mud): the tile holds the player until the fifth press of a way they do not face.
void deepMud() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 2, 24, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(right) == 16 && r.state.x == 3 && r.state.mud == 1);
	for (int k = 0; k < 40; ++k)
		r.step(right);
	PT_CHECK(r.state.x == 3 && r.state.mud == 1 && r.state.motion == Motion::Stand);
	// A press held on counts once.
	for (int k = 0; k < 40; ++k)
		r.step(up);
	PT_CHECK(r.state.z == 24 && r.state.mud == 2 && r.state.facing == Facing::Up);
	for (const FieldInput &way : {right, up, right}) {
		ready();
		PT_CHECK(r.hold(way) == 6 && r.state.x == 3 && r.state.z == 24);
	}
	PT_CHECK(r.state.mud == 5);
	const auto saved = sim::save(r.state);
	const auto back = sim::load(saved);
	PT_CHECK(back && *back == r.state);
	ready();
	r.step(up);
	PT_CHECK(r.state.motion == Motion::Struggle && r.state.mud == 0 && r.state.facing == Facing::Up);
	int frames = 1;
	for (; r.state.motion == Motion::Struggle; ++frames)
		r.step({});
	PT_CHECK(frames == 18 && r.state.x == 3 && r.state.z == 24);
	// Free, they turn on the tile and walk to the next, which holds them again.
	ready();
	PT_CHECK(r.hold(right) == 6 && r.state.mud == 0);
	ready();
	PT_CHECK(r.hold(right) == 16 && r.state.x == 4 && r.state.mud == 1);
	// Taken elsewhere, they are free.
	r.state.x = 10;
	ready();
	r.step({});
	r.step({});
	PT_CHECK(r.state.mud == 0);
}

// Deep snow and ice (ice-and-snow.md): a step begun on 0xA3 takes 64 frames, on 0xA2 32, on 0xA1 16, running or
// not; a step onto ice goes on a tile every 8 frames, a direction held not taken, until the wall.
void snowAndIce() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	constexpr FieldInput runRight{1, 0, true};
	r.scripts.runningShoes = true;
	r.state = {0, 2, 30, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(runRight) == 64 && r.state.x == 3);
	ready();
	PT_CHECK(r.hold(runRight) == 32 && r.state.x == 4);
	ready();
	PT_CHECK(r.hold(runRight) == 16 && r.state.x == 5);
	ready();
	PT_CHECK(r.hold(runRight) == 8 && r.state.x == 6);  // off the snow, running again
	r.state = {0, 19, 30, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(right) == 16 && r.state.x == 20 && r.state.sliding);
	std::vector<int> slid;
	for (int k = 0; k < 4; ++k) {
		ready();
		slid.push_back(r.hold(up));
	}
	PT_CHECK((slid == std::vector<int>{8, 8, 8, 8}) && r.state.x == 24 && r.state.z == 30);
	ready();
	PT_CHECK(r.hold(up) > 1 && r.state.z == 30 && r.state.facing == Facing::Up);  // the slide over: up turns
	PT_CHECK(!r.state.sliding);
}

// Push tiles (field-movement.md, Push tiles): 2 frames after the step onto one the player goes its way, 16 frames a
// tile, turning round, whatever is held; the next push tile turns the way, and they stop where the way is barred.
void pushTiles() {
	Run r;
	r.state = {0, 23, 18, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	std::vector<Facing> faced;
	std::vector<std::array<std::int32_t, 2>> tiles;
	int frames = 0;
	do {
		r.step(frames == 0 ? right : left);
		++frames;
		if (faced.empty() || r.state.facing != faced.back())
			faced.push_back(r.state.facing);
		if (const std::array at{r.state.x, r.state.z}; tiles.empty() || at != tiles.back())
			tiles.push_back(at);
		auto kept = sim::load(sim::save(r.state));
		PT_CHECK(kept && *kept == r.state);
	} while (r.state.motion != Motion::Stand && frames < 1000);
	PT_CHECK(frames == 16 + 2 + 6 * 16 && r.state.facing == Facing::Up && !r.state.sliding && r.state.speed == 0);
	PT_CHECK(tiles == (std::vector<std::array<std::int32_t, 2>>{
						  {23, 18}, {24, 18}, {25, 18}, {26, 18}, {27, 18}, {28, 18}, {28, 17}, {28, 16}}));
	constexpr Facing U = Facing::Up, D = Facing::Down, L = Facing::Left, R = Facing::Right;
	PT_CHECK(faced == (std::vector{R, U, L, D, R, U, L, D, R, U, L, D, R, U, L, D, U, L, D, R, U, L, D, R, U}));
	// Someone on the way ends it on the tile before them.
	r.state = {0, 23, 18, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	sim::Person p;
	p.x = 27, p.z = 18;
	r.state.people.push_back(p);
	r.hold(right);
	PT_CHECK(r.state.x == 26 && r.state.z == 18 && r.state.facing == Facing::Right && !r.state.sliding);
}

// Snowballs (ice-and-snow.md): one ahead of a slide with no count ends it and stays; with a count each on the way
// breaks, at the count's pace, is drawn breaking for kSnowballFrames, and the state saved meanwhile loads the same.
void snowballs() {
	const auto onIce = [](Run &r, std::uint8_t count) {
		r.state = {0, 20, 30, 0, Facing::Right, Motion::Stand, 0, 0, 1};
		r.state.sliding = 1;
		r.state.speed = count;
		for (const std::int32_t x : {22, 23}) {
			sim::Person ball;
			ball.index = static_cast<std::uint16_t>(x), ball.look = sim::kSnowballLook, ball.x = x, ball.z = 30;
			r.state.people.push_back(ball);
		}
		if (r.state.frames % 2 == 0)
			++r.state.frames;
	};
	Run r;
	onIce(r, 0);
	for (int f = 0; f < 60; ++f)
		r.step({});
	PT_CHECK(r.state.x == 21 && r.state.people.size() == 2 && !r.state.sliding && r.state.brokenSnowballs.empty());
	onIce(r, 1);
	std::vector<int> broken;
	for (int f = 0; f < 60; ++f) {
		r.step({});
		for (const sim::BrokenSnowball &b : r.state.brokenSnowballs) {
			if (b.elapsed == 0)
				broken.push_back(f);
		}
		if (!broken.empty() && broken.back() == f) {
			auto loaded = sim::load(sim::save(r.state));
			PT_CHECK(loaded && *loaded == r.state);
		}
		if (!broken.empty() && f == broken.front() + sim::kSnowballFrames - 1)
			PT_CHECK(!r.state.brokenSnowballs.empty() && r.state.brokenSnowballs.front().x == 22);
	}
	PT_CHECK(broken.size() == 2 && broken[1] - broken[0] == 6);
	PT_CHECK(r.state.x == 24 && r.state.people.empty() && r.state.brokenSnowballs.empty() && r.state.speed == 0);
}

// Side walls (field-movement.md, Side walls): 0x31 at (27, 20) lets no one out left or in from the left, and stops no
// other way.
void sideWalls() {
	Run r;
	r.state = {0, 27, 20, 0, Facing::Left, Motion::Stand, 0, 0, 1};
	r.hold(left);
	PT_CHECK(r.state.x == 27);
	r.state = {0, 26, 20, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.hold(right);
	PT_CHECK(r.state.x == 26);
	r.state = {0, 28, 20, 0, Facing::Left, Motion::Stand, 0, 0, 1};
	r.hold(left);
	PT_CHECK(r.state.x == 27);
	r.state = {0, 27, 20, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.hold(up);
	PT_CHECK(r.state.x == 27 && r.state.z == 19);
}

// A slope (field-movement.md, Slopes): walking up onto it slides back a tile in 32 frames, facing up; walking down it
// is carried, 4 frames a tile; the bike's top gear at level 3 climbs it, 4 frames a tile.
void slopes() {
	Run r;
	const auto ready = [&] {
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	r.state = {0, 16, 7, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(up) == 16 && r.hold(up) == 16 && r.state.z == 5);
	ready();
	PT_CHECK(r.hold(up) == 32 && r.state.z == 6 && r.state.facing == Facing::Up);
	r.state = {0, 16, 2, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	ready();
	PT_CHECK(r.hold(down) == 16 && r.hold(down) == 16 && r.state.z == 4);
	ready();
	PT_CHECK(r.hold({}) == 4 && r.state.z == 5);  // carried, the pad let go
	ready();
	PT_CHECK(r.hold({}) == 4 && r.state.z == 6 && r.state.motion == Motion::Stand);
	r.state = {0, 16, 10, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.scripts.bikeAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Bike);
	r.step({0, 0, true, true});  // the speeding gear
	std::vector<int> taken;
	ready();
	for (int k = 0; k < 7; ++k)
		taken.push_back(r.hold(up));
	PT_CHECK((taken == std::vector<int>{12, 8, 6, 4, 4, 4, 4}) && r.state.z == 3 && r.state.speed == sim::kBikeTopSpeed);
}

// The Bicycle's check and use (field-movement.md, The bicycle): someone with the player, then the flag that keeps the
// player on, then deep grass, a zone without the bike's bit or surfing refuse it; using it gets on with the bike's
// music, and again gets off.
void bicycle() {
	Run r;
	r.state = {0, 0, 14, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	const auto checked = [&](const FieldState &s) { return r.world.bikeCheck(s, r.scripts).value_or(sim::BikeCheck::Allowed); };
	PT_CHECK(r.world.bikeCheck(r.state, r.scripts) == sim::BikeCheck::Allowed);
	PT_CHECK(r.world.useBike(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Bike &&
			 r.scripts.music == script::kBikeMusic);
	PT_CHECK(r.world.useBike(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Walk && !r.scripts.music);
	auto grass = r.state;
	grass.x = 6, grass.z = 20;
	PT_CHECK(checked(grass) == sim::BikeCheck::NotHere);
	auto indoors = r.state;
	indoors.zone = 1, indoors.x = 2, indoors.z = 2;
	PT_CHECK(checked(indoors) == sim::BikeCheck::NotHere);
	auto surfing = r.state;
	surfing.ride = sim::Ride::Surf;
	PT_CHECK(checked(surfing) == sim::BikeCheck::NotHere);
	PT_CHECK(script::setFlag(r.scripts, sim::kKeepBikeFlag, true) && checked(grass) == sim::BikeCheck::CantGetOff);
	PT_CHECK(script::setFlag(r.scripts, sim::kCompanionFlag, true) && checked(r.state) == sim::BikeCheck::Companion);
	PT_CHECK(!r.world.useBike(r.state, r.scripts).has_value() && r.state.ride == sim::Ride::Walk);
	PT_CHECK(script::setFlag(r.scripts, sim::kCompanionFlag, false) && script::setFlag(r.scripts, sim::kKeepBikeFlag, false));
	auto moving = r.state;
	moving.motion = Motion::Walk;
	PT_CHECK(!r.world.useBike(moving, r.scripts).has_value());
}

// The faced tile starts a field move's script with no one on it: a waterfall 10006, a climb wall facing its way 10003,
// water 10004 only for a walker with badge 3 and a Surf user (field-movement.md, Facing a field move's tile).
void facingTiles() {
	Run r;
	const auto files = fieldMoveFiles();
	const sim::Party able{0x08, true};
	const auto started = [&](std::int32_t x, std::int32_t z, Facing facing, sim::Party party) -> std::uint16_t {
		script::ScriptState scripts;
		r.state.x = x, r.state.z = z, r.state.facing = facing;
		auto talked = r.world.talk(r.state, scripts, files, party);
		PT_CHECK(talked.has_value());
		const bool ran = talked && *talked;
		PT_CHECK(ran == (scripts.contexts.size() == 1) && !r.state.talking);
		return ran ? scripts.number : 0;
	};
	r.state = {0, 3, 24, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(started(3, 24, Facing::Down, able) == 10004);
	PT_CHECK(started(3, 24, Facing::Down, {0xF7, true}) == 0);
	PT_CHECK(started(3, 24, Facing::Down, {0x08, false}) == 0);
	PT_CHECK(started(3, 24, Facing::Up, able) == 0);  // land
	r.state.ride = sim::Ride::Surf;
	PT_CHECK(started(3, 25, Facing::Down, able) == 0);
	r.state.ride = sim::Ride::Walk;
	PT_CHECK(started(20, 11, Facing::Up, {}) == 10003);
	PT_CHECK(started(21, 10, Facing::Left, {}) == 0);  // 0x4B is climbed facing up or down
	PT_CHECK(started(21, 10, Facing::Right, {}) == 10003);
	PT_CHECK(started(22, 11, Facing::Up, {}) == 0);
	PT_CHECK(started(24, 11, Facing::Up, {}) == 10006);
	r.state.motion = Motion::Walk;
	PT_CHECK(started(24, 11, Facing::Up, {}) == 0);
}

// Furniture starts its script when faced: the PC and the TV only from below (field-movement.md, Facing furniture); a
// sign when faced from a side its facing word allows.
void facingFurniture() {
	Run r;
	const auto files = endingFiles();
	const auto started = [&](std::int32_t x, std::int32_t z, Facing facing) -> std::uint16_t {
		script::ScriptState scripts;
		r.state.x = x, r.state.z = z, r.state.facing = facing;
		auto talked = r.world.talk(r.state, scripts, files, {});
		PT_CHECK(talked.has_value());
		return talked && *talked ? scripts.number : 0;
	};
	r.state = {0, 18, 14, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(started(18, 14, Facing::Up) == 2018);
	PT_CHECK(started(17, 13, Facing::Right) == 0);
	PT_CHECK(started(20, 14, Facing::Up) == 2500);
	PT_CHECK(started(19, 13, Facing::Right) == 2500);
	PT_CHECK(started(22, 14, Facing::Up) == 10100);
	PT_CHECK(started(21, 13, Facing::Right) == 0);
	PT_CHECK(started(24, 14, Facing::Up) == 2030);
	// A sign of kind 1 is read without A, facing up only (talking.md, Signboards).
	const auto unasked = [&](Facing facing) {
		script::ScriptState scripts;
		r.state = {0, 24, 16, 0, facing, Motion::Stand, 0, 0, 1};
		auto read = r.world.readBoard(r.state, scripts, files);
		return read && *read && !scripts.contexts.empty();
	};
	PT_CHECK(unasked(Facing::Up) && !unasked(Facing::Left));
	// Signs: one read only facing up, one from any side (talking.md, Signs).
	PT_CHECK(started(26, 14, Facing::Up) == 5);
	PT_CHECK(started(25, 13, Facing::Right) == 0);
	PT_CHECK(started(26, 12, Facing::Down) == 0);
	PT_CHECK(started(28, 14, Facing::Up) == 8000);
	PT_CHECK(started(27, 13, Facing::Right) == 8000);
	PT_CHECK(started(28, 12, Facing::Down) == 8000);
	// A sign 395 moved reads on its new tile only (script-commands/300-399.md, Command 395).
	r.state.movedSigns = {{0, 26, 10}};
	PT_CHECK(started(26, 11, Facing::Up) == 5);
	PT_CHECK(started(26, 14, Facing::Up) == 0);
	r.state.movedSigns.clear();
	// Facing word 5: the two sides only.
	PT_CHECK(started(29, 13, Facing::Right) == 5);
	PT_CHECK(started(30, 14, Facing::Up) == 0);
	// A hidden item puts its item, count and flag in 0x8000-0x8002; with its flag set it is not read.
	script::ScriptState scripts;
	r.state.x = 28, r.state.z = 14, r.state.facing = Facing::Up;
	auto talked = r.world.talk(r.state, scripts, files, {});
	PT_CHECK(talked && *talked);
	PT_CHECK(script::variable(scripts, 0x8000) == 41 && script::variable(scripts, 0x8001) == 3);
	PT_CHECK(script::variable(scripts, 0x8002) == 730);
	script::ScriptState found;
	PT_CHECK(script::setFlag(found, 730, true).has_value());
	auto again = r.world.talk(r.state, found, files, {});
	PT_CHECK(again && !*again);

	// The table: every entry read; too short, or a non-zero word at +4, refused.
	std::vector<std::uint8_t> table(sim::kHiddenItemCount * sim::kHiddenItemSize);
	table[0] = 41, table[2] = 3, table[sim::kHiddenItemSize + 6] = 1;
	auto read = sim::parseHiddenItems(table);
	PT_CHECK(read && read->size() == sim::kHiddenItemCount && read->front() == (sim::HiddenItem{41, 3, 0}));
	PT_CHECK(read && (*read)[1].index == 1);
	PT_CHECK(!sim::parseHiddenItems(std::span(table).first(table.size() - 1)).has_value());
	table[4] = 1;
	PT_CHECK(!sim::parseHiddenItems(table).has_value());
}

// 193's ask puts the player two tiles ahead, past the waterfall, on the ground there (script-commands/100-199.md,
// Command 193).
void waterfall() {
	Run r;
	r.state = {0, 3, 27, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.state.ride = sim::Ride::Surf;
	r.scripts.waterfallAsked = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.waterfallAsked);
	PT_CHECK(r.state.x == 3 && r.state.z == 25 && r.state.ride == sim::Ride::Surf && r.state.motion == Motion::Stand);
}

// 191's climb: tiles at fixed frames, the second whatever it is, then on while a wall is ahead, then the tile past it;
// the mount ends with the last tile (tools/harness/field_climb.py).
void climbing() {
	Run r;
	const auto climb = [&](std::int32_t x, std::int32_t z) {
		r.state = {0, x, z, 0, Facing::Up, Motion::Stand, 0, 0, 1};
		r.scripts.mount = script::Mount{0, 387, 125, script::MountKind::Climb};
		r.scripts.climbAsked = true;
		std::vector<std::pair<int, std::int32_t>> tiles;
		// Drawn, the climb goes up a little each frame, never back and never by more than a quarter tile.
		std::int32_t drawn = sim::position(r.state)[2];
		bool steady = true;
		for (int frame = 0; frame < 100 && r.scripts.mount; ++frame) {
			const auto before = r.state.z;
			PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.climbAsked);
			if (frame == 20)
				PT_CHECK(sim::load(sim::save(r.state)) == r.state);
			if (r.state.climb)
				r.step({0, -1, false});  // held up: the climb leaves the player to it
			if (r.state.z != before)
				tiles.emplace_back(frame, r.state.z);
			const std::int32_t now = sim::position(r.state)[2];
			steady = steady && now <= drawn && drawn - now <= fx(4);
			drawn = now;
		}
		PT_CHECK(steady && !r.state.climb && r.state.x == x && r.state.motion == Motion::Stand);
		return tiles;
	};
	// One wall tile at (20, 10): the open tile past it is the second, unchecked, and the climb ends one beyond.
	PT_CHECK((climb(20, 11) == std::vector<std::pair<int, std::int32_t>>{{16, 10}, {26, 9}, {42, 8}}));
	PT_CHECK((climb(30, 11) == std::vector<std::pair<int, std::int32_t>>{{16, 10}, {26, 9}, {34, 8}, {50, 7}}));
}

// The zone's weather comes from its header on entering it; 195's and 196's ask clears it.
void weather() {
	Run r;
	r.state = {1, 3, 7, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value() && r.state.weather == 14);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	r.step({});
	PT_CHECK(r.state.weather == 14);
	r.scripts.clearWeather = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.clearWeather && r.state.weather == 0);
	r.state.zone = 0;
	PT_CHECK(r.world.enter(r.state).has_value() && r.state.weather == 0);

	// Defog's flag holds zone 1's fog off, by a warp too, zone 1 being a cave; a walk out keeps the flag, a warp out
	// clears it (tools/harness/weather_zones.py).
	PT_CHECK(script::setFlag(r.scripts, sim::kDefogFlag, true).has_value());
	const auto arrive = [&](std::uint16_t zone, sim::Arrival how) {
		r.state.zone = zone;
		r.state.arrived = how;
		PT_CHECK(sim::load(sim::save(r.state)) == r.state);
		PT_CHECK(r.world.enter(r.state, r.scripts).has_value() && r.world.place(r.state, r.scripts).has_value());
		return std::pair{r.state.weather, *script::flag(r.scripts, sim::kDefogFlag)};
	};
	r.scripts.drawnWeather = 26;
	PT_CHECK((arrive(1, sim::Arrival::Warped) == std::pair{std::uint16_t{0}, true}) && !r.scripts.drawnWeather);
	PT_CHECK((arrive(0, sim::Arrival::Walked) == std::pair{std::uint16_t{0}, true}));
	PT_CHECK((arrive(1, sim::Arrival::Walked) == std::pair{std::uint16_t{0}, true}));
	PT_CHECK((arrive(0, sim::Arrival::Warped) == std::pair{std::uint16_t{0}, false}));
	PT_CHECK((arrive(1, sim::Arrival::Warped) == std::pair{std::uint16_t{14}, false}));
}
