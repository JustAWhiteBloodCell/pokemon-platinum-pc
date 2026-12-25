// Strength, the party's field moves, talk events, lifts and triggers (field_test.cpp runs them).

#include "field_test_parts.h"

#include <functional>

// Strength (field-movement.md, Strength): a person blocks; a boulder (look 84) moves on a tile with Strength's flag and
// an open tile past it, 31 frames into the player's 34-frame push; the flag ends on entering another zone.
void strength() {
	Run r;
	r.state = {0, 20, 20, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	sim::Person boulder;
	boulder.index = 50, boulder.look = sim::boulderLook, boulder.x = 21, boulder.z = 20;
	r.state.people.push_back(boulder);
	PT_CHECK(r.hold(right) == 34 && r.state.x == 20 && r.state.people.back().x == 21);  // a bump: no Strength
	PT_CHECK(script::setFlag(r.scripts, sim::strengthFlag, true).has_value());
	const auto even = [&] {  // the next step reads the pad
		if (r.state.frames % 2 == 0)
			r.step({});
	};
	even();
	const std::uint8_t stood = r.state.cycle;
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Push && r.state.push == (sim::Push{50, 0}));
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	int frames = 1, movedAt = 0;
	constexpr std::int32_t tile = sim::FieldWorld::kTileUnits;
	std::vector<std::int32_t> drawn{sim::position(r.state.people.back())[0]};
	while (r.state.motion != Motion::Stand && frames < 100) {
		r.step(right);
		++frames;
		movedAt = movedAt == 0 && r.state.people.back().x == 22 ? frames - 1 : movedAt;
		drawn.push_back(sim::position(r.state.people.back())[0]);
		// The player's feet: a stride over the first 16 frames, as a walk's, then still.
		PT_CHECK(r.state.cycle == (stood + std::min(frames, 16) / 2) % 16);
		if (frames == 10) {
			PT_CHECK(sim::load(sim::save(r.state)) == r.state);
		}
	}
	PT_CHECK(frames == 34 && movedAt == 31 && r.state.x == 20 && !r.state.push);
	// The boulder's drawn place: 1/16 tile every 2 frames, from 21's centre to 22's.
	bool slides = drawn.size() == 34 && drawn.front() == 21 * tile + tile / 2 && drawn.back() == 22 * tile + tile / 2;
	for (std::size_t f = 1; slides && f < 32; ++f) {
		slides = drawn[f] == 21 * tile + tile / 2 + static_cast<std::int32_t>(tile * ((f + 1) / 2) / 16);
	}
	PT_CHECK(slides);
	PT_CHECK(r.hold(right) == 16 && r.state.x == 21);  // the player walks after it
	// Someone past the boulder: no push.
	sim::Person other;
	other.index = 51, other.look = 5, other.x = 23, other.z = 20;
	r.state.people.push_back(other);
	even();
	PT_CHECK(r.hold(right) == 34 && r.state.motion == Motion::Stand && r.state.people[r.state.people.size() - 2].x == 22);
	// The tile past the boulder stops it as a person's step (trainer-sight.md, The sight test): in zone 4's grid, a
	// wall (5, 28), behaviour 0xFF (7, 28) and a south wall (9, 28) each stop a push up; open ground (11, 28) does not.
	{
		Run w;
		PT_CHECK(script::setFlag(w.scripts, sim::strengthFlag, true).has_value());
		for (const std::int32_t x : {5, 7, 9, 11}) {
			w.state = {4, x, 30, 0, Facing::Up, Motion::Stand, 0, 0, 1};
			sim::Person b = boulder;
			b.x = x, b.z = 29, b.y = 0;
			w.state.people = {b};
			if (w.state.frames % 2 == 0)
				w.step({});
			w.step(up);
			PT_CHECK((w.state.motion == Motion::Push) == (x == 11));
		}
	}
	// The Distortion World's holes (boulder-holes.md, tools/harness/field_holes.py): in zone 5 a pit on the wall tile
	// (5, 28) takes the push; boulder 0x80 sinks 0x8000 every 2 frames from 3 frames after it reaches the tile, to the
	// pit's floor, and its progress bits change.
	{
		Run w;
		PT_CHECK(script::setFlag(w.scripts, sim::strengthFlag, true).has_value());
		sim::Person b = boulder;
		b.id = sim::kFirstBoulderId, b.z = 29, b.y = 0x10000;  // the height of 579's pit tiles
		// Pushes boulder b up from (x, 30) into the hole at (x, 28); frames from its reaching the tile to each change
		// of its height, and to the frame the fall ends.
		struct Fell {
			int reached = 0;
			std::vector<int> drops;
			int over = 0;
		};
		const auto fall = [&](std::int32_t x, std::uint32_t progress, const std::function<void(int)> &each = {}) {
			w.state = {5, x, 30, 0, Facing::Up, Motion::Stand, 0, 0, 1};
			w.state.distortion = progress;
			b.x = x;
			w.state.people = {b};
			if (w.state.frames % 2 == 0)
				w.step({});
			w.step(up);
			PT_CHECK(w.state.motion == Motion::Push);
			Fell f;
			std::int32_t y = b.y;
			for (int frame = 2; frame < 260 && f.over == 0; ++frame) {
				w.step({});
				const auto q = std::ranges::find(w.state.people, b.index, &sim::Person::index);
				if (f.reached == 0 && q != w.state.people.end() && q->z == 28)
					f.reached = frame - 1;
				if (q != w.state.people.end() && q->y != y) {
					f.drops.push_back(frame - 1 - f.reached);
					y = q->y;
				}
				if (f.reached != 0 && !w.state.fall)
					f.over = frame - 1 - f.reached;
				else if (f.reached != 0 && each)
					each(frame - 1 - f.reached);
			}
			return f;
		};
		const auto every = [](int from, int count) {
			std::vector<int> v;
			for (int k = 0; k < count; ++k)
				v.push_back(from + 2 * k);
			return v;
		};
		const Fell pit = fall(5, sim::kDistortionBits, [&](int at) {
			if (at == 30)
				PT_CHECK(sim::load(sim::save(w.state)) == w.state);
		});
		PT_CHECK(pit.reached == 31 && pit.drops == every(3, 28) && pit.over == 57);
		PT_CHECK(w.state.people.front().y == sim::kPitFloor);
		PT_CHECK(w.state.distortion == ((sim::kDistortionBits | 1U << sim::kSunkBits) & ~1U));
		// A hole of another value: the boulder drops 8 times 0x2000, 4 times 0x4000 and 40 times 0x8000, and goes on
		// the last; its bit k is set and kSunkBits + k cleared.
		b.id = sim::kFirstBoulderId + 2;
		const std::uint32_t sunk = 0x38;
		const Fell through = fall(7, sunk);
		PT_CHECK(through.drops == every(3, 51) && through.over == 105 && w.state.people.empty());
		PT_CHECK(w.state.distortion == ((sunk | 1U << 2) & ~(1U << 5)) && w.state.x == 7);
		// A fill hole (value 8): 8 drops of 0x2000 and 4 of 0x4000; on the last the boulder moves on a tile, 4 tile
		// heights down, as 0x92, setting bit 8 and clearing bit 5. 32 updates later bit 13 is cleared and script 6
		// is asked for.
		const std::uint32_t standing = sunk | 1U << 13;
		const Fell fill = fall(9, standing, [&](int at) {
			if (at == 60)
				PT_CHECK(sim::load(sim::save(w.state)) == w.state);
		});
		const sim::Person &filled = w.state.people.front();
		PT_CHECK(fill.drops == every(3, 12) && fill.over == 89);
		PT_CHECK(filled.id == sim::kFilledId + 2 && filled.z == 27 && filled.y == b.y - sim::kFillDepth);
		PT_CHECK(w.state.distortion == (((standing | 1U << 8) & ~(1U << 5)) & ~(1U << 13)) && w.state.holeScript == 6);
		// A filled hole lets a boulder through.
		PT_CHECK(sim::fallKind(8, w.state.distortion) == sim::FallKind::Through);
	}
	// Entering another zone ends Strength at the next place().
	r.state.arrived = sim::Arrival::Walked;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.arrived == sim::Arrival::None);
	PT_CHECK(!*script::flag(r.scripts, sim::strengthFlag));
	// 606's rounds stay in the zone they started in and end on entering another (script-commands/600-699.md, Commands
	// 606 and 607).
	for (const std::uint16_t started : {r.state.zone, static_cast<std::uint16_t>(r.state.zone + 1)}) {
		r.scripts.propRounds = script::PropRounds{40, false, started};
		r.state.arrived = sim::Arrival::Walked;
		PT_CHECK(r.world.place(r.state, r.scripts).has_value());
		PT_CHECK(r.scripts.propRounds.has_value() == (started == r.state.zone));
	}
}

