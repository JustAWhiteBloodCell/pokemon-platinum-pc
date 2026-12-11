// The field's state and step on a small world built here: save and load, turning, walking, running, blocking, height,
// zones by cell and warps, and that the same inputs give the same states across a save, a load and a reload of the
// rules. The timings are the rules' own (scripts/field/timing.lua) and are read from the state, never assumed here.
// With PT_ROM set, the ROM's warps are checked against their grids and the player walks on a real zone.

#include <algorithm>
#include <array>
#include <span>
#include <cstdlib>
#include <string>
#include <vector>

#include "script/runner.h"
#include "sim/field.h"
#include "rom_fixture.h"

using namespace pt;
using sim::Facing;
using sim::FieldInput;
using sim::FieldState;
using sim::Motion;
using rom::Result;

namespace {

constexpr std::int32_t fx(std::int32_t units) { return units << 12; }

// One block, open everywhere but the tiles in `walls`; the ground flat at `left` for x < 16 and `right` from 16 on.
std::shared_ptr<const formats::Block> block(std::vector<std::pair<int, int>> walls, std::int32_t left, std::int32_t right) {
	auto b = std::make_shared<formats::Block>();
	for (auto [x, z] : walls)
		b->permissions[static_cast<std::size_t>(z * 32 + x)] = 0x8000;
	auto &h = b->heights;
	h.points = {{fx(-256), fx(-256)}, {fx(0), fx(256)}, {fx(0), fx(-256)}, {fx(256), fx(256)}};
	h.normals = {{0, 4096, 0}};
	h.constants = {-left, -right};
	h.plates = {{0, 1, 0, 0}, {2, 3, 0, 1}};
	h.strips = {{fx(256), 2, 0}};
	h.access = {0, 1};
	return b;
}

// Zone 0 on grid 0, with a wall at (5, 4) and a warp at (10, 10) to zone 1. Zone 1 on grid 1, with a warp back at
// (3, 7) on an exit mat. Zones 2 and 3 share grid 2, two blocks wide, by its zone plane. Zone 0 has three people:
// one at (7, 7) facing left on the ground, one at (12, 3) facing a value past right, given a height of 3, and one at
// (2, 2) placed only while flag 20 is clear, whose look (101) names variable 0x4020.
class TestSource final : public sim::FieldSource {
public:
	// Zones 5 and 6, on grid 2 too, hold only listed people.
	Result<std::uint16_t> gridOf(std::uint16_t zone) override {
		if (zone > 6)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		return static_cast<std::uint16_t>(zone < 2 ? zone : 2);
	}
	Result<sim::FieldGrid> grid(std::uint16_t number) override {
		if (number == 0) {
			// Water (behaviour 0x10) across rows 25-27, with the bank below.
			auto b = std::make_shared<formats::Block>(*block({{5, 4}}, 0, fx(8)));
			for (std::size_t t = 25 * 32; t < 28 * 32; ++t)
				b->permissions[t] = 0x0010;
			// A climb wall for facing up or down at (20, 10), one for facing sideways at (22, 10), a waterfall at
			// (24, 10).
			b->permissions[10 * 32 + 20] = 0x004B;
			b->permissions[10 * 32 + 22] = 0x004C;
			b->permissions[10 * 32 + 24] = 0x8013;
			// Grass too deep for the bike (behaviour 3) at (6, 20).
			b->permissions[20 * 32 + 6] = 0x0003;
			// A ledge jumped down (behaviour 0x3B, bit 15 set as in the game's) at (14, 16).
			b->permissions[16 * 32 + 14] = 0x803B;
			// A slope, 0xD9 at (16, 4) above 0xDA at (16, 5).
			b->permissions[4 * 32 + 16] = 0x00D9;
			b->permissions[5 * 32 + 16] = 0x00DA;
			// A narrow bridge along x at (11, 22)-(13, 22), its end (0x70) at (10, 22).
			b->permissions[22 * 32 + 10] = 0x0070;
			for (std::size_t x = 11; x <= 13; ++x)
				b->permissions[22 * 32 + x] = 0x007A;
			// A wall of three for facing up at (30, 8)-(30, 10).
			for (std::size_t z = 8; z <= 10; ++z)
				b->permissions[z * 32 + 30] = 0x004B;
			return sim::FieldGrid{1, 1, {}, {b}};
		}
		if (number == 1) {
			// The warp back stands on an exit mat with a wall below, as in the game's rooms.
			auto b = std::make_shared<formats::Block>(*block({{3, 8}}, fx(2), fx(2)));
			b->permissions[7 * 32 + 3] = 0x0065;
			return sim::FieldGrid{1, 1, {}, {b}};
		}
		const auto open = block({}, 0, 0);
		// The right block holds a door, model 7, on its tile (4, 5): tile (36, 5) of the grid.
		auto door = std::make_shared<formats::Block>(*open);
		door->placements.push_back({7, {(4 * 16 + 8 - 256) << 12, 0, (5 * 16 + 8 - 256) << 12}, 0});
		return sim::FieldGrid{2, 1, {2, 3}, {open, door}};
	}
	Result<std::vector<formats::Warp>> warps(std::uint16_t zone) override {
		if (zone == 0)
			return std::vector<formats::Warp>{{10, 10, 1, 0}};
		if (zone == 1)
			return std::vector<formats::Warp>{{3, 7, 0, 0}};
		if (zone == 3)
			return std::vector<formats::Warp>{{40, 1, 0, 0}};
		return std::vector<formats::Warp>{};
	}
	Result<std::vector<formats::Person>> people(std::uint16_t zone) override {
		if (zone > 6)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		if (zone != 0)
			return std::vector<formats::Person>{};
		formats::Person a, b;
		a.id = 4, a.look = 5, a.movement = 9, a.facing = 2, a.x = 7, a.z = 7, a.height = 9, a.script = 1;
		a.kind = 3;
		b.id = 1, b.look = 6, b.movement = 12, b.facing = 4, b.x = 12, b.z = 3, b.height = 3;
		formats::Person c;
		c.id = 9, c.look = 101, c.flag = 20, c.x = 2, c.z = 2;
		return std::vector<formats::Person>{a, b, c};
	}
	// Zone 0's trigger: script 6 at (3, 5) to (4, 5) while variable 0x4010 is 2; no other zone has one.
	Result<std::vector<formats::Trigger>> triggers(std::uint16_t zone) override {
		if (zone > 6)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		if (zone != 0)
			return std::vector<formats::Trigger>{};
		return std::vector<formats::Trigger>{{6, 3, 5, 2, 1, 2, 0x4010}};
	}
	Result<formats::ScriptRef> zoneScripts(std::uint16_t zone) override {
		if (zone > 3)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		return formats::ScriptRef{0, 3, 0};
	}
	Result<std::uint8_t> weather(std::uint16_t zone) override {
		if (zone > 3)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		return static_cast<std::uint8_t>(zone == 1 ? 14 : 0);
	}
	// Zone 0 lets Fly and Teleport go, zone 1 is a cave Dig leaves, zone 2 is of map type 1.
	Result<std::uint16_t> zoneFlags(std::uint16_t zone) override {
		constexpr std::array<std::uint16_t, 4> flags{0x9000, 0x4003, 0x8001, 0};  // zone 0 allows the bike (bit 12)
		if (zone > 3)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		return flags[zone];
	}
	// Zone 0's town at (4, 4) opens on entry; zone 1's does not.
	Result<std::vector<sim::Town>> towns() override {
		return std::vector<sim::Town>{{0, 4, 4, true, 0}, {1, 3, 8, false, 5}};
	}
	// Zone 2 is the gym here: with no turn the tile (11, 19) is blocked, with one the tile (12, 19).
	Result<sim::GymGrid> gymGrid() override {
		sim::GymGrid g{2, std::vector<std::uint8_t>(sim::kGymGrids * sim::kGymGridCells)};
		g.cells[12 * 13 + 6] = 1;
		g.cells[sim::kGymGridCells + 12 * 13 + 7] = 1;
		return g;
	}
	// Room 0's rectangle 1, (12, 18) and (13, 18), blocks at rotation 1 only; rectangle 0 at rotations 0 and 1.
	Result<sim::WalkwayRooms> walkways() override {
		sim::WalkwayRooms rooms;
		rooms[0].rects = {{30, 30, 1, 1}, {12, 18, 2, 1}};
		rooms[0].blocking = {{{0}, {0, 1}, {}, {}}};
		return rooms;
	}
	// Zone 5's listed people, then zone 6's, the next zone, which zone 5 puts up too; no other zone has a list.
	Result<std::vector<sim::ListedRecord>> listedPeople(std::uint16_t zone) override {
		using sim::ListedWhen;
		const auto record = [](ListedWhen when, std::uint16_t value, std::uint16_t id, std::uint16_t x) {
			formats::Person e;
			e.id = id, e.look = 84, e.kind = 7, e.x = x, e.z = 4, e.script = 7;
			return sim::ListedRecord{when, value, e};
		};
		if (zone == 5)
			return std::vector<sim::ListedRecord>{
				record(ListedWhen::Always, 0, 128, 4), record(ListedWhen::ProgressIs, 2, 129, 5),
				record(ListedWhen::ProgressIs, 3, 129, 6), record(ListedWhen::Added, 0, 130, 7),
				record(ListedWhen::BitSet, 1, 131, 8), record(ListedWhen::BitSet, 3, 132, 9)};
		if (zone == 6)
			return std::vector<sim::ListedRecord>{record(ListedWhen::Always, 0, 133, 40)};
		return std::vector<sim::ListedRecord>{};
	}
	// Zone 0: Entry 5 and Start 0x10006 (its low half is the number), then rows; zone 1 none; zone 2 unreadable.
	Result<formats::LevelScripts> levelScripts(std::uint16_t zone) override {
		if (zone == 2)
			return std::unexpected(rom::Error{"no level scripts"});
		formats::LevelScripts l;
		if (zone == 0) {
			l.entries = {{2, 5}, {1, 0}, {4, 0x10006}, {2, 9}};
			l.rows = {{0x4001, 3, 7}, {0x4002, 0x4003, 8}, {0x4001, 0, 9}};
		}
		return l;
	}
};

// Script file 0: one entry, as a person's talk runs in the game: hold everyone, turn to the player, a message, wait
// for A, close the box, let go, end (game-scripts.md).
const std::vector<std::uint8_t> talkScript = {0x02, 0x00, 0x00, 0x00, 0x13, 0xFD, 96, 0, 104, 0, 44, 0, 0, 49, 0, 52, 0, 97, 0, 2, 0};

script::Files talkFiles() {
	return [](std::uint16_t n) -> rom::Result<rom::Bytes> {
		if (n != 0)
			return std::unexpected(rom::Error{"no such file"});
		return rom::Bytes(talkScript);
	};
}

// File 409 of the field moves' scripts: sixteen entries that each only end.
const std::vector<std::uint8_t> fieldMoveScripts = [] {
	constexpr std::size_t entries = 16, code = entries * 4 + 2;
	std::vector<std::uint8_t> file;
	for (std::size_t i = 0; i < entries; ++i) {
		const auto offset = static_cast<std::uint32_t>(code - (i * 4 + 4));
		for (unsigned k = 0; k < 4; ++k)
			file.push_back(static_cast<std::uint8_t>(offset >> 8 * k));
	}
	file.insert(file.end(), {0x13, 0xFD, 2, 0});
	return file;
}();

script::Files fieldMoveFiles() {
	return [](std::uint16_t n) -> rom::Result<rom::Bytes> {
		if (n != 409)
			return std::unexpected(rom::Error{"no such file"});
		return rom::Bytes(fieldMoveScripts);
	};
}

std::string rulesFolder() { return std::string(PT_SOURCE_DIR) + "/scripts/field"; }

struct Run {
	sim::FieldWorld world{std::make_unique<TestSource>()};
	std::optional<sim::Field> field;
	FieldState state;
	script::ScriptState scripts = shod();

