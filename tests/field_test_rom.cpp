// With PT_ROM set, the ROM's warps against their grids and a walk on a real zone (field_test.cpp runs them).

#include <format>
#include <map>
#include <set>
#include <utility>

#include "field_test_parts.h"
#include "sim/field_holes.h"
#include "sim/honey.h"

namespace {

void honeyTrees(sim::FieldWorld &world, const sim::honey::Zones &zones, const rom::Image &image) {
	constexpr std::int32_t kBlock = 32, kBlocks = 30;
	constexpr std::array kTree{sim::honey::kTreeModel};
	auto files = sim::scriptFiles(image);
	PT_CHECK(files.has_value());
	if (!files)
		return;
	for (const std::uint16_t zone : zones) {
		std::set<std::pair<std::int32_t, std::int32_t>> found;
		for (std::int32_t bz = 0; bz < kBlocks; ++bz) {
			for (std::int32_t bx = 0; bx < kBlocks; ++bx) {
				auto prop = world.propNear(zone, bx * kBlock, bz * kBlock, kTree);
				if (!prop || !*prop)
					continue;
				auto of = world.zoneAt(zone, (*prop)->x, (*prop)->z);
				if (of && *of == zone)
					found.emplace((*prop)->x, (*prop)->z);
			}
		}
		std::printf("field_test: honey tree of zone %d:", zone);
		for (const auto &[x, z] : found) {
			for (std::int32_t dx = -2; dx <= 1; ++dx) {
				FieldState before{zone, x + dx, z + 1, 0, Facing::Up, Motion::Stand, 0, 0, 1};
				script::ScriptState scripts;
				auto talked = world.talk(before, scripts, *files);
				const bool trunk = dx == -1 || dx == 0;
				PT_CHECK(talked && *talked == trunk && (!trunk || scripts.number == sim::honey::kTreeScript));
			}
		}
		PT_CHECK(found.size() == 1);
	}
}

}  // namespace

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
	// The walkways as tools/harness/field_walkways.py walks room 0: from its first prop's tile (3, 8), rotation 0
	// blocks right and up, 1 left and up, 2 left and down, 3 right and down; the rooms have 3, 6 and 13 props.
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
	// The zones that follow the calendar, on rows tools/harness/weather_calendar.py warps to them on.
	struct Dated {
		std::uint16_t zone, day;
		std::uint8_t weather;
	};
	for (const auto &[zone, day, weather] : {Dated{371, 62, 3}, {371, 63, 2}, {373, 72, 2}, {373, 105, 1}, {383, 254, 7},
											 {383, 255, 6}, {340, 219, 5}, {340, 220, 6}, {165, 74, 11}, {165, 75, 5}}) {
		PT_CHECK((*source)->weather(zone, day) == weather);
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
	std::size_t placed = 0, failedZones = 0, groundless = 0, listedGroundless = 0;
	for (std::uint16_t zone = 0; zone < 593; ++zone) {
		auto p = world.people(zone, script::ScriptState{});
		failedZones += !p;
		placed += p ? p->size() : 0;
		groundless += p ? static_cast<std::size_t>(std::ranges::count(*p, false, &sim::Person::grounded)) : 0;
		listedGroundless += p ? static_cast<std::size_t>(std::ranges::count_if(*p, [](const sim::Person &q) {
			return !q.grounded && q.index >= sim::kFirstListedIndex;
		})) : 0;
		if (!p)
			std::fprintf(stderr, "field_test: %s\n", p.error().message.c_str());
	}
	std::printf("field_test: player's ROM: %zu people placed in a new game, %zu with no ground\n", placed, groundless);
	PT_CHECK(failedZones == 0 && placed > 1000);
	// Two have none: zone 56's person 0 and zone 100's, as in the game (tools/harness/field_no_ground.py); the
	// Distortion World's listed people count as grounded.
	PT_CHECK(groundless == 2 && listedGroundless == 0);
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
		// Its record's (75, 68) of the shared space, less 579's origin (57, 34) (distortion-world.md, tw_arc).
		PT_CHECK(first.x == 75 - 57 && first.z == 68 - 34 && first.facing == Facing::Up);
	}
	// The progress word starts again on the way in from Spear Pillar, by flag 0x9AD; not between the world's own zones
	// (tools/harness/distortion_second_entry.py).
	constexpr std::uint16_t kSpearPillar = 221, kFirst = 573, kSecond = 574;
	constexpr std::uint32_t kSunkWord = 0xFC38;
	const auto wordOn = [&](std::uint16_t from, bool filled) {
		script::ScriptState scripts;
		PT_CHECK(script::setFlag(scripts, sim::kAllFilledFlag, filled).has_value());
		FieldState s{kFirst, 33, 30, 0, Facing::Down, Motion::Stand, 0, 0, 1};
		s.previousZone = from;
		s.arrived = sim::Arrival::Warped;
		s.distortion = kSunkWord;
		PT_CHECK(world.enter(s, scripts).has_value());
		return s.distortion;
	};
	PT_CHECK(wordOn(kSpearPillar, false) == sim::kDistortionBits);
	PT_CHECK(wordOn(kSpearPillar, true) == sim::kFilledDistortionBits);
	PT_CHECK(wordOn(kSecond, true) == kSunkWord);
	// Overlay 9's holes: three pits in zone 579 and eleven holes in zone 580, the first a fill hole of bit 6.
	// The table's tiles are the shared space's; holeAt takes the zone grid's (origins (57, 34) and (56, 38)).
	auto pit = world.holeAt(579, 76 - 57, 68 - 34), fill = world.holeAt(580, 68 - 56, 67 - 38),
		 plain = world.holeAt(579, 75 - 57, 68 - 34);
	PT_CHECK(pit && *pit == sim::kPitValue && fill && *fill == 6 && plain && !*plain);
	// Each honey tree's zone has its prop, and A facing up at its two tiles starts script 2008, as in the game
	// (tools/harness/honey_talk.py).
	if (auto trees = sim::honey::readTables(*image)) {
		honeyTrees(world, trees->zones, *image);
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
	for (const FieldInput &in : walkKeys()) {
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

// The Snowpoint Gym from the door to its leader, press by press, as tools/harness/field_snowballs.py walks it in the
// game: where each press ends and how many snowballs are left.
void snowpointGym() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr)
		return;
	auto image = rom::Image::load(path);
	auto source = image ? sim::romFieldSource(*image) : std::unexpected(image.error());
	PT_CHECK(source.has_value());
	if (!source)
		return;
	sim::FieldWorld world(std::move(*source));
	auto f = sim::Field::load(rulesFolder(), world);
	constexpr std::uint16_t kSnowpointGym = 167;
	const script::ScriptState scripts;
	FieldState s{kSnowpointGym, 11, 27, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(f && world.enter(s, scripts));
	if (!f)
		return;
	struct Press {
		Facing way;
		std::int32_t x, z;
		int snowballs;
	};
	using enum Facing;
	constexpr Press kRoute[] = {
		{Up, 11, 26, 19}, {Left, 11, 26, 19}, {Left, 10, 26, 19}, {Left, 1, 26, 19}, {Up, 1, 26, 19}, {Up, 1, 8, 19},
		{Up, 1, 3, 19}, {Right, 1, 3, 19}, {Right, 5, 3, 19}, {Down, 5, 3, 19}, {Down, 5, 11, 19},
		{Right, 5, 11, 19}, {Right, 16, 11, 18}, {Left, 16, 11, 18}, {Left, 7, 11, 18}, {Down, 7, 11, 18},
		{Down, 7, 14, 18}, {Right, 7, 14, 18}, {Right, 13, 14, 17}, {Right, 15, 14, 17}, {Down, 15, 14, 17},
		{Down, 15, 16, 17}, {Left, 15, 16, 17}, {Left, 9, 16, 16}, {Left, 7, 16, 16}, {Down, 7, 16, 16},
		{Down, 7, 19, 16}, {Left, 7, 19, 16}, {Left, 6, 19, 16}, {Left, 4, 19, 16}, {Down, 4, 19, 16},
		{Down, 4, 22, 16}, {Left, 4, 22, 16}, {Left, 3, 22, 16}, {Left, 2, 22, 16}, {Left, 1, 22, 16},
		{Up, 1, 22, 16}, {Up, 1, 8, 16}, {Right, 1, 8, 16}, {Right, 19, 8, 11}, {Left, 19, 8, 11}, {Left, 4, 8, 11},
		{Down, 4, 8, 11}, {Down, 4, 22, 11}, {Right, 4, 22, 11}, {Right, 11, 22, 11}, {Up, 11, 22, 11},
		{Up, 11, 20, 11}, {Up, 11, 17, 11}, {Up, 11, 13, 11}, {Up, 11, 10, 11}, {Up, 11, 7, 11}, {Up, 11, 5, 11},
		{Up, 11, 4, 11}};
	constexpr int kHeld = 4, kStill = 4, kLongest = 1500;
	for (const Press &press : kRoute) {
		const FieldInput pad = press.way == Up ? up : press.way == Down ? down : press.way == Left ? left : right;
		int still = 0;
		for (int frame = 0; frame < kLongest && still < kStill; ++frame) {
			auto next = f->step(s, frame < kHeld ? pad : FieldInput{}, scripts);
			PT_CHECK(next.has_value());
			if (!next)
				return;
			s = *next;
			still = frame >= kHeld && s.motion == Motion::Stand && !s.sliding ? still + 1 : 0;
		}
		const auto snowballs = std::ranges::count(s.people, sim::kSnowballLook, &sim::Person::look);
		PT_CHECK(s.x == press.x && s.z == press.z && snowballs == press.snowballs);
	}
}

// People stand at their event's height, in tiles (tools/harness/person_heights.py): the Canalave Gym's leader on its top
// floor, where he can be talked to and from the floors below cannot.
void raisedPeople() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr)
		return;
	auto image = rom::Image::load(path);
	auto source = image ? sim::romFieldSource(*image) : std::unexpected(image.error());
	auto files = image ? sim::scriptFiles(*image) : std::unexpected(image.error());
	PT_CHECK(source.has_value() && files.has_value());
	if (!source || !files)
		return;
	constexpr std::int32_t kTile = 0x10000;  // of a height
	constexpr std::uint16_t kCanalaveGym = 35, kLeader = 4;
	constexpr std::int32_t kTop = 30, kMiddle = 20, kLow = 10;
	sim::FieldWorld world(std::move(*source));
	for (const std::int32_t floor : {kLow, kMiddle, kTop}) {
		FieldState s{kCanalaveGym, 16, 4, floor * kTile, Facing::Up, Motion::Stand, 0, 0, 1};
		script::ScriptState scripts;
		PT_CHECK(world.enter(s, scripts).has_value());
		s.y = floor * kTile;
		const auto leader = std::ranges::find(s.people, kLeader, &sim::Person::id);
		PT_CHECK(leader != s.people.end() && leader->x == 16 && leader->z == 3 && leader->y == kTop * kTile);
		auto talked = world.talk(s, scripts, *files);
		PT_CHECK(talked && *talked == (floor == kTop));
	}
}

