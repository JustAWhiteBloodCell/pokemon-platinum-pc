#pragma once

// The small world field_test builds and its helpers (field_test.cpp and the field_test_*.cpp files).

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
inline std::shared_ptr<const formats::Block> block(std::vector<std::pair<int, int>> walls, std::int32_t left, std::int32_t right) {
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

// Zone 0 on grid 0, with a wall at (5, 4) and a warp at (10, 10) to zone 1, on a warp tile (behaviour 0x6E): a warp on a
// plain tile is not taken. Zone 1 on grid 1, with a warp back at
// (3, 7) on an exit mat. Zones 2 and 3 share grid 2, two blocks wide, by its zone plane. Zone 0 has three people:
// one at (7, 7) facing left on the ground, one at (12, 3) facing a value past right, given a height of 3, and one at
// (2, 2) placed only while flag 20 is clear, whose look (101) names variable 0x4020.
class TestSource final : public sim::FieldSource {
public:
	static constexpr std::uint16_t kWarpTile = 0x006E;  // one of the ROM's warp tiles (field-movement.md, Warps)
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
			// Warp tiles: the warp's, a blocked door (0x69) as Valley Windworks', and (11, 9), where the tests' 394 moves it.
			b->permissions[10 * 32 + 10] = 0x8069;
			b->permissions[9 * 32 + 11] = kWarpTile;
			// A counter (behaviour 0x80, blocked) at (7, 6), between person 0 and (7, 5).
			b->permissions[6 * 32 + 7] = 0x8080;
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
			// A bridge over water (0x73) at (4, 23) and (5, 23), its ends at (3, 23) and (6, 23).
			for (std::size_t x = 3; x <= 6; ++x)
				b->permissions[23 * 32 + x] = x == 3 || x == 6 ? 0x0070 : 0x0073;
			// Ice (0x20) at (20, 30)-(24, 30), a wall at (25, 30); deep snow 0xA3, 0xA2 and 0xA1 at (2, 30)-(4, 30).
			for (std::size_t x = 20; x <= 24; ++x)
				b->permissions[30 * 32 + x] = 0x0020;
			b->permissions[30 * 32 + 25] = 0x8000;
			b->permissions[30 * 32 + 2] = 0x00A3;
			b->permissions[30 * 32 + 3] = 0x00A2;
			b->permissions[30 * 32 + 4] = 0x00A1;
			// Deep mud (0xA5) at (3, 24) and (4, 24).
			b->permissions[24 * 32 + 3] = b->permissions[24 * 32 + 4] = 0x00A5;
			// Push tiles: right (0x40) at (24, 18), up (0x42) at (28, 18), a wall at (28, 15).
			b->permissions[18 * 32 + 24] = 0x0040;
			b->permissions[18 * 32 + 28] = 0x0042;
			b->permissions[15 * 32 + 28] = 0x8000;
			// A wall on a tile's west side (0x31) at (27, 20).
			b->permissions[20 * 32 + 27] = 0x0031;
			// The Cycling Road's slope tiles (0x71) at (26, 2)-(26, 4).
			for (std::size_t z = 2; z <= 4; ++z)
				b->permissions[z * 32 + 26] = 0x0071;
			// Furniture: the PC (0x83) at (18, 13), a bookshelf-like 0xE0 at (20, 13), the TV (0x86) at (22, 13), the bike
			// tile (0xDB) at (24, 13).
			b->permissions[13 * 32 + 18] = 0x8083;
			b->permissions[13 * 32 + 20] = 0x80E0;
			b->permissions[13 * 32 + 22] = 0x8086;
			b->permissions[13 * 32 + 24] = 0x00DB;
			// A wall of three for facing up at (30, 8)-(30, 10).
			for (std::size_t z = 8; z <= 10; ++z)
				b->permissions[z * 32 + 30] = 0x004B;
			return sim::FieldGrid{1, 1, {}, {b}};
		}
		if (number == 1) {
			// The warp back stands on an exit mat with a wall below, as in the game's rooms.
			auto b = std::make_shared<formats::Block>(*block({{3, 8}}, fx(2), fx(2)));
			b->permissions[7 * 32 + 3] = 0x0065;
			// Two more warps back: a side exit taken going right (0x62) at (5, 7), a lower exit (0x6F) at (7, 7).
			b->permissions[7 * 32 + 5] = 0x0062;
			b->permissions[7 * 32 + 7] = 0x006F;
			return sim::FieldGrid{1, 1, {}, {b}};
		}
		// For trainer sight: a wall at (5, 28), behaviour 0xFF at (7, 28) and a south wall (0x33) at (9, 28).
		auto open = std::make_shared<formats::Block>(*block({{5, 28}}, 0, 0));
		open->permissions[28 * 32 + 7] = 0x00FF;
		open->permissions[28 * 32 + 9] = 0x0033;
		// The right block holds a door, model 7, on its tile (4, 5): tile (36, 5) of the grid.
		auto door = std::make_shared<formats::Block>(*open);
		door->placements.push_back({7, {(4 * 16 + 8 - 256) << 12, 0, (5 * 16 + 8 - 256) << 12}, 0});
		door->permissions[1 * 32 + 8] = kWarpTile;  // zone 3's warp, at the grid's (40, 1)
		return sim::FieldGrid{2, 1, {2, 3}, {open, door}};
	}
	Result<std::vector<formats::Warp>> warps(std::uint16_t zone) override {
		if (zone == 0)
			return std::vector<formats::Warp>{{10, 10, 1, 0}};
		if (zone == 1)
			return std::vector<formats::Warp>{{3, 7, 0, 0}, {5, 7, 0, 0}, {7, 7, 0, 0}};
		if (zone == 3)
			return std::vector<formats::Warp>{{40, 1, 0, 0}};
		return std::vector<formats::Warp>{};
	}
	// Zone 4's people, for trainer sight (field_test_sight.cpp), by index: a trainer looking down, range 4 (trainer 6);
	// one looking all ways, range 3 (11); a double trainer looking right, range 3, and its partner (21); someone who
	// is no trainer; a trainer of the second range of scripts looking left, range 2 (4); and a person who sees with a
	// script that names no trainer. The tests place them.
	static std::vector<formats::Person> sightPeople() {
		std::vector<formats::Person> v(7);
		const std::array<std::array<std::uint16_t, 4>, 7> rows{{{1, 3005, 4, 1}, {2, 3010, 3, 1}, {1, 3020, 3, 3},
			{1, 3020, 3, 0}, {0, 1, 0, 1}, {1, 5003, 2, 2}, {1, 7, 1, 1}}};  // kind, script, range, facing
		for (std::size_t n = 0; n < v.size(); ++n) {
			v[n].id = static_cast<std::uint16_t>(n), v[n].look = 1, v[n].kind = rows[n][0], v[n].script = rows[n][1];
			v[n].parameter = rows[n][2], v[n].facing = rows[n][3];
		}
		return v;
	}
	Result<std::vector<formats::Person>> people(std::uint16_t zone) override {
		if (zone > 6)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		if (zone == 4)
			return sightPeople();
		if (zone != 0)
			return std::vector<formats::Person>{};
		formats::Person a, b;
		a.id = 4, a.look = 5, a.movement = 9, a.facing = 2, a.x = 7, a.z = 7, a.height = 9, a.script = 1;
		a.kind = 3;
		b.id = 1, b.look = 6, b.movement = 12, b.flag = 21, b.facing = 4, b.x = 12, b.z = 3, b.height = 3;
		formats::Person c;
		c.id = 9, c.look = 101, c.flag = 20, c.x = 2, c.z = 2, c.script = formats::Person::noScript;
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
	// Zone 0's signs: script 5 on (26, 13), read facing up (word 0); a hidden item, script 8000, on (28, 13) (kind 2,
	// word 4); script 5 on (30, 13), read from the sides (word 5); one of kind 1 on
	// (24, 15). The hidden item gives three of item 41.
	Result<std::vector<formats::Sign>> signs(std::uint16_t zone) override {
		if (zone != 0)
			return std::vector<formats::Sign>{};
		return std::vector<formats::Sign>{{5, 0, 26, 13, 0}, {8000, 2, 28, 13, 4}, {5, 0, 30, 13, 5}, {5, 1, 24, 15, 0}};
	}
	Result<std::vector<sim::HiddenItem>> hiddenItems() override { return std::vector<sim::HiddenItem>{{41, 3, 0}}; }
	Result<formats::ScriptRef> zoneScripts(std::uint16_t zone) override {
		if (zone > 3)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		return formats::ScriptRef{0, 3, 0};
	}
	Result<std::uint8_t> weather(std::uint16_t zone, std::uint16_t day) override {
		if (zone > 3)
			return std::unexpected(rom::Error{"no zone " + std::to_string(zone)});
		if (zone == 3)  // follows the calendar: snow on its row 59, 29 February
			return static_cast<std::uint8_t>(day == 59 ? 6 : 0);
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
	// Zone 5's listed people, then zone 6's, the zone below, which zone 5 puts up too; no other zone has a list.
	// In zone 5 (grid 2), the wall tile (5, 28) is a pit (value 17) and the 0xFF tile (7, 28) a hole a boulder falls
	// through.
	Result<std::vector<sim::Hole>> holes(std::uint16_t zone) override {
		if (zone != 5)
			return std::vector<sim::Hole>{};
		return std::vector<sim::Hole>{{5, 5, 28, sim::kPitValue}, {5, 7, 28, 0xFFFFFFFF}, {5, 9, 28, 8}};
	}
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
				record(ListedWhen::BitSet, 1, 131, 8), record(ListedWhen::BitSet, 3, 132, 9),
				record(ListedWhen::ProgressIs, 4, 133, 10)};
		if (zone == 6)
			return std::vector<sim::ListedRecord>{record(ListedWhen::Always, 0, 133, 40)};
		return std::vector<sim::ListedRecord>{};
	}
	Result<std::optional<std::uint16_t>> zoneBelow(std::uint16_t zone) override {
		return zone == 5 ? std::optional<std::uint16_t>{6} : std::nullopt;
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

inline script::Files talkFiles() {
	return [](std::uint16_t n) -> rom::Result<rom::Bytes> {
		if (n != 0)
			return std::unexpected(rom::Error{"no such file"});
		return rom::Bytes(talkScript);
	};
}

// A script file of `entries` entries that each only end.
inline std::vector<std::uint8_t> endingScripts(std::size_t entries) {
	const std::size_t code = entries * 4 + 2;
	std::vector<std::uint8_t> file;
	for (std::size_t i = 0; i < entries; ++i) {
		const auto offset = static_cast<std::uint32_t>(code - (i * 4 + 4));
		for (unsigned k = 0; k < 4; ++k)
			file.push_back(static_cast<std::uint8_t>(offset >> 8 * k));
	}
	file.insert(file.end(), {0x13, 0xFD, 2, 0});
	return file;
}

// File 409 of the field moves' scripts: sixteen entries that each only end.
const std::vector<std::uint8_t> fieldMoveScripts = endingScripts(16);

// Any file number: 32 entries that each only end, enough for the furniture's scripts (2030 is entry 30 of its file).
const std::vector<std::uint8_t> furnitureScripts = endingScripts(32);
inline script::Files endingFiles() {
	return [](std::uint16_t) -> rom::Result<rom::Bytes> { return rom::Bytes(furnitureScripts); };
}

inline script::Files fieldMoveFiles() {
	return [](std::uint16_t n) -> rom::Result<rom::Bytes> {
		if (n != 409)
			return std::unexpected(rom::Error{"no such file"});
		return rom::Bytes(fieldMoveScripts);
	};
}

inline std::string rulesFolder() { return std::string(PT_SOURCE_DIR) + "/scripts/field"; }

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

// The keys of the reload and ROM walks: right, down, a run right, up and left, 37 frames each, 400 frames.
inline std::vector<FieldInput> walkKeys() {
	std::vector<FieldInput> in;
	for (int k = 0; k < 400; ++k) {
		const int phase = (k / 37) % 5;
		in.push_back(phase == 0 ? right : phase == 1 ? down : phase == 2 ? FieldInput{1, 0, true} : phase == 3 ? up : left);
	}
	return in;
}

}  // namespace