	static script::ScriptState shod() {
		script::ScriptState s;
		s.runningShoes = true;
		return s;
	}
	Run() {
		auto f = sim::Field::load(rulesFolder(), world);
		if (!f)
			std::fprintf(stderr, "field_test: %s\n", f.error().message.c_str());
		PT_CHECK(f.has_value());
		if (f)
			field.emplace(std::move(*f));
	}
	void step(FieldInput input) {
		if (!field)
			return;
		auto next = field->step(state, input, scripts);
		if (!next)
			std::fprintf(stderr, "field_test: %s\n", next.error().message.c_str());
		PT_CHECK(next.has_value());
		if (next)
			state = *next;
	}
	// Holds `input` until the motion it starts is over; returns the frames it took.
	int hold(FieldInput input) {
		step(input);
		int frames = 1;
		while (state.motion != Motion::Stand && frames < 1000) {
			step(input);
			++frames;
		}
		return frames;
	}
};

constexpr FieldInput right{1, 0, false}, left{-1, 0, false}, down{0, 1, false}, up{0, -1, false};

void saveAndLoad() {
	FieldState s{3, -7, 40000, fx(-5), Facing::Left, Motion::Run, 3, 8, 123456789012ull, 27};
	auto bytes = sim::save(s);
	PT_CHECK(sim::load(bytes) == s);
	s.cycle = 32;  // past the run's sequence
	PT_CHECK(!sim::load(sim::save(s)).has_value());
	s.cycle = 27;
	for (std::size_t k = 0; k < bytes.size(); ++k) {
		auto bad = bytes;
		bad[k] ^= 0x10;
		PT_CHECK(!sim::load(bad).has_value());
	}
	PT_CHECK(!sim::load(std::span(bytes).first(bytes.size() - 1)).has_value());
}

// People: placed on entering, kept through a step, replaced on a warp, and saved with the player.
void people() {
	Run r;
	r.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	PT_CHECK(r.state.people.size() == 3);
	if (r.state.people.size() != 3)
		return;
	const sim::Person &a = r.state.people[0], &b = r.state.people[1];
	PT_CHECK(a.index == 0 && a.id == 4 && a.look == 5 && a.x == 7 && a.z == 7 && a.facing == Facing::Left);
	// Grid 0 is flat at 0 for x < 16: the ground wins over the event's height.
	PT_CHECK(a.y == 0 && a.motion == Motion::Stand && !a.hidden);
	PT_CHECK(b.index == 1 && b.facing == Facing::Down && b.y == 0);
	// A new game's state: no flag set, the look from variable 0x4020 at 0.
	PT_CHECK(r.state.people[2].index == 2 && r.state.people[2].look == 0);
	// 685's lookup: a person's movement word by local id, the player's 1 by 255, none for an id no one has or for a
	// person hidden by a script.
	PT_CHECK(a.movement == 9 && sim::movementOf(r.state, 4) == 9 && sim::movementOf(r.state, 1) == 12);
	PT_CHECK(sim::movementOf(r.state, 255) == 1 && !sim::movementOf(r.state, 77));
	auto hid = r.state;
	hid.people[0].hidden = true;
	PT_CHECK(!sim::movementOf(hid, 4));
	// 101's lookup: a person's event flag by local id, none for an id no one has or a hidden person.
	PT_CHECK(sim::flagOf(r.state, 4) == a.flag && !sim::flagOf(r.state, 77) && !sim::flagOf(hid, 4));
	// 813's check: every person here has ground; one without counts unless hidden.
	PT_CHECK(a.grounded && !sim::anyUngrounded(r.state));
	auto lost = r.state;
	lost.people[1].grounded = false;
	PT_CHECK(sim::anyUngrounded(lost));
	lost.people[1].hidden = true;
	PT_CHECK(!sim::anyUngrounded(lost));
	lost.people[1].hidden = false;
	PT_CHECK(sim::load(sim::save(lost)) == lost);
	const auto drawn = sim::position(a);
	PT_CHECK(drawn[0] == fx(7 * 16 + 8) && drawn[2] == fx(7 * 16 + 8));

	const auto before = r.state.people;
	auto bytes = sim::save(r.state);
	auto back = sim::load(bytes);
	PT_CHECK(back && *back == r.state);
	for (std::size_t k = 0; k < bytes.size(); ++k) {
		auto bad = bytes;
		bad[k] ^= 0x10;
		PT_CHECK(!sim::load(bad).has_value());
	}
	for (std::size_t n = 0; n < bytes.size(); ++n)
		PT_CHECK(!sim::load(std::span(bytes).first(n)).has_value());

	// With the flag set the third person is not placed; with the variable at 97 the look is 97.
	script::ScriptState scripts;
	PT_CHECK(script::setVariable(scripts, 0x4020, 97));
	auto other = r.state;
	PT_CHECK(r.world.enter(other, scripts) && other.people.size() == 3 && other.people[2].look == 97);
	PT_CHECK(script::setFlag(scripts, 20, true));
	PT_CHECK(r.world.enter(other, scripts) && other.people.size() == 2 && other.people[1].index == 1);

	// 390: a template of the zone is kept moved, a later move of it wins, an id with no template is dropped; people
	// placed stay; a step keeps them, and the save holds them.
	scripts.templateMoves = {{4, 20, 9}, {77, 1, 1}, {1, 2, 3}, {4, 21, 8}};
	PT_CHECK(r.world.place(r.state, scripts).has_value() && scripts.templateMoves.empty());
	PT_CHECK((r.state.templates == std::vector<script::TemplateMove>{{4, 21, 8}, {1, 2, 3}}));
	PT_CHECK(r.state.people == before);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	auto twice = r.state;
	twice.templates.push_back({1, 5, 5});
	PT_CHECK(!sim::load(sim::save(twice)).has_value());
	r.step(left);
	PT_CHECK(r.state.zone == 0 && r.state.people == before && r.state.templates.size() == 2);
	r.hold(left);
	r.state.x = 10, r.state.facing = Facing::Down;
	r.hold(down);
	PT_CHECK(r.state.zone == 1 && r.state.people.empty() && r.state.templates.empty());
	// A warp keeps the zone it left as the previous zone (script-commands/500-599.md, Commands 512 and 284), saved with
	// the rest.
	PT_CHECK(r.state.previousZone == 0);
	auto marked = r.state;
	marked.returnPoint = {139, 2, 18, 2, 1};
	marked.registered = 450;
	marked.previousZone = 7;
	marked.lift = sim::LiftRide{3, 1, 17};
	PT_CHECK(sim::load(sim::save(marked)) == marked);
	marked.lift.reset();
	// A step keeps what the rules do not see: the return point, the registered item, the previous zone.
	if (auto kept = r.field->step(marked, {}, scripts)) {
		PT_CHECK(kept->returnPoint == marked.returnPoint && kept->registered == 450 && kept->previousZone == 7);
	} else {
		PT_CHECK(false);
	}
	for (int k = 0; k < 100 && r.state.zone == 1; ++k)
		r.step(down);
	PT_CHECK(r.state.zone == 0 && r.state.people == before && r.state.previousZone == 1);
	// Through the warp and back with the flag set: the zone's people are placed by it.
	r.state.x = 10, r.state.z = 9, r.state.facing = Facing::Down;
	for (int k = 0; k < 200 && (r.state.zone == 0 || k < 2); ++k) {
		auto next = r.field->step(r.state, down, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
		if (r.state.zone == 1)
			break;
	}
	for (int k = 0; k < 200 && r.state.zone == 1; ++k) {
		auto next = r.field->step(r.state, down, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
	}
	PT_CHECK(r.state.zone == 0 && r.state.people.size() == 2);
}

// Talking: A in front of a person with a script starts it; while it runs the pad is not read; 104 turns the person
// to the player; the talk ends with the script.
void talking() {
	Run r;
	r.state = {0, 7, 8, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	script::ScriptState scripts;
	const auto files = talkFiles();
	const auto commands = script::Commands::engine();
	const auto frame = [&](FieldInput in, script::Input said) {
		PT_CHECK(script::step(scripts, commands, files, said).has_value());
		r.world.follow(r.state, scripts);
		auto next = r.field->step(r.state, in, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
	};
	// Not facing anyone, and facing a person with no script: no talk.
	r.state.facing = Facing::Left;
	PT_CHECK(r.world.talk(r.state, scripts, files) == false);
	r.state.facing = Facing::Up;
	auto started = r.world.talk(r.state, scripts, files);
	PT_CHECK(started && *started && r.state.talking == 0 && scripts.contexts.size() == 1 && scripts.number == 1);
	PT_CHECK(r.world.talk(r.state, scripts, files) == false);  // one talk at a time

	frame(left, {});  // 96 holds and waits
	PT_CHECK(scripts.held && r.state.x == 7 && r.state.facing == Facing::Up && r.state.motion == Motion::Stand);
	frame(left, {false, false, true});  // the player's mark cleared
	frame(left, {false, false, true});  // still: the wait is over, the frame ends there
	PT_CHECK(!scripts.message.has_value());
	frame(left, {false, false, true});  // 104 and 44 run, the person turns
	PT_CHECK(r.state.people[0].facing == Facing::Down && scripts.message.has_value());
	PT_CHECK(r.state.x == 7 && r.state.facing == Facing::Up);
	frame(down, {true, false, true});  // out: 49 waits
	frame(down, {false, true, true});  // A: 52, 97, the end
	PT_CHECK(scripts.contexts.empty() && !scripts.held && !scripts.message && !r.state.talking.has_value());
	// The pad is read again.
	for (int k = 0; k < 4; ++k)
		frame(down, {});
	PT_CHECK(r.state.facing == Facing::Down);

	// Saved and loaded mid-talk.
	FieldState mid = r.state;
	mid.talking = 0;
	auto back = sim::load(sim::save(mid));
	PT_CHECK(back && *back == mid);
}

// 523: the person talked to gets movement code 14 + their facing; with no talk, no one changes.
void settlesTheTalker() {
	Run r;
	r.state = {0, 7, 8, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	script::ScriptState scripts;
	for (std::uint8_t f = 0; f < 4; ++f) {
		r.state.people[0].facing = static_cast<Facing>(f);
		r.state.people[1].movement = 3;
		r.state.talking = 0;
		scripts.settleTalker = true;
		r.world.follow(r.state, scripts);
		PT_CHECK(r.state.people[0].movement == 14 + f && r.state.people[1].movement == 3 && !scripts.settleTalker);
	}
	r.state.people[0].movement = 2;
	scripts.settleTalker = true;
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people[0].movement == 2 && !scripts.settleTalker);
	// 109: the code goes to the person with the id; 14-17 also face them (tools/harness/script_movetype.py).
	r.state.people[0].facing = Facing::Down;
	scripts.movementSets = {{r.state.people[0].id, 16}, {r.state.people[1].id, 48}, {0x7777, 15}};
	const auto other = r.state.people[1].facing;
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people[0].movement == 16 && r.state.people[0].facing == Facing::Left);
	PT_CHECK(r.state.people[1].movement == 48 && r.state.people[1].facing == other && scripts.movementSets.empty());
	// 98 and 99: the person with the id is paused and let go; an id no one has changes no one
	// (tools/harness/script_pause.py).
	scripts.pauses = {{r.state.people[0].id, true}, {0x7777, true}};
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people[0].paused && !r.state.people[1].paused && scripts.pauses.empty());
	{
		auto back = sim::load(sim::save(r.state));
		PT_CHECK(back && back->people[0].paused);
	}
	scripts.pauses = {{r.state.people[0].id, false}};
	r.world.follow(r.state, scripts);
	PT_CHECK(!r.state.people[0].paused);
	// 58, 59: the player turns as a sign is left.
	scripts.turnPlayer = 3;
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.facing == Facing::Right && !scripts.turnPlayer);
	// 824: person 0xF goes to the height their tile x picks (tools/harness/script_lift.py); with no person 0xF,
	// nothing changes.
	for (const auto &[x, tiles] : {std::pair{0x1C, 6}, {0x26, 5}, {0x28, 3}, {0x30, 2}, {5, 4}}) {
		auto lifted = r.state;
		lifted.people[1].id = 0xF;
		lifted.people[1].x = x;
		scripts.lift = true;
		r.world.follow(lifted, scripts);
		PT_CHECK(lifted.people[1].y == tiles << 16 && lifted.people[0].y == r.state.people[0].y && !scripts.lift);
	}
	{
		auto none = r.state;
		scripts.lift = true;
		r.world.follow(none, scripts);
		PT_CHECK(none.people == r.state.people && !scripts.lift);
	}
	// 817: people 0x20 and 2 go up 9 tiles, no one else (tools/harness/script_raise.py).
	{
		auto raised = r.state;
		raised.people[0].id = 0x20;
		raised.people[1].id = 2;
		const auto third = r.state.people.size() > 2 ? r.state.people[2].y : 0;
		scripts.raise = true;
		r.world.follow(raised, scripts);
		PT_CHECK(raised.people[0].y == 9 << 16 && raised.people[1].y == 9 << 16 && !scripts.raise);
		PT_CHECK(raised.people.size() <= 2 || raised.people[2].y == third);
	}
	// 391: a person and the player go to their tiles, on the ground nearest the height asked, standing and facing as
	// asked (tools/harness/script_place.py); an id no one has fails.
	{
		auto moved = r.state;
		scripts.placements = {{4, 20, 0, 9, 3}, {255, 6, 4, 6, 0}};
		PT_CHECK(r.world.place(moved, scripts).has_value() && scripts.placements.empty());
		const sim::Person &p = moved.people[0];
		PT_CHECK(p.x == 20 && p.z == 9 && p.y == fx(8) && p.facing == Facing::Right && p.motion == Motion::Stand);
		PT_CHECK(moved.x == 6 && moved.z == 6 && moved.y == 0 && moved.facing == Facing::Up);
		scripts.placements = {{77, 1, 0, 1, 0}};
		PT_CHECK(!r.world.place(moved, scripts).has_value() && scripts.placements.empty());
	}
	// 396: a person and the player turn at once, nothing else changed (tools/harness/script_spear_pillar.py); an id no
	// one has fails.
	{
		auto turned = r.state;
		scripts.turns = {{4, 3}, {255, 2}};
		PT_CHECK(r.world.place(turned, scripts).has_value() && scripts.turns.empty());
		PT_CHECK(turned.people[0].facing == Facing::Right && turned.facing == Facing::Left);
		PT_CHECK(turned.people[0].x == r.state.people[0].x && turned.x == r.state.x && turned.z == r.state.z);
		scripts.turns = {{77, 1}};
		PT_CHECK(!r.world.place(turned, scripts).has_value() && scripts.turns.empty());
	}
	// 100 (tools/harness/script_add.py): a person from the first template with the id, a copy beside one present, at
	// a tile 390 moved the template to and with a movement 392 gave it, only when the change came first; none for an
	// id with no template or with its flag set.
	{
		auto more = r.state;
		scripts.additions = {{4, 0}, {4, 3}, {77, 3}};
		scripts.templateMoves = {{4, 20, 9}, {4, 0, 0, script::TemplateMove::What::Movement, 15},
								 {4, 0, 0, script::TemplateMove::What::Facing, 3}};
		PT_CHECK(r.world.place(more, scripts).has_value() && scripts.additions.empty());
		PT_CHECK(more.people.size() == r.state.people.size() + 2);
		const sim::Person &copy = more.people[more.people.size() - 2], &moved = more.people.back();
		PT_CHECK(copy.id == 4 && copy.index == 0 && copy.x == 7 && copy.z == 7 && copy.facing == Facing::Left);
		PT_CHECK(copy.movement == 9);
		PT_CHECK(moved.id == 4 && moved.x == 20 && moved.z == 9 && moved.y == fx(8) && moved.movement == 15);
		PT_CHECK(moved.facing == Facing::Right && more.templates.size() == 3);
		PT_CHECK(sim::load(sim::save(more)) == more);
		auto flagged = r.state;
		PT_CHECK(script::setFlag(scripts, 20, true));
		scripts.additions = {{9, 0}};
		PT_CHECK(r.world.place(flagged, scripts).has_value() && flagged.people == r.state.people);
		PT_CHECK(script::setFlag(scripts, 20, false));
	}
	// 190: the player goes to the zone's tile at once, standing and facing as asked; the new zone's people are placed
	// and the old zone's template moves and warp changes are dropped.
	{
		auto away = r.state;
		away.zone = 0;
		away.templates = {{4, 1, 1}};
		away.warps = {{0, 3}};
		away.talking = 0;
		scripts.warpTo = script::WarpTo{1, 2, 7, 0};
		PT_CHECK(r.world.place(away, scripts).has_value() && !scripts.warpTo);
		PT_CHECK(away.zone == 1 && away.x == 2 && away.z == 7 && away.facing == Facing::Up && away.motion == Motion::Stand);
		PT_CHECK(away.previousZone == 0);
		PT_CHECK(away.people.empty() && away.templates.empty() && away.warps.empty() && !away.talking);
	}
	// 101: the first person present with each id removed goes; an id no one has changes nothing.
	const auto first = r.state.people[0].id;
	const auto count = r.state.people.size();
	scripts.removed = {77, first};
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people.size() == count - 1 && scripts.removed.empty());
	PT_CHECK(std::ranges::none_of(r.state.people, [&](const sim::Person &p) { return p.index == 0; }));
}

void turnsThenWalks() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	r.step(right);
	PT_CHECK(r.state.facing == Facing::Right && r.state.motion == Motion::Turn && r.state.x == 2);
	r.hold(right);
	PT_CHECK(r.state.motion == Motion::Stand && r.state.x == 2);
	// Facing right now: holding right walks one tile.
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Walk && r.state.length > 0);
	const auto start = sim::position(r.state);
	const int length = r.state.length;
	const int frames = r.hold(right);
	PT_CHECK(r.state.x == 3 && r.state.z == 2 && frames == length);
	PT_CHECK(sim::position(r.state)[0] == start[0] + sim::FieldWorld::kTileUnits);
	// Halfway, the drawn position is between the tiles.
	r.step(right);
	for (int k = 0; k < r.state.length / 2; ++k)
		r.step(right);
	const auto mid = sim::position(r.state);
	PT_CHECK(mid[0] > start[0] + sim::FieldWorld::kTileUnits && mid[0] < start[0] + 2 * sim::FieldWorld::kTileUnits);
}