// Tiles with several warps (tools/harness/warp_shared_tile.py: zone 334's (80, 843) leads to zone 311, and to 312 once its
// entry script has moved warps 0 and 1 away). On every such tile of the ROM that a press from beside it, or off it, takes,
// the first warp answers, and with the ones before it moved away each later one does.
void sharedWarpTiles() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr)
		return;
	auto image = rom::Image::load(path);
	auto source = image ? sim::romFieldSource(*image) : std::unexpected(image.error());
	PT_CHECK(source.has_value());
	if (!source)
		return;
	sim::FieldWorld world(std::move(*source));
	auto field = sim::Field::load(rulesFolder(), world);
	PT_CHECK(field.has_value());
	if (!field)
		return;
	struct Way {
		FieldInput pad;
		Facing facing;
		std::int32_t dx, dz;
	};
	const std::array ways{Way{up, Facing::Up, 0, -1}, Way{down, Facing::Down, 0, 1}, Way{left, Facing::Left, -1, 0},
						  Way{right, Facing::Right, 1, 0}};
	// Where a press `way` from the tile leads with the first `gone` warps of the tile moved away; none if to no other zone.
	const auto leads = [&](std::uint16_t zone, std::int32_t x, std::int32_t z, const Way &way,
						   std::span<const std::uint16_t> gone) -> std::optional<std::uint16_t> {
		constexpr int kWalkFrames = 100;
		FieldState s{zone, x, z, 0, way.facing, Motion::Stand, 0, 0, 1};
		if (!world.enter(s)) {
			return std::nullopt;
		}
		s.people.clear();
		for (const std::uint16_t w : gone) {
			s.movedWarps.push_back({w, 0, 0});
		}
		for (int frame = 0; frame < kWalkFrames; ++frame) {
			auto next = field->step(s, way.pad);
			if (!next) {
				return std::nullopt;
			}
			s = *next;
			if (s.zone != zone) {
				return s.zone;
			}
		}
		return std::nullopt;
	};
	constexpr std::uint16_t kZones = 593;
	int tiles = 0, taken = 0;
	for (std::uint16_t zone = 0; zone < kZones; ++zone) {
		std::map<std::array<std::int32_t, 2>, std::vector<std::uint16_t>> on;
		for (std::int64_t w = 0; auto warp = world.warp(zone, w); ++w) {
			on[{warp->x, warp->z}].push_back(static_cast<std::uint16_t>(w));
		}
		for (const auto &[at, warps] : on) {
			if (warps.size() < 2) {
				continue;
			}
			++tiles;
			std::vector<std::uint16_t> zones;
			for (const std::uint16_t w : warps) {
				zones.push_back(world.warp(zone, w)->zone);
			}
			std::string line = std::format("zone {} ({}, {})", zone, at[0], at[1]);
			bool any = false;
			for (std::size_t w = 0; w < ways.size() * 2 && !any; ++w) {
				const Way &way = ways[w % ways.size()];
				const bool onto = w < ways.size();
				const std::int32_t x = at[0] - (onto ? way.dx : 0), z = at[1] - (onto ? way.dz : 0);
				if (leads(zone, x, z, way, {}) != zones[0]) {
					continue;
				}
				any = true;
				for (std::size_t gone = 0; gone < warps.size(); ++gone) {
					const auto to = leads(zone, x, z, way, std::span(warps).first(gone));
					line += std::format(" {}", to.value_or(0));
					PT_CHECK(to == zones[gone]);
				}
				PT_CHECK(leads(zone, x, z, way, warps) == std::nullopt);
			}
			taken += any;
			std::printf("field_test: %s%s\n", line.c_str(), any ? "" : ": no press takes it");
		}
	}
	std::printf("field_test: %d tiles with several warps, %d taken\n", tiles, taken);
	PT_CHECK(taken > 0);
	const auto lake = leads(334, 80, 844, ways[0], std::array<std::uint16_t, 2>{0, 1});
	PT_CHECK(lake == 312);
}
