// People who move by themselves (docs/re/field-movement.md, People who move by themselves): one handler per kind of
// movement code. Evidence: tools/harness/field_own_movement.py, field_rounds.py and
// field_runner_turns.py.
#include "sim/field_own_movement.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <span>

#include "sim/field.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

namespace {

constexpr std::array<std::uint16_t, 4> kWaits{16, 32, 48, 64};  // updates, drawn evenly
constexpr std::uint16_t kStepFrames = 16;
constexpr std::uint16_t kRestAfterStep = 9, kRestInPlace = 2;  // updates from a wanderer's way to the next wait
constexpr std::uint16_t kSpinEvery = 23, kSpotEvery = 9;       // updates of a spin's quarter, and of a walk on the spot
constexpr std::uint8_t kSpinWays = 4;
constexpr std::uint16_t kFollowPartner = 0x32;
constexpr std::uint16_t kLookFor = 8, kLastLookFor = 7;  // updates of a trainer's look in a stop, and of the last

struct Mover {
	FieldState &state;
	FieldWorld &world;
	Lcg &rng;
};

struct Kind;
using Update = Result<void> (*)(const Mover &, Person &, const Kind &);

// A movement code's handler and its ways, in the game's order.
struct Kind {
	std::uint16_t code = 0;
	Update update = nullptr;
	std::size_t count = 0;
	std::array<Facing, 4> ways{};
	bool drawsPlaced = false;   // the first wait is drawn as the person is placed, before anyone's update
	bool turnsToRunner = false;  // looks at a player who runs near (a trainer of sight kind 1 or 2)
};

std::span<const Facing> waysOf(const Kind &k) { return std::span(k.ways).first(k.count); }

std::uint16_t drawWait(Lcg &rng) { return kWaits[rng.next() % kWaits.size()]; }

Facing drawWay(const Kind &k, Lcg &rng) { return k.ways[rng.next() % k.count]; }

// Counts an update; false on the one that ends the count.
bool waits(OwnMovement &own) {
	own.left = static_cast<std::uint16_t>(own.left > 0 ? own.left - 1 : 0);
	return own.left > 0;
}

Facing opposite(Facing way) { return static_cast<Facing>(static_cast<std::uint8_t>(way) ^ 1); }

bool inRange(const Person &p, std::int32_t x, std::int32_t z) {
	const auto within = [](std::int32_t at, std::int32_t home, std::int16_t range) {
		return range < 0 || std::abs(at - home) <= range;
	};
	return within(x, p.own.homeX, p.own.rangeX) && within(z, p.own.homeZ, p.own.rangeZ);
}

// Whether the game holds the map block of tile (x, z): the two nearest the player each way.
bool heldBlock(const FieldState &state, std::int32_t x, std::int32_t z) {
	const auto near = [](std::int32_t player, std::int32_t at) {
		const std::int32_t second = (player + kBlockTiles / 2) / kBlockTiles, block = at / kBlockTiles;
		return block == second || block == second - 1;
	};
	const auto player = playerTile(state);
	return near(player[0], x) && near(player[1], z);
}

// Whether anything but the range stops a step the way `p` faces: the map, another person or the player.
Result<bool> blocked(const Mover &m, const Person &p) {
	const auto [dx, dz] = ahead(p.facing);
	const std::int32_t x = p.x + dx, z = p.z + dz;
	const auto player = playerTile(m.state);
	if ((m.state.x == x && m.state.z == z) || (player[0] == x && player[1] == z)) {
		return true;
	}
	if (!heldBlock(m.state, x, z)) {
		return true;
	}
	return m.world.stops(m.state, x, z, p.facing, p.y, true);
}

void startStep(Person &p) {
	p.own.turned = false;
	p.motion = Motion::Walk;
	p.frame = 0;
	p.length = kStepFrames;
}

Result<void> lookRound(const Mover &m, Person &p, const Kind &k) {
	if (!waits(p.own)) {
		p.own.left = drawWait(m.rng);
		p.facing = drawWay(k, m.rng);
	}
	return {};
}

Result<void> wander(const Mover &m, Person &p, const Kind &k) {
	OwnMovement &own = p.own;
	if (own.phase == OwnPhase::New) {
		own.phase = OwnPhase::Rest;
		own.left = 0;
	}
	if (waits(own)) {
		return {};
	}
	if (own.phase != OwnPhase::Wait) {
		own.phase = OwnPhase::Wait;
		own.left = static_cast<std::uint16_t>(drawWait(m.rng) - 1);
		return {};
	}
	p.facing = drawWay(k, m.rng);
	own.phase = OwnPhase::Rest;
	own.left = kRestInPlace;
	const auto [dx, dz] = ahead(p.facing);
	if (!inRange(p, p.x + dx, p.z + dz)) {
		return {};
	}
	auto stopped = blocked(m, p);
	if (!stopped) {
		return std::unexpected(stopped.error());
	}
	if (!*stopped) {
		own.left = kRestAfterStep;
		startStep(p);
	}
	return {};
}

Result<void> spin(const Mover &, Person &p, const Kind &k) {
	OwnMovement &own = p.own;
	if (own.phase == OwnPhase::New) {
		const auto at = std::ranges::find(k.ways, p.facing);
		own.phase = OwnPhase::Wait;
		own.leg = static_cast<std::uint8_t>(at - k.ways.begin());
		own.left = kSpinEvery;
	}
	if (!waits(own)) {
		own.left = kSpinEvery;
		own.leg = static_cast<std::uint8_t>((own.leg + 1) % kSpinWays);
		p.facing = k.ways.at(own.leg);
	}
	return {};
}

// Whether a patrol's leg ends here: the next tile is out of the range, or the person has come back to home's column (a
// leg left or right) or row.
bool legEnds(const Person &p, Facing way) {
	const auto [dx, dz] = ahead(way);
	if (!inRange(p, p.x + dx, p.z + dz)) {
		return true;
	}
	const bool walked = p.own.phase == OwnPhase::Walk;
	return walked && (dx != 0 ? p.x == p.own.homeX : p.z == p.own.homeZ);
}

// The quarter turns of trainers who look round, one way and the other.
constexpr std::array kTurns{Facing::Up, Facing::Left, Facing::Down, Facing::Right};
constexpr std::size_t kQuarter = 1, kQuarterBack = kTurns.size() - 1;

Facing turned(Facing from, std::size_t quarters) {
	const auto at = static_cast<std::size_t>(std::ranges::find(kTurns, from) - kTurns.begin());
	return kTurns.at((at + quarters) % kTurns.size());
}

// Kind 4: the sides of the way they walk, in turn; which comes first changes with each stop.
void lookToSides(Person &p, Facing walked) {
	const bool upright = walked == Facing::Up || walked == Facing::Down;
	const Facing first = upright ? Facing::Left : Facing::Up, second = upright ? Facing::Right : Facing::Down;
	p.facing = (p.own.look % 2 == 1) != p.own.otherSide ? first : second;
	if (p.own.look == kLooks) {
		p.own.otherSide = !p.own.otherSide;
	}
}
void lookOnce(Person &p, Facing) { p.facing = turned(p.facing, kQuarter); }
void lookOnceBack(Person &p, Facing) { p.facing = turned(p.facing, kQuarterBack); }

// How a trainer who patrols looks as they go, by sight kind: each look of a stop, or a turn with every step.
struct Lookout {
	std::uint16_t sight = 0;
	void (*look)(Person &, Facing walked) = nullptr;
	std::size_t turnsAStep = 0;  // quarters
};
constexpr std::array kLookouts{Lookout{4, lookToSides}, Lookout{5, lookOnce}, Lookout{6, lookOnceBack},
							   Lookout{7, nullptr, kQuarter}, Lookout{8, nullptr, kQuarterBack}};

const Lookout *lookoutOf(const Person &p) {
	const auto at = std::ranges::find(kLookouts, p.sight, &Lookout::sight);
	return at == kLookouts.end() ? nullptr : &*at;
}

// After a step, whether the person is stopped to look round.
bool looksOut(Person &p, const Lookout *lookout, Facing walked) {
	OwnMovement &own = p.own;
	if (lookout == nullptr || lookout->look == nullptr) {
		return false;
	}
	if (own.look == 0) {
		if (own.phase != OwnPhase::Walk || ++own.steps < own.stopAfter) {
			return false;
		}
	} else if (waits(own)) {
		return true;
	} else if (own.look == kLooks) {
		own.look = 0;
		own.steps = 0;
		return false;
	}
	++own.look;
	own.left = own.look == kLooks ? kLastLookFor : kLookFor;
	lookout->look(p, walked);
	return true;
}

Result<void> patrol(const Mover &m, Person &p, std::span<const Facing> ways) {
	OwnMovement &own = p.own;
	const Lookout *lookout = lookoutOf(p);
	if (own.phase == OwnPhase::OnTheSpot && waits(own)) {
		return {};
	}
	if (p.motion == Motion::Walk) {
		return {};
	}
	if (looksOut(p, lookout, ways[own.leg % ways.size()])) {
		return {};
	}
	// At most every way once: a range of 0 both ways leaves none to walk.
	std::size_t tried = 0;
	while (tried < ways.size() && legEnds(p, ways[own.leg % ways.size()])) {
		own.leg = static_cast<std::uint8_t>((own.leg + 1) % ways.size());
		own.phase = OwnPhase::Rest;
		++tried;
	}
	if (tried == ways.size()) {
		return {};
	}
	const Facing way = ways[own.leg % ways.size()];
	const Facing faced = p.facing;
	p.facing = way;
	auto stopped = blocked(m, p);
	if (!stopped) {
		return std::unexpected(stopped.error());
	}
	if (*stopped) {
		own.phase = OwnPhase::OnTheSpot;
		own.left = kSpotEvery;
		p.motion = Motion::Bump;
		p.frame = 0;
		p.length = kSpotEvery * kUpdateFrames;
		return {};
	}
	own.phase = OwnPhase::Walk;
	startStep(p);
	if (lookout != nullptr && lookout->turnsAStep > 0) {
		own.turned = true;
		own.way = way;
		p.facing = turned(faced, lookout->turnsAStep);
	}
	return {};
}

Result<void> goRound(const Mover &m, Person &p, const Kind &k) { return patrol(m, p, waysOf(k)); }

// Ahead as placed until the range ends, and back home. `leg` holds twice the first way, plus 1 on the way back.
Result<void> thereAndBack(const Mover &m, Person &p, const Kind &) {
	constexpr std::uint8_t kLegs = 2;
	if (p.own.phase == OwnPhase::New) {
		p.own.phase = OwnPhase::Rest;
		p.own.leg = static_cast<std::uint8_t>(static_cast<std::uint8_t>(p.facing) * kLegs);
	}
	const auto first = static_cast<Facing>(p.own.leg / kLegs);
	const std::array ways{first, opposite(first)};
	const auto kept = static_cast<std::uint8_t>(p.own.leg / kLegs * kLegs);
	p.own.leg = static_cast<std::uint8_t>(p.own.leg % kLegs);
	auto went = patrol(m, p, ways);
	p.own.leg = static_cast<std::uint8_t>(kept + p.own.leg);
	return went;
}

// The trainer a person's script names, 0 for none.
std::uint16_t trainerOf(const Person &p) {
	if (p.script >= kSecondTrainerScripts) {
		return static_cast<std::uint16_t>(p.script - (kSecondTrainerScripts - 1));
	}
	return p.script >= kFirstTrainerScript ? static_cast<std::uint16_t>(p.script - (kFirstTrainerScript - 1)) : 0;
}

// Walks behind the other person of the same trainer: as that one starts a step, onto the tile it leaves.
Result<void> followPartner(const Mover &m, Person &p, const Kind &) {
	const std::uint16_t trainer = trainerOf(p);
	const auto partner = std::ranges::find_if(m.state.people, [&](const Person &o) {
		return trainer != 0 && o.index != p.index && !o.hidden && trainerOf(o) == trainer;
	});
	if (partner == m.state.people.end() || p.motion == Motion::Walk || partner->motion != Motion::Walk) {
		return {};
	}
	for (const Facing way : {Facing::Up, Facing::Down, Facing::Left, Facing::Right}) {
		if (const auto [dx, dz] = ahead(way); p.x + dx == partner->x && p.z + dz == partner->z) {
			p.own.phase = OwnPhase::Walk;
			p.facing = way;
			startStep(p);
		}
	}
	return {};
}

constexpr Facing U = Facing::Up, D = Facing::Down, L = Facing::Left, R = Facing::Right;

constexpr Kind look(std::uint16_t code, std::size_t count, std::array<Facing, 4> ways) {
	return {code, lookRound, count, ways, true, true};
}
constexpr Kind round(std::uint16_t code, std::array<Facing, 4> ways) { return {code, goRound, 4, ways}; }

// The codes that move; no event uses the others.
constexpr std::array kKinds{
	look(0x02, 4, {U, D, L, R}),
	Kind{0x03, wander, 4, {U, D, L, R}},
	Kind{0x04, wander, 2, {U, D}},
	Kind{0x05, wander, 2, {L, R}},
	look(0x06, 2, {U, L}),
	look(0x07, 2, {U, R}),
	look(0x08, 2, {D, L}),
	look(0x09, 2, {D, R}),
	look(0x0A, 3, {U, D, L}),
	look(0x0B, 3, {U, D, R}),
	look(0x0C, 3, {U, L, R}),
	look(0x0D, 3, {D, L, R}),
	Kind{0x12, spin, kSpinWays, {U, L, D, R}, false, true},
	Kind{0x13, spin, kSpinWays, {U, R, D, L}, false, true},
	Kind{0x14, thereAndBack},
	round(0x15, {U, R, L, D}),
	round(0x16, {R, L, D, U}),
	round(0x17, {D, U, R, L}),
	round(0x18, {L, D, U, R}),
	round(0x19, {L, R, D, U}),
	round(0x1A, {L, R, D, U}),
	round(0x1B, {D, U, L, R}),
	round(0x1C, {R, D, U, L}),
	round(0x1D, {L, U, D, R}),
	round(0x1E, {U, D, R, L}),
	round(0x1F, {R, L, U, D}),
	round(0x20, {D, R, L, U}),
	round(0x21, {R, U, D, L}),
	round(0x22, {U, D, L, R}),
	round(0x23, {L, R, U, D}),
	round(0x24, {D, L, R, U}),
	round(0x25, {U, L, D, R}),
	round(0x26, {D, R, U, L}),
	round(0x27, {L, D, R, U}),
	round(0x28, {R, U, L, D}),
	round(0x29, {U, R, D, L}),
	round(0x2A, {D, L, U, R}),
	round(0x2B, {L, U, R, D}),
	round(0x2C, {R, D, L, U}),
	look(0x2D, 2, {U, D}),
	look(0x2E, 2, {L, R}),
	Kind{kFollowPartner, followPartner},
};

const Kind *kindOf(const Person &p) {
	const auto at = std::ranges::find(kKinds, p.movement, &Kind::code);
	return at == kKinds.end() ? nullptr : &*at;
}

// The way a trainer who looks round turns to a player who runs in the square of their sight range, sideways before up
// or down; none if they do not turn.
std::optional<Facing> towardRunner(const FieldState &state, const Person &p, const Kind &k) {
	constexpr std::uint16_t kSightAhead = 1, kSightRound = 2;
	if (!k.turnsToRunner || (p.sight != kSightAhead && p.sight != kSightRound) || state.motion != Motion::Run ||
		p.y != state.y) {
		return std::nullopt;
	}
	const auto player = playerTile(state);
	const std::int32_t dx = player[0] - p.x, dz = player[1] - p.z;
	if (std::abs(dx) > p.range || std::abs(dz) > p.range) {
		return std::nullopt;
	}
	const auto can = [&](Facing way) { return std::ranges::contains(waysOf(k), way); };
	if (const Facing side = dx > 0 ? R : L; dx != 0 && can(side)) {
		return side;
	}
	if (const Facing along = dz > 0 ? D : U; dz != 0 && can(along)) {
		return along;
	}
	return std::nullopt;
}

bool stepping(const Person &p) {
	return p.own.phase != OwnPhase::New && p.length > 0 && (p.motion == Motion::Walk || p.motion == Motion::Bump);
}

// A frame of a person's own step or walk on the spot, its animation as the player's (step.lua).
Result<void> stepOn(const FieldState &state, FieldWorld &world, Person &p) {
	constexpr std::uint8_t kWalkSequence = 16, kStride = 8;
	++p.frame;
	if (p.frame % 2 == 1) {
		p.cycle = static_cast<std::uint8_t>((p.cycle + 1) % kWalkSequence);
	}
	if (p.frame < p.length) {
		return {};
	}
	if (p.motion == Motion::Walk) {
		const auto [dx, dz] = ahead(stepWay(p));
		p.x += dx;
		p.z += dz;
		auto ground = world.height(state.zone, p.x, p.z, p.y);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		if (*ground != FieldWorld::noHeight) {
			p.y = static_cast<std::int32_t>(*ground);
		}
	}
	p.own.turned = false;
	p.motion = Motion::Stand;
	p.frame = p.length = 0;
	p.cycle = static_cast<std::uint8_t>(p.cycle / kStride * kStride);
	return {};
}

// Whether a held person still ends the step they are in: the one talked to, and a trainer who has seen the player.
bool finishes(const FieldState &state, const script::ScriptState &scripts, const Person &p) {
	return state.talking == p.index ||
		   std::ranges::any_of(scripts.sightings, [&](const auto &seen) { return seen && seen->person == p.index; });
}

}  // namespace