// The animation counter as the harness shows it (tools/harness/character_cycle.py): 1 every other frame walking and
// running, kept standing to a whole half, 4 then 8 turning, 1 every fourth frame bumping, the run's sequence from 16.
void animation() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	std::vector<int> seen;
	const auto keep = [&](FieldInput input, int frames) {
		seen.clear();
		for (int k = 0; k < frames; ++k) {
			r.step(input);
			seen.push_back(r.state.cycle);
		}
	};
	// Standing, the next step deciding: decisions fall on even frames.
	const auto settle = [&] {
		for (int k = 0; k < 64 && (r.state.motion != Motion::Stand || r.state.frames % 2 == 0); ++k)
			r.step({});
	};
	settle();
	keep(down, 6);  // a turn: 0, then 4 on its first odd frame, 8 on the next
	PT_CHECK(r.state.motion == Motion::Stand && (seen == std::vector<int>{0, 4, 4, 8, 8, 8}));
	settle();
	keep(down, 32);  // two walks from 8: 8 a step, wrapping
	PT_CHECK(r.state.z == 4 && seen[0] == 8 && seen[1] == 9 && seen[7] == 12 && seen[14] == 15 && seen[15] == 0 &&
			 seen[16] == 0 && seen[17] == 1 && seen[31] == 8);
	settle();
	PT_CHECK(r.state.cycle == 8);  // standing keeps a whole half
	keep({0, 1, true}, 8);  // a run carries the stride into its sequence: 8 becomes 16 + 8, 4 a step
	PT_CHECK(r.state.motion == Motion::Stand && seen[0] == 24 && seen[1] == 25 && seen[7] == 28);
	keep({0, 1, true}, 8);
	PT_CHECK(r.state.cycle == 16);  // wrapped within the run's sequence
	keep({}, 1);  // stopping a run: the walk's sequence, down to a half
	PT_CHECK(r.state.cycle == 0);
	settle();
	keep({0, 1, true}, 8);
	PT_CHECK(r.state.cycle == 20);
	settle();
	PT_CHECK(r.state.cycle == 20);  // between steps it is kept, until a decision finds no key
	keep({}, 1);
	PT_CHECK(r.state.cycle == 0);
	keep({0, 1, true}, 14);  // a run part way through its second step
	PT_CHECK(r.state.motion == Motion::Run && r.state.cycle == 22);
	for (int k = 0; k < 4 && r.state.motion != Motion::Walk; ++k)
		r.step(down);  // a walk straight after a run: the walk's sequence from its start
	PT_CHECK(r.state.motion == Motion::Walk && r.state.cycle == 0);
	r.hold(down);
	settle();
	r.state.x = 0;
	r.state.z = 2;
	r.state.facing = Facing::Left;  // a bump into the grid's edge: 1 every fourth frame, 8 in all
	const int before = r.state.cycle;
	keep(left, 34);
	PT_CHECK(seen[0] == before && seen[3] == before + 1 && seen[31] == (before + 8) % 16);
}