// The party menu's field uses (field-movement.md, From the party menu): each use's check, the escape location a warp
// from outdoors keeps, Dig's and Teleport's warps and the spin after, Sweet Scent's wait, Flash's script.
void partyUses() {
	using sim::PartyUse, sim::UseCheck;
	Run r;
	r.state = {0, 10, 8, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state, r.scripts).has_value());
	const auto check = [&](PartyUse use, std::uint8_t badges) {
		auto c = r.world.check(r.state, r.scripts, sim::Party{badges, false}, use);
		PT_CHECK(c.has_value());
		return c ? *c : UseCheck::NotHere;
	};
	PT_CHECK(check(PartyUse::Fly, 0) == UseCheck::NoBadge && check(PartyUse::Fly, 0xFF) == UseCheck::Allowed);
	PT_CHECK(check(PartyUse::Teleport, 0) == UseCheck::Allowed && check(PartyUse::Dig, 0xFF) == UseCheck::NotHere);
	PT_CHECK(check(PartyUse::SweetScent, 0) == UseCheck::Allowed && check(PartyUse::Flash, 0xFF) == UseCheck::NotHere);
	PT_CHECK(check(PartyUse::Defog, 0) == UseCheck::NoBadge && check(PartyUse::Defog, 0xFF) == UseCheck::NotHere);
	r.state.weather = sim::kFogWeather;
	PT_CHECK(check(PartyUse::Defog, 0x10) == UseCheck::Allowed);
	r.state.weather = sim::kDarkWeather;
	PT_CHECK(check(PartyUse::Flash, 0) == UseCheck::Allowed);
	PT_CHECK(script::setFlag(r.scripts, sim::kCompanionFlag, true).has_value());
	PT_CHECK(check(PartyUse::Teleport, 0) == UseCheck::Companion && check(PartyUse::Fly, 0xFF) == UseCheck::Companion);
	PT_CHECK(script::setFlag(r.scripts, sim::kCompanionFlag, false).has_value());
	PT_CHECK(script::setFlag(r.scripts, 0x979, true).has_value());
	PT_CHECK(check(PartyUse::SweetScent, 0) == UseCheck::NotHere && check(PartyUse::Teleport, 0) == UseCheck::NotHere);
	PT_CHECK(script::setFlag(r.scripts, 0x979, false).has_value());
	r.state.zone = 2;
	PT_CHECK(check(PartyUse::Teleport, 0) == UseCheck::NotHere);
	r.state.zone = 0;
	PT_CHECK(sim::partyUseOf(91) == PartyUse::Dig && sim::partyUseOf(230) == PartyUse::SweetScent && !sim::partyUseOf(57));

	// Flash starts its script with the member's slot in 0x8000.
	const auto files = fieldMoveFiles();
	PT_CHECK(r.world.use(r.state, r.scripts, files, {}, PartyUse::Flash, 2).has_value());
	PT_CHECK(!r.scripts.contexts.empty() && r.scripts.number == sim::kFlashScript);
	PT_CHECK(*script::variable(r.scripts, sim::kPartySlotVariable) == 2);
	// Chatter starts script 8900, file 424's first (tools/harness/audio_chatot_script.py).
	const script::Files chatter = [](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 424 ? rom::Result<rom::Bytes>(fieldMoveScripts) : std::unexpected(rom::Error{"no such file"});
	};
	r.scripts = Run::shod();
	PT_CHECK(sim::partyUseOf(448) == PartyUse::Chatter && check(PartyUse::Chatter, 0) == UseCheck::Allowed);
	r.state.zone = 575;  // the Distortion World
	PT_CHECK(check(PartyUse::Chatter, 0xFF) == UseCheck::NotHere);
	r.state.zone = 0;
	PT_CHECK(r.world.use(r.state, r.scripts, chatter, {}, PartyUse::Chatter, 3).has_value());
	PT_CHECK(r.scripts.number == sim::kChatterScript && *script::variable(r.scripts, sim::kPartySlotVariable) == 3);
	r.scripts = Run::shod();
	PT_CHECK(!r.world.use(r.state, r.scripts, files, {}, PartyUse::Fly, 0).has_value());
	PT_CHECK(!r.world.use(r.state, r.scripts, files, {}, PartyUse::Teleport, 0).has_value());  // nowhere to go
	PT_CHECK(!r.world.use(r.state, r.scripts, files, {}, PartyUse::Dig, 0).has_value());       // not a cave
	PT_CHECK(!r.world.use(r.state, r.scripts, files, {}, PartyUse::EscapeRope, 0).has_value());

	// A warp from outdoors (zone 0, grid 0) into zone 1 keeps the tile it was taken from; the way back out does not.
	PT_CHECK(!r.state.escape);
	r.hold(down);
	r.hold(down);
	PT_CHECK(r.state.zone == 1 && (r.state.escape == sim::Location{0, 10, 9, Facing::Down}));
	r.state.x = 20, r.state.z = 20;

	// Dig from the cave: the pad is not read; the warp on frame 406 to the escape tile facing down, the pad read again
	// from frame 406 + 297.
	PT_CHECK(r.world.use(r.state, r.scripts, files, {}, PartyUse::Dig, 0).has_value());
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	// The player spins as kDigSpin says before the warp and as kDigArrivalSpin after it.
	std::vector<Facing> digFacing{Facing::Down};
	for (int f = 1; f < sim::kDigFrames; ++f) {
		r.step(up);
		digFacing.push_back(r.state.facing);
	}
	PT_CHECK(r.state.zone == 1 && r.state.x == 20 && r.state.motion == Motion::Stand);
	PT_CHECK(digFacing[224] == digFacing[0] && digFacing[225] == Facing::Down && digFacing[245] == Facing::Up);
	PT_CHECK(digFacing[390] == Facing::Right && digFacing[404] == Facing::Up);
	r.step(up);
	PT_CHECK(r.state.zone == 0 && r.state.x == 10 && r.state.z == 9 && r.state.facing == Facing::Down);
	PT_CHECK(r.state.partyUse.has_value() && sim::load(sim::save(r.state)) == r.state);
	for (int f = 1; f < sim::kPartyArrivalFrames; ++f) {
		r.step(left);
		const int elapsed = sim::kDigFrames + f;
		if (elapsed == 548)
			PT_CHECK(r.state.facing == Facing::Right);
		if (elapsed == 600)
			PT_CHECK(r.state.facing == Facing::Up);
	}
	PT_CHECK(!r.state.partyUse && r.state.facing == Facing::Down && r.state.motion == Motion::Stand);
	r.step(left);
	r.step(left);
	PT_CHECK(r.state.facing == Facing::Left);
	while (r.state.motion != Motion::Stand)
		r.step({});

	// The Escape Rope from the cave again: the player spins as kRopeSpin says, the warp on frame 289 leaves the player
	// facing the escape location's way, and the pad is read again from frame 289 + 140.
	r.state.zone = 1, r.state.x = 20, r.state.z = 20;
	r.state.escape->facing = Facing::Up;
	PT_CHECK(r.world.use(r.state, r.scripts, files, {}, PartyUse::EscapeRope, 0).has_value());
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	bool spun = true;
	for (int f = 1; f < sim::kRopeFrames; ++f) {
		r.step(up);
		for (std::size_t k = 0; k < sim::kRopeSpin.size(); ++k) {
			const bool last = k + 1 == sim::kRopeSpin.size();
			if (sim::kRopeSpin[k].frame <= f && (last || f < sim::kRopeSpin[k + 1].frame)) {
				spun = spun && r.state.facing == sim::kRopeSpin[k].facing;
			}
		}
	}
	PT_CHECK(spun && r.state.zone == 1 && r.state.x == 20);
	r.step(up);
	PT_CHECK(r.state.zone == 0 && r.state.x == 10 && r.state.z == 9 && r.state.facing == Facing::Up);
	for (int f = 1; f < sim::kRopeArrivalFrames; ++f)
		r.step(left);
	PT_CHECK(!r.state.partyUse && r.state.facing == Facing::Up);
	r.step(left);
	r.step(left);
	PT_CHECK(r.state.facing == Facing::Left);
	while (r.state.motion != Motion::Stand)
		r.step({});

	// Teleport to the heal point's outside tile, on frame 405.
	PT_CHECK(r.world.use(r.state, r.scripts, files, {}, PartyUse::Teleport, 0, sim::Location{0, 4, 4, Facing::Down})
				 .has_value());
	// The player spins as kTeleportSpin says, then after the warp as kTeleportArrivalSpin.
	std::vector<Facing> teleportFacing{r.state.facing};
	for (int f = 0; f < sim::teleportFrames; ++f) {
		r.step({});
		teleportFacing.push_back(r.state.facing);
	}
	PT_CHECK(r.state.x == 4 && r.state.z == 4);
	PT_CHECK(teleportFacing[224] == Facing::Down && teleportFacing[244] == Facing::Up);
	PT_CHECK(teleportFacing[403] == Facing::Up);
	for (int f = sim::teleportFrames + 1; f <= 546; ++f)
		r.step({});
	PT_CHECK(r.state.facing == Facing::Right);

	// Sweet Scent: the wait ends on frame 320, for one step.
	r.state.partyUse.reset();
	PT_CHECK(r.world.use(r.state, r.scripts, files, {}, PartyUse::SweetScent, 0).has_value());
	for (int f = 1; f < sim::sweetScentFrames; ++f)
		r.step({});
	PT_CHECK(!r.state.scented && r.state.partyUse);
	r.step({});
	PT_CHECK(r.state.scented && !r.state.partyUse && sim::load(sim::save(r.state)) == r.state);
	r.step({});
	PT_CHECK(!r.state.scented);

	// Fly: entering zone 0 opens its town; Fly goes only to an open town's tile, on frame 346, and the pad is read
	// again 291 frames after.
	const auto towns = [&] { return *r.world.flyTowns(r.scripts); };
	PT_CHECK(towns().empty());
	r.state.zone = 1;
	r.state.arrived = sim::Arrival::Walked;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && towns().empty());
	r.state.zone = 0;
	r.state.arrived = sim::Arrival::Walked;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value());
	PT_CHECK((towns() == std::vector<sim::Location>{{0, 4, 4, Facing::Down}}));
	r.state.x = 12, r.state.z = 12;
	const sim::Party flier{0xFF, false};
	PT_CHECK(!r.world.use(r.state, r.scripts, files, flier, PartyUse::Fly, 0, sim::Location{1, 3, 8, Facing::Down}));
	PT_CHECK(!r.world.use(r.state, r.scripts, files, {}, PartyUse::Fly, 0, towns()[0]));  // no badge
	PT_CHECK(r.world.use(r.state, r.scripts, files, flier, PartyUse::Fly, 0, towns()[0]).has_value());
	for (int f = 1; f < sim::flyFrames; ++f)
		r.step({});
	PT_CHECK(r.state.x == 12 && r.state.facing == Facing::Up);  // kFlySpin's turn on 344
	r.step({});
	PT_CHECK(r.state.x == 4 && r.state.z == 4 && r.state.facing == Facing::Down && r.state.partyUse);
	for (int f = 1; f < sim::kFlyArrivalFrames; ++f)
		r.step({});
	PT_CHECK(!r.state.partyUse);
}

