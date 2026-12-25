// People who move by themselves (field-movement.md, People who move by themselves): what each kind of code draws and
// does, frame by frame, against the rules tools/harness/field_own_movement.py checks in the game. On zone 4's
// flat ground.

#include "field_fixture.h"
#include "sim/field_parts.h"

namespace {

using sim::Lcg;
using sim::OwnPhase;

constexpr std::array<int, 4> kWaits{16, 32, 48, 64};
constexpr int kFramesAnUpdate = 2;
constexpr std::uint32_t kSeed = 0x1234567;

sim::Person mover(std::uint16_t code, std::int32_t x, std::int32_t z, std::int16_t rangeX, std::int16_t rangeZ) {
	sim::Person p;
	p.id = p.index = 1;
	p.movement = code;
	p.x = p.own.homeX = x;
	p.z = p.own.homeZ = z;
	p.own.rangeX = rangeX;
	p.own.rangeZ = rangeZ;
	return p;
}

struct Crowd {
	Run r;
	Lcg rng{kSeed};
	explicit Crowd(std::vector<sim::Person> people) {
		r.state = {4, 2, 2, 0, Facing::Up, Motion::Stand, 0, 0, 1};
		r.state.people = std::move(people);
	}
	// A frame, over a save and a load: nothing the movement needs is outside the state.
	void step() {
		++r.state.frames;
		auto kept = sim::load(sim::save(r.state));
		PT_CHECK(kept && *kept == r.state);
		PT_CHECK(sim::moveOwn(r.state, r.world, r.scripts, rng).has_value());
	}
	sim::Person &who(std::size_t n = 0) { return r.state.people.at(n); }
};

// At 0 updates left a person who looks round draws the next wait, then the way. Two on one frame draw in order.
void looksRound() {
	Crowd c({mover(0x02, 8, 8, 0, 0), mover(0x2D, 10, 8, 0, 0)});
	c.who(1).index = c.who(1).id = 2;
	const std::array<std::vector<Facing>, 2> ways{std::vector{Facing::Up, Facing::Down, Facing::Left, Facing::Right},
												  std::vector{Facing::Up, Facing::Down}};
	Lcg want{kSeed};
	std::array<int, 2> toGo{};
	for (int &n : toGo) {
		n = kWaits[want.next() % 4];
	}
	std::array facing{c.who(0).facing, c.who(1).facing};
	int turns = 0;
	for (int frame = 2; frame < 2000; ++frame) {
		if (frame % kFramesAnUpdate == 0) {
			for (std::size_t n = 0; n < 2; ++n) {
				if (--toGo[n] == 0) {
					toGo[n] = kWaits[want.next() % 4];
					facing[n] = ways[n][want.next() % ways[n].size()];
					++turns;
				}
			}
		}
		c.step();
		PT_CHECK(c.rng == want && c.who(0).facing == facing[0] && c.who(1).facing == facing[1]);
	}
	PT_CHECK(turns > 20 && c.who().x == 8 && c.who().z == 8);
}

// A wanderer draws a way `wait` - 1 updates after the wait (`wait` after the first), and the next wait 9 updates after a
// step or 2 after a turn.
void wanders() {
	Crowd c({mover(0x03, 10, 10, 1, 1)});
	const std::array ways{Facing::Up, Facing::Down, Facing::Left, Facing::Right};
	Lcg want{kSeed};
	std::int32_t x = 10, z = 10;
	int due = 1, steps = 0, stays = 0, walkedAt = 0;
	bool waits = true, first = true;
	for (int frame = 2; frame < 6000; ++frame) {
		if (frame % kFramesAnUpdate == 0 && --due == 0) {
			if (waits) {
				PT_CHECK(c.who().x == x && c.who().z == z && c.who().motion == Motion::Stand);
				due = kWaits[want.next() % 4] - (std::exchange(first, false) ? 0 : 1);
			} else {
				const Facing way = ways[want.next() % 4];
				const auto [dx, dz] = sim::field_parts::ahead(way);
				const bool goes = std::abs(x + dx - 10) <= 1 && std::abs(z + dz - 10) <= 1;
				due = goes ? 9 : 2;
				++(goes ? steps : stays);
				if (goes) {
					x += dx, z += dz;
					walkedAt = frame;
				}
			}
			waits = !waits;
		}
		c.step();
		PT_CHECK(c.rng == want);
		PT_CHECK((c.who().motion == Motion::Walk) == (walkedAt > 0 && frame - walkedAt < 15));
	}
	PT_CHECK(steps > 10 && stays > 5);
	// The player on the only tile left and right of a wanderer: they turn and stay.
	Crowd shut({mover(0x05, 10, 10, 1, 0)});
	shut.r.state.x = 11, shut.r.state.z = 10;
	for (int frame = 0; frame < 3000; ++frame) {
		shut.step();
		PT_CHECK(shut.who().x <= 10);
	}
}

// Every tile a patroller comes to in `frames` frames.
std::vector<std::array<std::int32_t, 2>> tilesOf(Crowd &c, int frames) {
	std::vector<std::array<std::int32_t, 2>> out{{c.who().x, c.who().z}};
	for (int k = 0; k < frames; ++k) {
		c.step();
		if (const std::array now{c.who().x, c.who().z}; now != out.back()) {
			out.push_back(now);
		}
	}
	return out;
}

void patrols() {
	using Tiles = std::vector<std::array<std::int32_t, 2>>;
	constexpr int kTileFrames = 16;
	// 0x14 goes the way it was placed, to the range's end and back home, with no pause and no draw.
	Crowd there({mover(0x14, 9, 10, 3, 0)});
	there.who().facing = Facing::Right;
	PT_CHECK(tilesOf(there, 8 * kTileFrames) ==
			 (Tiles{{9, 10}, {10, 10}, {11, 10}, {12, 10}, {11, 10}, {10, 10}, {9, 10}, {10, 10}, {11, 10}}));
	PT_CHECK(there.rng == Lcg{kSeed});
	// 0x29: up to the range's end, right, down to home's row, left to home.
	Crowd round({mover(0x29, 9, 9, 2, 1)});
	PT_CHECK(tilesOf(round, 7 * kTileFrames) ==
			 (Tiles{{9, 9}, {9, 8}, {10, 8}, {11, 8}, {11, 9}, {10, 9}, {9, 9}, {9, 8}}));
	// 0x1C: right, down and back to home's row, then left to home.
	Crowd cross({mover(0x1C, 10, 9, 1, 2)});
	PT_CHECK(tilesOf(cross, 7 * kTileFrames) ==
			 (Tiles{{10, 9}, {11, 9}, {11, 10}, {11, 11}, {11, 10}, {11, 9}, {10, 9}, {11, 9}}));
	// With the player in the way they walk on the spot, test again every 18 frames, and go on.
	Crowd stopped({mover(0x14, 9, 10, 3, 0)});
	stopped.who().facing = Facing::Right;
	stopped.r.state.x = 11, stopped.r.state.z = 10;
	PT_CHECK(tilesOf(stopped, 100) == (Tiles{{9, 10}, {10, 10}}) && stopped.who().motion == Motion::Bump);
	stopped.r.state.x = 2;
	PT_CHECK(tilesOf(stopped, 18 + kTileFrames).back() == (std::array<std::int32_t, 2>{11, 10}));
	// No room either way: they stand.
	Crowd none({mover(0x29, 9, 9, 0, 0)});
	PT_CHECK(tilesOf(none, 100).size() == 1 && none.who().motion == Motion::Stand);
	// Nor do the codes whose walk is not known (O266).
	for (const std::uint16_t code : std::to_array<std::uint16_t>({0x16, 0x17, 0x19, 0x1A, 0x1B, 0x1E, 0x1F, 0x22, 0x23})) {
		Crowd unknown({mover(code, 9, 9, 2, 1)});
		PT_CHECK(tilesOf(unknown, 100).size() == 1);
	}
}

void spins() {
	Crowd c({mover(0x12, 9, 9, 0, 0)});
	c.who().facing = Facing::Up;
	std::vector<Facing> seen{Facing::Up};
	for (int frame = 0; frame < 5 * 46; ++frame) {
		c.step();
		if (c.who().facing != seen.back()) {
			seen.push_back(c.who().facing);
		}
	}
	PT_CHECK(seen == (std::vector{Facing::Up, Facing::Left, Facing::Down, Facing::Right, Facing::Up, Facing::Left}));
	PT_CHECK(c.rng == Lcg{kSeed});
}

// 96 stops everyone where they are, the one talked to only after their step; 98 stops one person.
void held() {
	Crowd c({mover(0x14, 9, 10, 3, 0), mover(0x14, 9, 11, 3, 0), mover(0x02, 5, 5, 0, 0)});
	c.who(1).index = c.who(1).id = 2;
	c.who(2).index = c.who(2).id = 3;
	c.who(0).facing = c.who(1).facing = Facing::Right;
	for (int k = 0; k < 8; ++k) {
		c.step();
	}
	PT_CHECK(c.who().motion == Motion::Walk && !sim::talkerSteps(c.r.state));
	c.r.scripts.held = true;
	c.r.state.talking = 1;
	PT_CHECK(sim::talkerSteps(c.r.state));
	const sim::Person other = c.who(1), third = c.who(2);
	const Lcg before = c.rng;
	for (int k = 0; k < 200; ++k) {
		c.step();
		PT_CHECK(c.who(1) == other && c.who(2) == third && c.rng == before);
	}
	PT_CHECK(!sim::talkerSteps(c.r.state) && c.who().x == 10 && c.who().motion == Motion::Stand);
	c.r.scripts.held = false;
	c.r.state.talking.reset();
	c.who(1).paused = true;
	for (int k = 0; k < 20; ++k) {
		c.step();
	}
	PT_CHECK(c.who(1).x == other.x && c.who(1).frame == other.frame && c.who().x == 11);
}

// A person in a step keeps others off the tile they leave and the one they walk to, and sees from the second.
void bothTiles() {
	Crowd c({mover(0x14, 9, 10, 3, 0)});
	c.who().facing = Facing::Right;
	for (int k = 0; k < 8; ++k) {
		c.step();
	}
	PT_CHECK(c.who().motion == Motion::Walk && c.who().x == 9);
	sim::FieldState &state = c.r.state;
	for (const std::int32_t x : {9, 10, 11}) {
		auto stops = c.r.world.stops(state, x, 10, Facing::Up, 0, true);
		PT_CHECK(stops && *stops == (x != 11));
		Run walker;
		walker.state = state;
		walker.state.x = x, walker.state.z = 11, walker.state.facing = Facing::Up;
		walker.step(up);
		PT_CHECK((walker.state.motion == Motion::Walk) == (x == 11));
	}
	c.who().sight = 1, c.who().range = 1, c.who().script = 3000;  // a trainer's script
	state.x = 11, state.z = 10;
	const auto one = [](std::uint16_t) -> Result<bool> { return false; };
	auto seen = c.r.world.sight(state, c.r.scripts, false, one);
	PT_CHECK(seen && *seen);
	c.who().motion = Motion::Stand;
	c.who().length = 0;
	seen = c.r.world.sight(state, c.r.scripts, false, one);
	PT_CHECK(seen && !*seen);
}

// A script's movement list and a new code take a person in a step from the tile they walk to.
void takenOver() {
	const auto midStep = [] {
		Crowd c({mover(0x14, 9, 10, 3, 0)});
		c.who().facing = Facing::Right;
		for (int k = 0; k < 8; ++k) {
			c.step();
		}
		return c;
	};
	Crowd listed = midStep();
	listed.r.scripts.moves.push_back({.object = 1, .steps = {}});
	listed.r.world.follow(listed.r.state, listed.r.scripts);
	PT_CHECK(listed.who().x == 10 && listed.who().motion == Motion::Stand && listed.r.state.scripted.size() == 1);
	Crowd coded = midStep();
	coded.r.scripts.movementSets.push_back({.id = 1, .code = 0x02});
	coded.r.world.follow(coded.r.state, coded.r.scripts);
	PT_CHECK(coded.who().x == 10 && coded.who().movement == 0x02 && coded.who().own.phase == OwnPhase::New);
}

// A trainer who looks round turns to a player who runs inside the square of their range, and their wait stops.
void turnsToRunner() {
	Crowd c({mover(0x0B, 10, 10, 0, 0)});
	c.who().sight = 1;
	c.who().range = 4;
	c.r.state.x = 13, c.r.state.z = 8;
	c.r.state.facing = Facing::Down;
	c.step();
	const std::uint16_t toGo = c.who().own.left;
	const Lcg before = c.rng;
	c.r.state.motion = Motion::Run;
	for (int k = 0; k < 300; ++k) {
		c.step();
	}
	PT_CHECK(c.who().facing == Facing::Right && c.who().own.left == toGo && c.rng == before);
	c.r.state.x = 10;
	c.step(), c.step();
	PT_CHECK(c.who().facing == Facing::Up);
	// Out of the square, walking, or beside someone with no sight, the wait goes on.
	c.r.state.motion = Motion::Walk;
	c.step(), c.step();
	PT_CHECK(c.who().own.left == toGo - 1);
	c.r.state.motion = Motion::Run;
	c.r.state.x = 15;
	c.step(), c.step();
	PT_CHECK(c.who().own.left == toGo - 2);
	c.r.state.x = 13;
	c.who().sight = 0;
	c.step(), c.step();
	PT_CHECK(c.who().own.left == toGo - 3);
}

// What a trainer who patrols looks at, from the frame they are first seen that way, the first being 1.
std::vector<std::pair<int, Facing>> looksOf(Crowd &c, int frames) {
	std::vector<std::pair<int, Facing>> out;
	for (int frame = 1; frame <= frames; ++frame) {
		c.step();
		if (out.empty() || c.who().facing != out.back().second) {
			out.emplace_back(frame, c.who().facing);
		}
	}
	return out;
}

// Trainers who patrol and look round on their way (tools/harness/field_lookouts.py).
void lookouts() {
	using Looks = std::vector<std::pair<int, Facing>>;
	constexpr Facing U = Facing::Up, D = Facing::Down, L = Facing::Left, R = Facing::Right;
	const auto trainer = [](std::uint16_t sight, std::uint16_t stopAfter) {
		sim::Person p = mover(0x14, 9, 10, 3, 0);
		p.facing = Facing::Right;
		p.sight = sight;
		p.own.stopAfter = stopAfter;
		return p;
	};
	// Kind 4 after every two steps, four looks to the sides, 62 frames in all; the next stop starts with the other side.
	Crowd sides({trainer(4, 2)});
	PT_CHECK(looksOf(sides, 2 * (32 + 62)) == (Looks{{1, R}, {33, U}, {49, D}, {65, U}, {81, D}, {95, R}, {111, L},
													 {127, D}, {143, U}, {159, D}, {175, U}}));
	// Kinds 5 and 6 turn once round, after each step with 0.
	Crowd round({trainer(5, 0)});
	PT_CHECK(looksOf(round, 95) == (Looks{{1, R}, {17, U}, {33, L}, {49, D}, {65, R}, {95, U}}));
	PT_CHECK(round.who().x == 11 && round.who().own.look == 1);
	Crowd back({trainer(6, 0)});
	PT_CHECK(looksOf(back, 80) == (Looks{{1, R}, {17, D}, {33, L}, {49, U}, {65, R}}));
	// Kind 7 turns a quarter with each step and walks on its way.
	Crowd turning({trainer(7, 0)});
	PT_CHECK(looksOf(turning, 5 * 16) == (Looks{{1, U}, {17, L}, {33, D}, {49, R}, {65, U}}));
	// Five steps: to the range's end, 3 tiles from 9, and two back.
	PT_CHECK(turning.who().x == 10);
	PT_CHECK(turning.rng == Lcg{kSeed} && sides.rng == Lcg{kSeed});
}

// Code 0x32 walks onto each tile the other person of its trainer leaves, at the same time.
void followsPartner() {
	Crowd c({mover(0x32, 9, 11, 0, 0), mover(0x29, 9, 10, 2, 1)});
	c.who(1).index = c.who(1).id = 2;
	c.who(0).script = sim::kFirstTrainerScript + 5;
	c.who(1).script = sim::kSecondTrainerScripts + 5;
	std::array<std::int32_t, 2> behind{9, 10};
	for (int frame = 0; frame < 300; ++frame) {
		const std::array before{c.who(1).x, c.who(1).z};
		c.step();
		if (const std::array now{c.who(1).x, c.who(1).z}; now != before) {
			behind = before;
			PT_CHECK((std::array{c.who(0).x, c.who(0).z}) == behind);
		}
		PT_CHECK(c.who(0).frame == c.who(1).frame);
	}
	c.who(1).script = 0;
	const std::int32_t x = c.who(0).x;
	c.step();
	PT_CHECK(c.rng == Lcg{kSeed} && c.who(0).x == x);
}

// A code with no known movement stands as placed; a damaged phase does not load.
// Placed on a block the game does not hold: one draw for the looker, then nothing until the player is near. Once awake
// they go on when the block goes, but take no step there.
void farOff() {
	Crowd c({mover(0x02, 8, 8, 0, 0), mover(0x03, 10, 10, 2, 2)});
	c.who(1).index = c.who(1).id = 2;
	constexpr std::int32_t kFar = 48, kNear = 47;  // a block's middle
	c.r.state.x = kFar;
	const auto run = [&](int frames) {
		int steps = 0;
		for (int k = 0; k < frames; ++k) {
			c.step();
			steps += c.who(1).motion == Motion::Walk;
		}
		return steps;
	};
	Lcg first{kSeed};
	first.next();
	PT_CHECK(run(500) == 0 && c.rng == first && c.who(0).own.far && c.who(1).own.far);
	c.r.state.x = kNear;
	PT_CHECK(run(2000) > 0 && c.rng != first && !c.who(0).own.far && !c.who(1).own.far);
	while (c.who(1).motion == Motion::Walk) {
		c.step();
	}
	c.r.state.x = kFar;
	const Lcg awake = c.rng;
	const sim::Person at = c.who(1);
	PT_CHECK(run(2000) == 0 && c.rng != awake && c.who(1).x == at.x && c.who(1).z == at.z && !c.who(1).own.far);
	// The player leaves in the middle of a step: it stops where it is, and ends when the player is back.
	c.r.state.x = kNear;
	while (c.who(1).motion != Motion::Walk) {
		c.step();
	}
	c.r.state.x = kFar;
	const std::uint16_t reached = c.who(1).frame;
	PT_CHECK(run(200) == 200 && c.who(1).frame == reached && c.who(1).own.far && !c.who(0).own.far);
	c.r.state.x = kNear;
	run(20);
	PT_CHECK(c.who(1).motion == Motion::Stand && !c.who(1).own.far);
}

void others() {
	Crowd c({mover(0x2F, 9, 9, 3, 3), mover(0x31, 5, 5, 3, 3)});
	const sim::Person a = c.who(0), b = c.who(1);
	for (int k = 0; k < 300; ++k) {
		c.step();
	}
	PT_CHECK(c.who(0) == a && c.who(1) == b && c.rng == Lcg{kSeed});
	c.who().own.leg = sim::kLastLeg + 1;
	PT_CHECK(!sim::load(sim::save(c.r.state)));
	c.who().own.leg = 0;
	c.who().own.phase = static_cast<OwnPhase>(9);
	PT_CHECK(!sim::load(sim::save(c.r.state)));
}

}  // namespace

int main() {
	looksRound();
	wanders();
	patrols();
	spins();
	held();
	bothTiles();
	takenOver();
	turnsToRunner();
	lookouts();
	followsPartner();
	farOff();
	others();
	return test::finish("field_own_movement_test");
}