void runsATile() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.step({1, 0, true});
	PT_CHECK(r.state.motion == Motion::Run);
	r.hold({1, 0, true});
	PT_CHECK(r.state.x == 3);
}

// Without the running shoes B walks (script-commands/300-399.md, Commands 345 and 346).
void walksWithoutShoes() {
	Run r;
	r.scripts.runningShoes = false;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.step({1, 0, true});
	PT_CHECK(r.state.motion == Motion::Walk);
}

// The cases of tools/harness/field_timing.py on open ground, frames counted from the first frame that sees the key (the
// harness's frame 1): the frames on which the tile changes, and on which bumps begin.
std::vector<int> arrivals(FieldState start, const std::vector<std::pair<FieldInput, int>> &keys) {
	Run r;
	r.state = start;
	std::vector<int> out;
	int frame = 0;
	for (const auto &[input, frames] : keys) {
		for (int k = 0; k < frames; ++k, ++frame) {
			const auto x = r.state.x;
			r.step(input);
			if (r.state.x != x)
				out.push_back(frame);
		}
	}
	return out;
}

void matchesTheGame() {
	const FieldState rest{0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	const FieldInput none{}, runRight{1, 0, true};
	PT_CHECK(arrivals(rest, {{right, 39}}) == (std::vector<int>{15, 31}));
	PT_CHECK(arrivals(rest, {{right, 1}, {none, 30}}) == (std::vector<int>{15}));
	FieldState east = rest;
	east.x = 6;
	PT_CHECK(arrivals(east, {{left, 39}}) == (std::vector<int>{21, 37}));
	PT_CHECK(arrivals(east, {{left, 6}, {none, 30}}).empty());
	PT_CHECK(arrivals(east, {{left, 7}, {none, 30}}) == (std::vector<int>{21}));
	PT_CHECK(arrivals(rest, {{runRight, 39}}) == (std::vector<int>{7, 15, 23, 31}));
	PT_CHECK(arrivals(rest, {{right, 19}, {runRight, 30}}) == (std::vector<int>{15, 31, 39, 47}));
	PT_CHECK(arrivals(rest, {{right, 19}, {left, 12}, {none, 20}}) == (std::vector<int>{15, 31}));

	// Into a wall: a bump begins every 34 frames while the key is held.
	Run r;
	r.state = {0, 4, 4, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	std::vector<int> bumps;
	for (int frame = 0; frame < 100; ++frame) {
		const bool before = r.state.motion == Motion::Bump && r.state.frame > 0;
		r.step(right);
		if (r.state.motion == Motion::Bump && r.state.frame == 0 && !before)
			bumps.push_back(frame);
	}
	PT_CHECK(bumps == (std::vector<int>{0, 34, 68}));
}

void blocked() {
	Run r;
	r.state = {0, 4, 4, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Bump);
	r.hold(right);
	PT_CHECK(r.state.x == 4 && r.state.motion == Motion::Stand);
	// Off the grid's edge is blocked too.
	r.state = {0, 0, 0, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.hold(up);
	PT_CHECK(r.state.z == 0);
	r.state.facing = Facing::Left;
	r.hold(left);
	PT_CHECK(r.state.x == 0);
}

// The gym's grid for the count in 0x404B blocks tiles the map leaves open; other zones and counts past 4 have none.
void gymGrid() {
	Run r;
	r.state = {2, 11, 20, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.hold(up);
	PT_CHECK(r.state.z == 20 && r.state.motion == Motion::Stand);
	PT_CHECK(script::setVariable(r.scripts, script::kGymTurnVariable, 1).has_value());
	r.hold(up);
	PT_CHECK(r.state.z == 19);
	r.state.facing = Facing::Right;
	r.hold(right);
	PT_CHECK(r.state.x == 11);
	PT_CHECK(script::setVariable(r.scripts, script::kGymTurnVariable, 0).has_value());
	r.hold(right);
	PT_CHECK(r.state.x == 12);
	PT_CHECK(r.world.gymBlocks(2, 11, 19, 0) == true && r.world.gymBlocks(2, 11, 19, 1) == false);
	PT_CHECK(r.world.gymBlocks(0, 11, 19, 0) == false && r.world.gymBlocks(2, 11, 19, 5) == false);
	PT_CHECK(r.world.gymBlocks(2, 4, 19, 0) == false && r.world.gymBlocks(2, 11, 20, 0) == false);
}

// The walkways' rectangles for the room and rotation block tiles the map leaves open, in any zone.
void walkways() {
	Run r;
	r.state = {0, 11, 18, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.scripts.walkways = script::Walkways{0, 1};
	r.hold(right);
	PT_CHECK(r.state.x == 11);
	r.scripts.walkways->rotation = 0;
	r.hold(right);
	PT_CHECK(r.state.x == 12);
	PT_CHECK(r.world.walkwayBlocks(12, 18, sim::kNoWalkways) == false);
	PT_CHECK(r.world.walkwayBlocks(13, 18, 1) == true && r.world.walkwayBlocks(14, 18, 1) == false);
	PT_CHECK(r.world.walkwayBlocks(30, 30, 0) == true && r.world.walkwayBlocks(30, 30, 2) == false);
	PT_CHECK(r.world.walkwayBlocks(12, 18, 4) == false && r.world.walkwayBlocks(12, 18, 12) == false);
}

// The first entry of a kind gives its number; rows give the first whose variable holds its value, read as operands.
// Zone 5's listed people (field-movement.md, Listed people): those whose condition holds, the first record of an id,
// and the next zone's; then 785 adds one only it puts up and 786 takes one away.
void listedPeople() {
	Run r;
	PT_CHECK(script::setVariable(r.scripts, sim::kProgressVariable, 3).has_value());
	auto p = r.world.people(5, r.scripts);
	PT_CHECK(p.has_value());
	if (!p)
		return;
	std::vector<std::pair<std::uint16_t, std::int32_t>> got;
	for (const sim::Person &q : *p)
		got.emplace_back(q.id, q.x);
	PT_CHECK((got == std::vector<std::pair<std::uint16_t, std::int32_t>>{{128, 4}, {129, 6}, {131, 8}, {133, 40}}));
	PT_CHECK((*p)[1].index == sim::kFirstListedIndex + 2 && (*p)[3].index == sim::kFirstListedIndex + 6);

	r.state.zone = 5;
	r.state.people = *p;
	r.scripts.listedPeople = {{130, false}, {128, false}, {140, false}, {131, true}};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.scripts.listedPeople.empty());
	const auto count = [&](std::uint16_t id) { return std::ranges::count(r.state.people, id, &sim::Person::id); };
	PT_CHECK(count(130) == 1 && count(128) == 1 && count(131) == 0 && count(140) == 0);
	PT_CHECK(r.state.people.back().x == 7 && r.state.people.back().index == sim::kFirstListedIndex + 3);

	// 434 hides id 129 from drawing and 433 shows it again, in order; the person stays, and the state saves it.
	r.scripts.peopleShown = {{129, false}, {133, false}, {133, true}};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.scripts.peopleShown.empty());
	const auto unseen = [&](std::uint16_t id) {
		return std::ranges::find(r.state.people, id, &sim::Person::id)->unseen;
	};
	PT_CHECK(unseen(129) && !unseen(133) && count(129) == 1 && sim::load(sim::save(r.state)) == r.state);

	// 693's tile becomes the escape location, facing down, and is cleared.
	r.scripts.escapePoint = script::EscapePoint{.zone = 266, .x = 762, .z = 714};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.escapePoint);
	PT_CHECK((r.state.escape == sim::Location{266, 762, 714, sim::Facing::Down}));
}

// Overlay 9's table: two zones, the second with a list that ends at once; then damage.
void listedTable() {
	constexpr std::uint32_t base = 0x02000000;
	std::vector<std::uint8_t> code(sim::kListedTable + 0x100);
	const auto put32 = [&](std::size_t at, std::uint32_t v) {
		for (std::size_t i = 0; i < 4; ++i)
			code[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
	};
	const std::size_t list = sim::kListedTable + 0x20, record = sim::kListedTable + 0x40, empty = list + 8;
	put32(sim::kListedTable, 579), put32(sim::kListedTable + 4, base + static_cast<std::uint32_t>(list));
	put32(sim::kListedTable + 8, 580), put32(sim::kListedTable + 12, base + static_cast<std::uint32_t>(empty));
	put32(list, base + static_cast<std::uint32_t>(record));
	code[record] = 2, code[record + 2] = 1;                // kind 2, bit 1
	code[record + 8] = 128, code[record + 10] = 84;        // id 128, look 84
	code[record + 0x20] = 75, code[record + 0x22] = 68;    // tile (75, 68)
	code[record + 0x26] = 0x81;                            // height 0x810000
	auto t = sim::parseListed(code, base);
	PT_CHECK(t && t->size() == 2 && t->at(580).empty() && t->at(579).size() == 1);
	if (t && t->contains(579) && t->at(579).size() == 1) {
		const sim::ListedRecord &r = t->at(579)[0];
		PT_CHECK(r.when == sim::ListedWhen::BitSet && r.value == 1 && r.person.id == 128 && r.person.look == 84);
		PT_CHECK(r.person.x == 75 && r.person.z == 68 && r.person.height == 0x81);
	}
	auto bad = code;
	bad[record] = 9;  // no such kind
	PT_CHECK(!sim::parseListed(bad, base));
	bad = code;
	put32(list, base + static_cast<std::uint32_t>(code.size()) - 4);  // a record past the end
	PT_CHECK(!sim::parseListed(code, base));
	PT_CHECK(!sim::parseListed(std::span(code).first(sim::kListedTable + 4), base));  // the table cut short
}

void levelScripts() {
	Run r;
	using sim::LevelKind;
	constexpr int none = -1, failed = -2;
	auto number = [&](std::uint16_t zone, LevelKind kind) {
		auto n = r.world.levelScript(zone, kind, r.scripts);
		return !n ? failed : *n ? int{**n} : none;
	};
	PT_CHECK(number(0, LevelKind::Entry) == 5);
	PT_CHECK(number(0, LevelKind::Start) == 6);
	PT_CHECK(number(0, LevelKind::Built) == none);
	PT_CHECK(number(1, LevelKind::Entry) == none);
	PT_CHECK(number(2, LevelKind::Entry) == failed);
	// Every variable 0: rows 2 (0x4002 = 0x4003) and 3 hold; the first of them wins.
	PT_CHECK(number(0, LevelKind::Rows) == 8);
	PT_CHECK(script::setVariable(r.scripts, 0x4001, 3).has_value());
	PT_CHECK(number(0, LevelKind::Rows) == 7);
	PT_CHECK(script::setVariable(r.scripts, 0x4001, 1).has_value());
	PT_CHECK(script::setVariable(r.scripts, 0x4003, 2).has_value());
	PT_CHECK(number(0, LevelKind::Rows) == none);
}

// Overlay 8's walkway tables: a synthetic overlay, read; then a pointer outside it and a list past its rectangles.
void walkwayTables() {
	constexpr std::uint32_t base = 0x02249960;
	constexpr std::size_t data = sim::kWalkwayLists + 0x40;  // the props, rectangles and lists go after the tables
	std::vector<std::uint8_t> code(data + 0x200);
	std::size_t next = data;
	for (std::size_t n = 0; n < script::kWalkwayRooms; ++n) {
		test::put32(code, sim::kWalkwayProps + 4 * n, static_cast<std::uint32_t>(base + next));
		for (std::size_t i = 0; i < sim::kWalkwayPropCounts[n]; ++i, next += sim::kWalkwayPropSize) {
			test::put32(code, next, static_cast<std::uint32_t>(458 + n));
			code[next + 4] = static_cast<std::uint8_t>(i);
			code[next + 7] = 9;
		}
		test::put32(code, sim::kWalkwayRects + 4 * n, static_cast<std::uint32_t>(base + next));
		for (std::size_t i = 0; i < 2; ++i, next += sim::kWalkwayRectSize) {
			code[next] = static_cast<std::uint8_t>(10 * n + i);
			code[next + 2] = 2;
			code[next + 3] = 1;
		}
		const std::size_t list = sim::kWalkwayLists + n * sim::kWalkwayListSize;
		test::put32(code, list, 1);
		for (std::size_t r = 0; r < script::kRotations; ++r, ++next) {
			test::put32(code, list + 4 + 4 * r, static_cast<std::uint32_t>(base + next));
			code[next] = static_cast<std::uint8_t>(r % 2);
		}
	}
	auto rooms = sim::parseWalkways(code, base);
	PT_CHECK(rooms.has_value());
	if (rooms) {
		const sim::WalkwayRoom &two = (*rooms)[2];
		PT_CHECK(two.props.size() == 13 && two.props[12] == (sim::WalkwayProp{460, 12, 0, 0, 9}));
		PT_CHECK(two.rects.size() == 2 && two.rects[1] == (sim::WalkwayRect{21, 0, 2, 1}));
		PT_CHECK(two.blocking[3] == std::vector<std::uint8_t>{1});
	}
	std::vector<std::uint8_t> outside = code;
	test::put32(outside, sim::kWalkwayRects + 4, base - 4);
	PT_CHECK(!sim::parseWalkways(outside, base));
	std::vector<std::uint8_t> past = code;
	test::put32(past, sim::kWalkwayLists, 0x1000);
	PT_CHECK(!sim::parseWalkways(past, base));
	PT_CHECK(!sim::parseWalkways(std::span(code).first(sim::kWalkwayLists), base));
	PT_CHECK(!sim::parseWalkways(code, base + 0x10000));
}

void height() {
	Run r;
	r.state = {0, 15, 20, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.hold(right);
	PT_CHECK(r.state.x == 16 && r.state.y == fx(8));
	r.state.facing = Facing::Left;
	r.hold(left);
	PT_CHECK(r.state.x == 15 && r.state.y == 0);
}

void warps() {
	Run r;
	r.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	r.hold(down);
	PT_CHECK(r.state.zone == 1 && r.state.x == 3 && r.state.z == 7 && r.state.y == fx(2));
	// Holds alternate with the pad's frames: each starts on an even frame. The arrival is an exit mat: stepping off and
	// back on does not warp; walking down off it does, even into its wall.
	r.hold(left);
	r.hold(left);
	PT_CHECK(r.state.zone == 1 && r.state.x == 2);
	r.hold(right);
	r.hold(right);
	PT_CHECK(r.state.zone == 1 && r.state.x == 3 && r.state.z == 7);
	r.hold(down);  // a turn
	PT_CHECK(r.state.zone == 1 && r.state.facing == Facing::Down);
	r.step(down);
	PT_CHECK(r.state.zone == 0 && r.state.x == 10 && r.state.z == 10);

	// 645: a warp sent elsewhere leads to its new zone's warp of the same arrival; a change for a warp the zone does not
	// have is dropped; the save holds the changes, and a new zone drops them.
	Run s;
	s.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(s.world.enter(s.state).has_value());
	script::ScriptState scripts;
	scripts.warpChanges = {{0, 1}, {2, 1}, {0, 3}};
	PT_CHECK(s.world.place(s.state, scripts).has_value() && scripts.warpChanges.empty());
	PT_CHECK((s.state.warps == std::vector<script::WarpChange>{{0, 3}}));
	PT_CHECK(sim::load(sim::save(s.state)) == s.state);
	auto bad = s.state;
	bad.warps = {{0, 3}, {0, 2}};
	PT_CHECK(!sim::load(sim::save(bad)).has_value());
	s.hold(down);
	PT_CHECK(s.state.zone == 3 && s.state.x == 40 && s.state.z == 1 && s.state.warps.empty());

	// 394: a moved warp is taken on its new tile and not on its old one; a move of a warp the zone does not have is
	// dropped, a later move of the same warp wins; the save holds the moves, and a new zone drops them.
	Run t;
	t.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(t.world.enter(t.state).has_value());
	scripts.warpMoves = {{0, 4, 4}, {1, 5, 5}, {0, 11, 9}};
	PT_CHECK(t.world.place(t.state, scripts).has_value() && scripts.warpMoves.empty());
	PT_CHECK((t.state.movedWarps == std::vector<script::WarpMove>{{0, 11, 9}}));
	PT_CHECK(sim::load(sim::save(t.state)) == t.state);
	auto twice = t.state;
	twice.movedWarps = {{0, 11, 9}, {0, 2, 2}};
	PT_CHECK(!sim::load(sim::save(twice)).has_value());
	twice.movedWarps = {{8, 11, 9}};
	PT_CHECK(!sim::load(sim::save(twice)).has_value());
	const auto moved = t.state;
	t.hold(down);
	PT_CHECK(t.state.zone == 0 && t.state.x == 10 && t.state.z == 10);
	t.state = moved;
	t.state.facing = Facing::Right;
	t.hold(right);
	PT_CHECK(t.state.zone == 1 && t.state.x == 3 && t.state.z == 7 && t.state.movedWarps.empty());

	// 395: the field keeps a sign's latest tile for the zone; the save holds them; a new zone drops them.
	Run u;
	u.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(u.world.enter(u.state).has_value());
	scripts.signMoves = {{1, 243, 654}, {0, 4, 4}, {1, 243, 650}};
	scripts.warpMoves = {{0, 11, 9}};  // the way to zone 1, as above
	PT_CHECK(u.world.place(u.state, scripts).has_value() && scripts.signMoves.empty());
	PT_CHECK((u.state.movedSigns == std::vector<script::WarpMove>{{1, 243, 650}, {0, 4, 4}}));
	PT_CHECK(sim::load(sim::save(u.state)) == u.state);
	auto signTwice = u.state;
	signTwice.movedSigns = {{1, 2, 2}, {1, 3, 3}};
	PT_CHECK(!sim::load(sim::save(signTwice)).has_value());
	u.state.facing = Facing::Right;
	u.hold(right);
	PT_CHECK(u.state.zone == 1 && u.state.movedSigns.empty());
}

// The pad is read every other frame: a press held only on an odd frame does nothing.
void everyOtherFrame() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 0};
	r.step(left);  // frame 1
	PT_CHECK(r.state.facing == Facing::Right && r.state.motion == Motion::Stand);
	r.step(left);  // frame 2
	PT_CHECK(r.state.facing == Facing::Left && r.state.motion == Motion::Turn);
}

// Movement 0x30: as the player starts a step, the follower steps toward the tile the player leaves, over the same
// frames, facing that way; a turn alone does not move them; they do not block the player, who takes their tile; a
// run is a walk as fast; one two tiles behind takes one step, along x first.
void follower() {
	Run r;
	r.state = {2, 20, 5, 0, Facing::Right, Motion::Stand, 0, 0, 1};  // the pad is read on the next frame
	sim::Person p;
	p.id = 3, p.movement = 0x30, p.x = 19, p.z = 5;
	r.state.people = {p};
	const sim::Person &f = r.state.people[0];
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Walk && f.motion == Motion::Walk && f.facing == Facing::Right &&
			 f.length == r.state.length && f.x == 19);
	r.hold(right);
	PT_CHECK(r.state.x == 21 && f.x == 20 && f.z == 5 && f.motion == Motion::Stand);
	r.hold(down);  // a turn
	PT_CHECK(r.state.facing == Facing::Down && f.x == 20 && f.motion == Motion::Stand);
	r.hold(left);  // a turn
	r.hold(left);  // onto the follower's tile: they take the player's
	PT_CHECK(r.state.x == 20 && f.x == 21 && f.facing == Facing::Right);
	r.hold(FieldInput{-1, 0, true});  // a run
	PT_CHECK(r.state.x == 19 && f.x == 20 && f.facing == Facing::Left);
	r.state.people[0].x = 22, r.state.people[0].z = 6;
	r.hold(left);
	PT_CHECK(r.state.x == 18 && f.x == 21 && f.z == 6);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
}

void zonesByCell() {
	Run r;
	r.state = {2, 31, 5, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	// 108: a kept person walks with the player into the next zone; one let go stays behind.
	script::ScriptState scripts;
	sim::Person a, b;
	a.id = 6, a.x = 30, a.z = 5;
	b.id = 7, b.x = 30, b.z = 6;
	r.state.people = {a, b};
	scripts.keeps = {{6, true}, {7, true}, {7, false}, {8, true}};
	r.world.follow(r.state, scripts);
	PT_CHECK(scripts.keeps.empty() && r.state.people[0].kept && !r.state.people[1].kept);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	const auto before = r.state;
	r.hold(right);
	PT_CHECK(r.state.x == 32 && r.state.zone == 3);
	PT_CHECK(r.state.people.size() == 1 && r.state.people[0].id == 6 && r.state.people[0].kept);
	// A warp places the new zone's people anew, the kept one too.
	r.hold(left);
	r.hold(left);
	PT_CHECK(r.state.zone == 2 && r.state.people.size() == 1);
	r.state = before;
	r.state.zone = 3, r.state.x = 40, r.state.z = 2, r.state.facing = Facing::Up;
	r.hold(up);
	PT_CHECK(r.state.zone == 0 && r.state.people.size() == 3);
}

std::vector<FieldInput> script() {
	std::vector<FieldInput> in;
	for (int k = 0; k < 400; ++k) {
		const int phase = (k / 37) % 5;
		in.push_back(phase == 0 ? right : phase == 1 ? down : phase == 2 ? FieldInput{1, 0, true} : phase == 3 ? up : left);
	}
	return in;
}

void sameAcrossSaveAndReload() {
	const auto inputs = script();
	Run whole;
	whole.state = {0, 1, 1, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	std::vector<std::uint8_t> saved;
	for (std::size_t k = 0; k < inputs.size(); ++k) {
		if (k == 150)
			saved = sim::save(whole.state);
		whole.step(inputs[k]);
	}
	PT_CHECK(whole.state.frames == inputs.size() + 1 && (whole.state.x != 1 || whole.state.z != 1));
	// Loaded from the save, with rules compiled again from the files.
	Run resumed;
	auto loaded = sim::load(saved);
	PT_CHECK(loaded.has_value());
	if (!loaded)
		return;
	resumed.state = *loaded;
	for (std::size_t k = 150; k < inputs.size(); ++k)
		resumed.step(inputs[k]);
	PT_CHECK(resumed.state == whole.state);
}

void ruleErrors() {
	sim::FieldWorld world{std::make_unique<TestSource>()};
	const std::vector<lua::Source> wrong{{"wrong.lua", "function step(state, input) state.x = 5; permission(0, 1) end"}};
	auto f = sim::Field::compile(wrong, world);
	PT_CHECK(f.has_value());
	if (f) {
		const FieldState before{};
		auto r = f->step(before, {});
		PT_CHECK(!r.has_value() && r.error().message.find("permission takes 3 arguments") != std::string::npos);
	}
	const std::vector<lua::Source> missing{{"missing.lua", "function step(state, input) permission(9, 0, 0) end"}};
	auto g = sim::Field::compile(missing, world);
	PT_CHECK(g && !g->step({}, {}).has_value());
	const std::vector<lua::Source> fraction{{"fraction.lua", "function step(state, input) permission(0, 0.5, 0) end"}};
	auto h = sim::Field::compile(fraction, world);
	PT_CHECK(h && !h->step({}, {}).has_value());
}

// 360's search: a door whose tile lies within x - 1 to x + 2 and z to z + 1 of the tile asked, by its model.
void doors() {
	sim::FieldWorld world{std::make_unique<TestSource>()};
	const std::array<std::uint32_t, 1> table{7};
	const auto at = [&](std::int32_t x, std::int32_t z, std::span<const std::uint32_t> models) {
		auto d = world.doorAt(2, x, z, models);
		PT_CHECK(d.has_value());
		return d ? *d : std::nullopt;
	};
	PT_CHECK(at(36, 5, table) == 7);
	PT_CHECK(at(34, 5, table) == 7 && at(37, 5, table) == 7);
	PT_CHECK(!at(33, 5, table) && !at(38, 5, table));
	PT_CHECK(at(36, 4, table) == 7 && !at(36, 6, table) && !at(36, 3, table));
	PT_CHECK(!at(36, 5, std::array<std::uint32_t, 1>{8}));
	PT_CHECK(!world.doorAt(9, 36, 5, table));  // no such zone
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("field_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto source = sim::romFieldSource(*image);
	PT_CHECK(source.has_value());
	if (!source)
		return;
	// The walkways as tools/harness/field_walkways.py walks room 0: from its first prop's tile (3, 8), rotation 0 blocks
	// right and up, 1 left and up, 2 left and down, 3 right and down; the rooms have 3, 6 and 13 props.
	auto walkways = (*source)->walkways();
	PT_CHECK(walkways && (*walkways)[0].props.size() == 3 && (*walkways)[2].props.size() == 13);
	if (walkways) {
		PT_CHECK((*walkways)[0].props[1] == (sim::WalkwayProp{460, 8, 0, 8, 6}));
		sim::FieldWorld world(std::move(*source));
		constexpr std::array<std::array<bool, 4>, script::kRotations> shut{
			{{false, true, true, false}, {true, false, true, false}, {true, false, false, true}, {false, true, false, true}}};
		// Left, right, up and down of (3, 8).
		constexpr std::array<std::array<std::int32_t, 2>, 4> beside{{{2, 8}, {4, 8}, {3, 7}, {3, 9}}};
		for (std::size_t r = 0; r < script::kRotations; ++r) {
			for (std::size_t d = 0; d < beside.size(); ++d) {
				PT_CHECK(world.walkwayBlocks(beside[d][0], beside[d][1], static_cast<std::int64_t>(r)) == shut[r][d]);
			}
		}
		source = sim::romFieldSource(*image);
		if (!source)
			return;
	}
	// The towns as tools/harness/field_fly.py flies to them: rows 1 and 6 open on entry, rows 15, 19 and 20 do not.
	auto towns = (*source)->towns();
	PT_CHECK(towns && towns->size() == sim::kTownCount);
	if (towns && towns->size() == sim::kTownCount) {
		PT_CHECK(((*towns)[0] == sim::Town{411, 116, 886, true, 0}) && ((*towns)[5] == sim::Town{3, 180, 777, true, 7}));
		PT_CHECK(!(*towns)[14].opensOnEntry && !(*towns)[18].opensOnEntry && !(*towns)[19].opensOnEntry);
	}
	sim::FieldWorld world(std::move(*source));
	std::size_t warps = 0, outside = 0, open = 0;
	for (std::uint16_t zone = 0; zone < 593; ++zone) {
		for (std::int64_t w = 0;; ++w) {
			if (!world.warpAt(zone, 0, 0))
				break;
			auto warp = world.warp(zone, w);
			if (!warp)
				break;
			++warps;
			auto p = world.permission(zone, warp->x, warp->z);
			PT_CHECK(p.has_value());
			outside += p && *p == sim::FieldWorld::none;
			open += p && *p != sim::FieldWorld::none && (*p & 0x8000) == 0;
		}
	}
	std::printf("field_test: player's ROM: %zu warps, %zu off their zone's grid, %zu on an open tile\n", warps, outside,
				open);
	PT_CHECK(warps > 1000);
	// Every zone's people can be placed from a new game's script state: their flags and look variables are in range.
	std::size_t placed = 0, failedZones = 0, groundless = 0;
	for (std::uint16_t zone = 0; zone < 593; ++zone) {
		auto p = world.people(zone, script::ScriptState{});
		failedZones += !p;
		placed += p ? p->size() : 0;
		groundless += p ? static_cast<std::size_t>(std::ranges::count(*p, false, &sim::Person::grounded)) : 0;
		if (!p)
			std::fprintf(stderr, "field_test: %s\n", p.error().message.c_str());
	}
	std::printf("field_test: player's ROM: %zu people placed in a new game, %zu with no ground\n", placed, groundless);
	PT_CHECK(failedZones == 0 && placed > 1000);
	// Zone 579 with 0x4055 at 0 puts up its listed 128-130 at their tiles, facing up, and zone 580's 135-143, but not
	// 131-133, which only 785 adds (tools/harness/field_listed_people.py).
	auto distortion = world.people(579, script::ScriptState{});
	PT_CHECK(distortion.has_value());
	if (distortion) {
		std::vector<std::uint16_t> ids;
		for (const sim::Person &q : *distortion)
			ids.push_back(q.id);
		PT_CHECK((ids == std::vector<std::uint16_t>{128, 129, 130, 135, 136, 137, 138, 139, 140, 141, 142, 143}));
		const sim::Person &first = distortion->front();
		PT_CHECK(first.x == 75 && first.z == 68 && first.facing == Facing::Up);
	}
	// Talking to the rival's mother (zone 412, at (4, 6)) from below starts script file 1053, entry 0, as the
	// harness shows (game-scripts.md).
	FieldState house{412, 4, 7, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(world.enter(house).has_value());
	script::ScriptState scripts;
	auto scriptArchive = sim::scriptFiles(*image);
	PT_CHECK(scriptArchive.has_value());
	if (scriptArchive) {
		auto talked = world.talk(house, scripts, *scriptArchive);
		PT_CHECK(talked && *talked && house.talking.has_value());
		PT_CHECK(scripts.contexts.size() == 1 && scripts.contexts[0].file == 1053 && scripts.contexts[0].entry == 0);
	}
	// Walk about from the first warp of zone 3's grid; every step must run.
	auto f = sim::Field::load(rulesFolder(), world);
	PT_CHECK(f.has_value());
	auto first = world.warp(3, 0);
	if (!f || !first)
		return;
	FieldState s{3, first->x, first->z, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	std::size_t failed = 0;
	for (const FieldInput &in : script()) {
		auto next = f->step(s, in);
		failed += !next;
		if (next)
			s = *next;
	}
	PT_CHECK(failed == 0);
	// Up the Eterna Gym from (11, 21), as tools/harness/script_gym.py's runs walk it: with no turn the player stops at
	// z 19, with one at z 12.
	for (const auto &[turns, stop] : {std::pair{0, 19}, {1, 12}}) {
		script::ScriptState gym;
		PT_CHECK(script::setVariable(gym, script::kGymTurnVariable, static_cast<std::uint16_t>(turns)).has_value());
		FieldState g{sim::kGymZone, 11, 21, 0, Facing::Up, Motion::Stand, 0, 0, 1};
		PT_CHECK(world.enter(g, gym).has_value());
		constexpr int kWalkFrames = 400;
		for (int frame = 0; frame < kWalkFrames; ++frame) {
			auto next = f->step(g, up, gym);
			PT_CHECK(next.has_value());
			if (!next)
				break;
			g = *next;
		}
		PT_CHECK(g.x == 11 && g.z == stop);
	}
	// The Pastoria Gym at level 1, as tools/harness/field_water.py's runs walk it: up from the door the player comes
	// down to the water's 32.0 at z 37 and keeps it across the 0x57 tiles to z 26; from 32.0 at (13, 36) a 0x57 tile
	// is entered, from 0 or 64.0 not; from 0 at (13, 22) a 0x56 tile is entered, from 32.0 not.
	{
		constexpr std::uint16_t kPastoriaGym = 122;
		constexpr std::int32_t kLevel = 0x20000;
		script::ScriptState pastoria;
		pastoria.waterLevel = 1;
		const auto walked = [&](std::int32_t x, std::int32_t z, std::optional<std::int32_t> y, int tiles) {
			FieldState p{kPastoriaGym, x, z, 0, Facing::Up, Motion::Stand, 0, 0, 1};
			std::vector<FieldState> trail;
			if (!world.enter(p, pastoria)) {
				return trail;
			}
			if (y) {
				p.y = *y;
			}
			trail.push_back(p);
			constexpr int kStepFrames = 40;
			for (int frame = 0; frame < tiles * kStepFrames; ++frame) {
				auto next = f->step(p, up, pastoria);
				if (!next) {
					return std::vector<FieldState>{};
				}
				const bool moved = next->z != p.z;
				p = *next;
				if (moved) {
					trail.push_back(p);
					if (trail.size() > static_cast<std::size_t>(tiles)) {
						break;
					}
				}
			}
			if (trail.size() == 1) {
				trail.push_back(p);
			}
			return trail;
		};
		const auto door = walked(13, 42, std::nullopt, 16);
		PT_CHECK(door.size() == 17 && door[1].y == 2 * kLevel && door.back().z == 26);
		PT_CHECK(std::ranges::all_of(door.begin() + 5, door.end(), [&](const FieldState &t) { return t.y == kLevel; }));
		const auto ended = [&](std::int32_t x, std::int32_t z, std::optional<std::int32_t> y) {
			const auto t = walked(x, z, y, 1);
			return t.empty() ? std::pair{-1, -1} : std::pair{t.back().z, t.back().y};
		};
		PT_CHECK((ended(13, 36, kLevel) == std::pair{35, kLevel}) && (ended(13, 36, 0) == std::pair{36, 0}));
		PT_CHECK((ended(13, 36, 2 * kLevel) == std::pair{36, 2 * kLevel}));
		PT_CHECK((ended(13, 22, 0) == std::pair{21, 0}) && (ended(13, 22, kLevel) == std::pair{22, kLevel}));
		// 368's switches, as tools/harness/script_water_switch.py stands on them: 0xF1 on (9, 14), 0xEF on (3, 6).
		const auto switchOn = [&](std::int32_t x, std::int32_t z) {
			auto found = world.propOn(kPastoriaGym, x, z, script::kWaterSwitches);
			return found ? *found : std::optional<std::uint16_t>{0xFFFF};
		};
		PT_CHECK(switchOn(9, 14) == 0xF1 && switchOn(3, 6) == 0xEF && !switchOn(9, 15));
	}
}

}  // namespace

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
}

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
	// Entering another zone ends Strength at the next place().
	r.state.arrived = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.state.arrived);
	PT_CHECK(!*script::flag(r.scripts, sim::strengthFlag));
	// 606's rounds stay in the zone they started in and end on entering another (script-commands/600-699.md, Commands 606
	// and 607).
	for (const std::uint16_t started : {r.state.zone, static_cast<std::uint16_t>(r.state.zone + 1)}) {
		r.scripts.propRounds = script::PropRounds{40, false, started};
		r.state.arrived = true;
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
	r.state.arrived = true;
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && towns().empty());
	r.state.zone = 0;
	r.state.arrived = true;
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
// kFirstListedIndex (zone 5 lists 6 records and zone 6's one); none past either.
void talkEvents() {
	Run r;
	const auto e = r.world.talkEvent(0, 0);
	PT_CHECK(e && e->kind == 3 && e->script == 1);
	const auto listed = r.world.talkEvent(5, sim::kFirstListedIndex);
	PT_CHECK(listed && listed->kind == 7 && listed->id == 128);
	PT_CHECK(!r.world.talkEvent(0, 3) && !r.world.talkEvent(5, sim::kFirstListedIndex + 7));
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

int main() {
	talkEvents();
	triggers();
	liftRides();
	partyUses();
	strength();
	weather();
	climbing();
	waterfall();
	facingTiles();
	surfing();
	bike();
	bicycle();
	ledges();
	bikeBlocked();
	narrowBridge();
	slopes();
	doors();
	saveAndLoad();
	turnsThenWalks();
	runsATile();
	walksWithoutShoes();
	animation();
	matchesTheGame();
	blocked();
	gymGrid();
	walkways();
	walkwayTables();
	levelScripts();
	listedPeople();
	listedTable();
	height();
	warps();
	people();
	talking();
	settlesTheTalker();
	scriptedMovement();
	zonesByCell();
	follower();
	everyOtherFrame();
	sameAcrossSaveAndReload();
	ruleErrors();
	playersRom();
	return test::finish("field_test");
}