Facing stepWay(const Person &p) { return p.own.turned ? p.own.way : p.facing; }

void endOwnStep(Person &p) {
	if (!stepping(p)) {
		return;
	}
	const auto [x, z] = tileOf(p);
	p.x = x;
	p.z = z;
	p.own.turned = false;
	p.motion = Motion::Stand;
	p.frame = p.length = 0;
}

bool talkerSteps(const FieldState &state) {
	return state.talking && std::ranges::any_of(state.people, [&](const Person &p) {
			   return p.index == *state.talking && stepping(p);
		   });
}

Result<void> moveOwn(FieldState &state, FieldWorld &world, const script::ScriptState &scripts, Lcg &rng) {
	const Mover mover{state, world, rng};
	const bool update = state.frames % kUpdateFrames == 0;
	const auto isFree = [&](const Person &p) {
		return !p.hidden && std::ranges::none_of(state.scripted, [&](const Scripted &m) { return m.object == p.index; });
	};
	const auto moves = [&](const Person &p) { return isFree(p) && p.grounded && !p.own.far; };
	// Someone placed far off is far until their block is held; when it goes again only a step stops, the rest stay awake.
	for (Person &p : state.people) {
		const auto [x, z] = tileOf(p);
		const bool asks = p.own.far || p.own.phase == OwnPhase::New || p.motion == Motion::Walk;
		p.own.far = asks && p.index < kFirstListedIndex && !heldBlock(state, x, z);
	}
	if (update && !scripts.held) {
		for (Person &p : state.people) {
			const Kind *k = kindOf(p);
			if (k != nullptr && k->drawsPlaced && p.own.phase == OwnPhase::New && isFree(p)) {
				p.own.phase = OwnPhase::Wait;
				p.own.left = drawWait(rng);
			}
		}
	}
	const auto moveOn = [&](Person &p) -> Result<void> {
		const bool held = scripts.held || p.paused;
		if (!moves(p) || (held && !finishes(state, scripts, p))) {
			return {};
		}
		if (const Kind *k = kindOf(p); k != nullptr && update && !held) {
			if (const auto way = towardRunner(state, p, *k)) {
				p.facing = *way;
			} else if (auto went = k->update(mover, p, *k); !went) {
				return went;
			}
		}
		return stepping(p) ? stepOn(state, world, p) : Result<void>{};
	};
	// Those who follow a partner move after everyone else.
	for (const bool followers : {false, true}) {
		for (Person &p : state.people) {
			if ((p.movement == kFollowPartner) != followers) {
				continue;
			}
			if (auto moved = moveOn(p); !moved) {
				return moved;
			}
		}
	}
	return {};
}

}  // namespace pt::sim