// The talked-to person's event (524's word 6 in play): an event file's by index, a listed record's from
// kFirstListedIndex (zone 5 lists 7 records and zone 6's one); none past either.
void talkEvents() {
	Run r;
	const auto e = r.world.talkEvent(0, 0);
	PT_CHECK(e && e->kind == 3 && e->script == 1);
	const auto listed = r.world.talkEvent(5, sim::kFirstListedIndex);
	PT_CHECK(listed && listed->kind == 7 && listed->id == 128);
	PT_CHECK(!r.world.talkEvent(0, 3) && !r.world.talkEvent(5, sim::kFirstListedIndex + 8));
}

// 604's ride (field-movement.md, Lifts), as tools/harness/field_lift_ride.py saw it: counting the 604's frame as 0,
// the player's height first changes on frame 4, then every 2 frames by 1.0 (2.0 up the League's), N times; the player
// stands still until 4 frames after the last step; the sound starts on frame 2 and stops with the last step, and
// 0x61A starts 2 frames after it.
void liftRides() {
	struct Ride {
		std::uint8_t row, from;
		std::int32_t step;
		std::uint16_t steps, sound;
	};
	for (const Ride ride : {Ride{0, 1, -fx(1), 128, sim::kLiftSound}, Ride{3, 0, fx(2), 80, sim::kLeagueLiftSound}}) {
		Run r;
		r.scripts.rideLift = script::ScriptState::Lift{ride.row, ride.from};
		r.world.follow(r.state, r.scripts);
		PT_CHECK(r.state.lift && r.state.lift->elapsed == sim::kLiftStill);
		const std::int32_t start = std::int32_t{script::kLifts[ride.row].height[ride.from]} * fx(1);
		r.state.y = start;
		r.scripts.rideLift->floor = static_cast<std::uint8_t>(1 - ride.from);
		std::vector<int> changes;
		std::vector<std::pair<int, std::uint16_t>> started, stopped;
		bool steady = true;
		int free = -1;
		for (int f = 0; f < 400 && free < 0; ++f) {
			const std::int32_t before = r.state.y;
			r.world.follow(r.state, r.scripts);
			if (r.state.y != before) {
				changes.push_back(f);
				steady = steady && r.state.y == start + ride.step * static_cast<std::int32_t>(changes.size());
			}
			const sim::LiftSounds heard = sim::liftSounds(*r.state.lift);
			for (const std::uint16_t s : heard.started)
				started.emplace_back(f, s);
			for (const std::uint16_t s : heard.stopped)
				stopped.emplace_back(f, s);
			const std::int32_t x = r.state.x;
			r.step(right);
			if (!sim::liftRiding(*r.state.lift))
				free = f;
			PT_CHECK(r.state.x == x || !sim::liftRiding(*r.state.lift) || free >= 0);
		}
		const int last = 4 + 2 * (ride.steps - 1);
		PT_CHECK(steady && changes.size() == ride.steps && changes.front() == 4 && changes.back() == last);
		PT_CHECK(free == last + 4);
		using Heard = std::vector<std::pair<int, std::uint16_t>>;
		PT_CHECK((started == Heard{{2, ride.sound}, {last + 2, sim::kLiftArrivedSound}}));
		PT_CHECK((stopped == Heard{{last, ride.sound}}));
	}
	// The League's lift at its top stays: no ride.
	Run r;
	r.scripts.rideLift = script::ScriptState::Lift{3, 1};
	r.world.follow(r.state, r.scripts);
	r.world.follow(r.state, r.scripts);
	PT_CHECK(r.state.lift && r.state.lift->elapsed == sim::kLiftStill);
	r.scripts.rideLift.reset();
	r.world.follow(r.state, r.scripts);
	PT_CHECK(!r.state.lift);
}

// A step trigger (events.md, Triggers): its script where its area holds the tile and its variable its value.
void triggers() {
	Run r;
	const auto at = [&](std::int32_t x, std::int32_t z) {
		r.state.x = x, r.state.z = z;
		auto found = r.world.trigger(r.state, r.scripts);
		PT_CHECK(found.has_value());
		return found ? *found : std::nullopt;
	};
	constexpr std::optional<std::uint16_t> kScript{6}, kNone{};
	PT_CHECK(at(3, 5) == kNone);  // the variable 0
	PT_CHECK(script::setVariable(r.scripts, 0x4010, 2).has_value());
	PT_CHECK(at(3, 5) == kScript && at(4, 5) == kScript);
	PT_CHECK(at(5, 5) == kNone && at(3, 4) == kNone && at(2, 5) == kNone);
	r.state.zone = 1;
	PT_CHECK(at(3, 5) == kNone);
}
