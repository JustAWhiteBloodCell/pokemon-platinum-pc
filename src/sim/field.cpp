#include "sim/field.h"

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/distortion_state.h"
#include "sim/field_parts.h"
#include "sim/map_block.h"

namespace pt::sim {

using namespace field_parts;

namespace {

std::array<std::int32_t, 3> drawnAt(std::int32_t x, std::int32_t z, std::int32_t y, Facing facing, Motion motion,
									std::uint16_t frame, std::uint16_t length) {
	constexpr std::int32_t kTile = FieldWorld::kTileUnits;
	std::int32_t px = x * kTile + kTile / 2, pz = z * kTile + kTile / 2;
	const bool moves = motion == Motion::Walk || motion == Motion::Run || motion == Motion::Hop ||
					   motion == Motion::Jump || motion == Motion::Slide || motion == Motion::Slope ||
					   motion == Motion::Ice || motion == Motion::IceBack || motion == Motion::Leap ||
					   motion == Motion::Spin;
	if (moves && length > 0) {
		const auto [dx, dz] = ahead(facing);
		const std::int64_t tiles = motion == Motion::Jump	 ? kLedgeTiles
								   : motion == Motion::Leap	 ? kLeapTiles
								   : motion == Motion::Slide || motion == Motion::IceBack ? -1
															 : 1;
		const std::int32_t along = static_cast<std::int32_t>(tiles * kTile * frame / length);
		px += dx * along;
		pz += dz * along;
	}
	return {px, y, pz};
}

}  // namespace

std::array<std::int32_t, 3> cameraFocus(const FieldState &state) {
	if (state.focusStandIn) {
		const auto standIn = std::ranges::find(state.people, kStandInIndex, &Person::index);
		if (standIn != state.people.end()) {
			return position(*standIn);
		}
	}
	return position(state);
}

std::array<std::int32_t, 3> cameraPosition(const FieldState &state) {
	std::array<std::int32_t, 3> at = cameraFocus(state);
	if (state.cameraHeights.begun) {
		at[1] = state.cameraHeights.seen.front();
	}
	for (std::size_t k = 0; k < at.size(); ++k) {
		at[k] += state.cameraShift[k];
	}
	if (state.bagSlide) {  // the camera goes with a bag that slides far
		const auto [dx, dz] = ahead(static_cast<Facing>(state.bagSlide->way));
		const std::int32_t along = map_block::bagCamera(*state.bagSlide);
		at[0] += dx * along;
		at[2] += dz * along;
	}
	return at;
}

std::pair<ClimbPart, std::uint16_t> climbMove(const Climb &c) {
	const std::uint16_t length = c.next == kClimbFirst ? kClimbFirst
								 : c.next == kClimbFirst + kClimbSecond ? kClimbSecond
								 : c.last ? kClimbLast : kClimbStep;
	return {c.next == kClimbFirst ? ClimbPart::On : c.last ? ClimbPart::Off : ClimbPart::Wall,
			static_cast<std::uint16_t>(length - std::min<std::uint16_t>(length, c.next - c.elapsed))};
}

std::array<std::int32_t, 3> position(const FieldState &s) {
	if (s.climb) {
		// The climb's way to its next tile, from the frame it took the last one; the second waits before it goes.
		constexpr std::uint16_t kWait = kClimbSecond - kClimbStep;
		const auto [part, frame] = climbMove(*s.climb);
		const bool second = s.climb->next == kClimbFirst + kClimbSecond;
		const auto done = second ? static_cast<std::uint16_t>(frame - std::min(frame, kWait)) : frame;
		return drawnAt(s.x, s.z, s.y + s.groundRise, s.facing, Motion::Walk, done,
					   part == ClimbPart::Wall ? kClimbStep : part == ClimbPart::On ? kClimbFirst : kClimbLast);
	}
	if (s.fallRide) {
		// Up, it rises first and then goes on over the edge; down, the other way round.
		constexpr std::int32_t kSteps = 64, kStepFrames = 2, kLength = 2 * FieldWorld::kTileUnits;
		const std::int32_t step = (s.fallRide->elapsed + 1) / kStepFrames;
		const std::int32_t first = std::min(step, kSteps), second = std::clamp(step - kSteps, 0, kSteps);
		const bool up = s.fallRide->rise > 0;
		const auto [dx, dz] = ahead(s.facing);
		auto at = drawnAt(s.x, s.z, s.y, s.facing, Motion::Stand, 0, 0);
		const std::int32_t along = kLength / kSteps * (up ? second : first);
		at[0] += dx * along;
		at[1] += static_cast<std::int32_t>(std::int64_t{s.fallRide->rise} * (up ? first : second) / kSteps);
		at[2] += dz * along;
		return at;
	}
	return drawnAt(s.x, s.z, s.y + s.groundRise, motionWay(s), s.motion, s.frame, s.length);
}

Facing motionWay(const FieldState &s) {
	return s.motion == Motion::Spin ? static_cast<Facing>(s.speed) : s.facing;
}

std::array<std::int32_t, 3> position(const Person &p) {
	if (p.motion == Motion::Push && p.length > 0) {
		// A pushed boulder slides 1/16 tile every 2 frames (field-movement.md, Strength).
		constexpr std::uint16_t kSlides = 16, kSlideFrames = 2;
		return drawnAt(p.x, p.z, p.y, p.facing, Motion::Walk, static_cast<std::uint16_t>((p.frame + 1) / kSlideFrames),
					   kSlides);
	}
	return drawnAt(p.x, p.z, p.y, stepWay(p), p.motion, p.frame, p.length);
}


std::vector<lua::HostFunction> FieldWorld::hostFunctions() {
	using Args = std::span<const std::int64_t>;
	auto toLua = [](Result<std::int64_t> r) -> std::expected<std::int64_t, lua::Error> {
		if (!r) {
			return std::unexpected(lua::Error{r.error().message});
		}
		return *r;
	};
	auto zoneArg = [](std::int64_t v) { return static_cast<std::uint16_t>(std::clamp<std::int64_t>(v, 0, kMostU16)); };
	auto tileArg = [](std::int64_t v) { return static_cast<std::int32_t>(std::clamp<std::int64_t>(v, INT32_MIN, INT32_MAX)); };
	auto warpField = [this, toLua, zoneArg](Args a, int which) -> std::expected<std::int64_t, lua::Error> {
		auto w = warp(zoneArg(a[0]), a[1]);
		if (!w) {
			return toLua(std::unexpected(w.error()));
		}
		const std::int64_t values[] = {w->zone, w->arrival, w->x, w->z};
		return values[which];
	};
	enum WarpPart : std::uint8_t { WarpZone, WarpArrival, WarpX, WarpZ };
	return {
		{"permission", 3, [=, this](Args a) { return toLua(permission(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"height", 4,
		 [=, this](Args a) { return toLua(height(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]), tileArg(a[3]))); }},
		{"rise", 5,
		 [=, this](Args a) {
			 return toLua(rise(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]), tileArg(a[3]), static_cast<Facing>(a[4] & 3)));
		 }},
		{"gym_blocks", 4,
		 [=, this](Args a) -> std::expected<std::int64_t, lua::Error> {
			 auto blocks = gymBlocks(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]), a[3]);
			 if (!blocks) {
				 return std::unexpected(lua::Error{blocks.error().message});
			 }
			 return *blocks ? 1 : 0;
		 }},
		{"walkway_blocks", 3,
		 [=, this](Args a) -> std::expected<std::int64_t, lua::Error> {
			 auto blocks = walkwayBlocks(tileArg(a[0]), tileArg(a[1]), a[2]);
			 if (!blocks) {
				 return std::unexpected(lua::Error{blocks.error().message});
			 }
			 return *blocks ? 1 : 0;
		 }},
		{"canalave_blocks", 3,
		 [=, this](Args a) -> std::expected<std::int64_t, lua::Error> {
			 const auto &walls = canalaveWalls();
			 return walls && walls(tileArg(a[2]), tileArg(a[0]), tileArg(a[1])) ? 1 : 0;
		 }},
		{"zone_at", 3, [=, this](Args a) { return toLua(zoneAt(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"warp_at", 4, [=, this](Args a) { return toLua(warpAt(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]), a[3])); }},
		{"warp_zone", 2, [=](Args a) { return warpField(a, WarpZone); }},
		{"warp_arrival", 2, [=](Args a) { return warpField(a, WarpArrival); }},
		{"warp_x", 2, [=](Args a) { return warpField(a, WarpX); }},
		{"is_water", 2,
		 [](Args a) -> std::expected<std::int64_t, lua::Error> {
			 return a[0] >= 0 && a[0] <= UINT8_MAX && isWater(static_cast<std::uint8_t>(a[0]), a[1] != 0) ? 1 : 0;
		 }},
		{"warp_z", 2, [=](Args a) { return warpField(a, WarpZ); }},
		// Whether a return point leads anywhere: its zone is one and has the warp, or with no warp the zone has warps.
		{"can_land", 2,
		 [this](Args a) -> std::expected<std::int64_t, lua::Error> {
			 if (a[0] < 0 || a[0] > kMostU16) {
				 return 0;
			 }
			 const auto zone = static_cast<std::uint16_t>(a[0]);
			 const bool lands = a[1] == formats::kNoWarp ? warpsOf(zone).has_value() : warp(zone, a[1]).has_value();
			 return lands ? 1 : 0;
		 }},
	};
}

Result<Field> Field::load(const std::filesystem::path &folder, FieldWorld &world) {
	auto sources = lua::Rules::read(folder);
	if (!sources) {
		return fail(sources.error().message);
	}
	return compile(*sources, world);
}

Result<Field> Field::compile(std::span<const lua::Source> sources, FieldWorld &world) {
	const auto host = world.hostFunctions();
	auto rules = lua::Rules::compile(sources, host);
	if (!rules) {
		return fail(rules.error().message);
	}
	return Field(std::move(*rules), world);
}

Result<FieldState> Field::step(const FieldState &state, const FieldInput &input) {
	return step(state, input, script::ScriptState{});
}

std::optional<std::uint16_t> flagOf(const FieldState &state, std::uint16_t id) {
	for (const Person &p : state.people) {
		if (namedBy(p, id)) {
			return p.flag;
		}
	}
	return std::nullopt;
}


namespace {

// The rules' inputs beside the pad's (field-movement.md): dx, dz, run, shift, the warps 645 sent and 394 moved,
// Strength, 201's bit (the Cycling Road's slope), the gym's count, the water's level, the walkways, the Canalave
// Gym's walls (1 in its zone while 371's bits are set and the world has them), the Distortion World's hop (1 in its
// zones), who stands beside the player and the tiles beside whose step trigger would run.
constexpr std::size_t kPlainInputs = 13;
constexpr std::int64_t kNone = -1;       // the rules' NONE
using RulesInputs = std::array<lua::Field, kPlainInputs + script::kWarpsChanged + kMovableWarps + 2 * script::kFacings>;

Result<RulesInputs> rulesInputs(const FieldState &state, const FieldInput &input, const script::ScriptState &scripts,
								FieldWorld &world) {
	const bool canalave =
		scripts.mapBlockBits && state.zone == map_block::kCanalaveGym && static_cast<bool>(world.canalaveWalls());
	const bool distortion = state.zone >= distortion::kFirstZone && state.zone <= distortion::kLastZone;
	// A warp 645 sent elsewhere leads to its new zone, `none` for one as the event file has it.
	std::array<std::int64_t, script::kWarpsChanged> sent{};
	sent.fill(kNone);
	for (const script::WarpChange &w : state.warps) {
		sent.at(w.index) = w.zone;
	}
	// A warp 394 moved stands on its new tile, x | z << 16; `none` where it was not moved.
	constexpr unsigned kTileZShift = 16;
	std::array<std::int64_t, kMovableWarps> moved{};
	moved.fill(kNone);
	for (const script::WarpMove &w : state.movedWarps) {
		moved.at(w.index) = w.x | static_cast<std::int64_t>(w.z) << kTileZShift;
	}
	constexpr std::int64_t kTileMost = 0xFFFFFFFF;
	// Who stands on each tile beside the player (field-movement.md, Strength): no one, a person, who blocks, a
	// boulder that the tile past it does not stop, or a snowball (ice-and-snow.md).
	constexpr std::int64_t kNobody = 0, kPerson = 1, kPushable = 2, kSnowball = 3;
	const auto standing = [&](std::int32_t x, std::int32_t z) {
		return std::ranges::find_if(state.people,
									[&](const Person &p) { return !p.hidden && p.grounded && holdsTile(p, x, z); });
	};
	std::array<std::int64_t, script::kFacings> beside{};
	for (std::uint8_t f = 0; f < beside.size(); ++f) {
		const auto [dx, dz] = ahead(static_cast<Facing>(f));
		const auto who = standing(state.x + dx, state.z + dz);
		// A follower does not block: the player steps onto their tile and they take the player's (Movement 0x30).
		if (who != state.people.end() && who->movement != kFollowMovement) {
			bool boulder = who->look == boulderLook;
			if (boulder) {
				// A tile of the Distortion World's hole table never stops it (boulder-holes.md).
				const auto way = static_cast<Facing>(f);
				const std::int32_t px = state.x + dx + dx, pz = state.z + dz + dz;
				auto stopped = world.stops(state, px, pz, way, who->y, true);
				auto hole = stopped ? world.holeAt(state.zone, px, pz) : std::unexpected(stopped.error());
				if (!hole) {
					return std::unexpected(hole.error());
				}
				boulder = !*stopped || hole->has_value();
			}
			beside[f] = boulder ? kPushable : who->look == kSnowballLook ? kSnowball : kPerson;
		}
	}
	// The tiles beside the player whose step trigger would run on arriving (field-movement.md, Step triggers), x | z
	// << 16, `none` for the others: a walk onto one does not take a warp there, for the trigger comes first.
	std::array<std::int64_t, script::kFacings> triggered{};
	triggered.fill(kNone);
	for (std::uint8_t f = 0; f < triggered.size() && scripts.contexts.empty(); ++f) {
		const auto [dx, dz] = ahead(static_cast<Facing>(f));
		FieldState there = state;
		there.x += dx, there.z += dz;
		auto script = there.x < 0 || there.z < 0 ? Result<std::optional<std::uint16_t>>{} : world.trigger(there, scripts);
		if (!script) {
			return std::unexpected(script.error());
		}
		if (*script) {
			triggered[f] = there.x | static_cast<std::int64_t>(there.z) << kTileZShift;
		}
	}
	auto strength = script::flag(scripts, strengthFlag);
	if (!strength) {
		return fail(strength.error().message);
	}
	auto turns = script::variable(scripts, script::kGymTurnVariable);
	if (!turns) {
		return fail(turns.error().message);
	}
	static_assert(kMovableWarps == 8, "one input per moved warp below");
	return RulesInputs{
		{{"dx", std::clamp<std::int64_t>(input.dx, -1, 1), -1, 1},
		 {"dz", std::clamp<std::int64_t>(input.dz, -1, 1), -1, 1},
		 {"run", input.run ? 1 : 0, 0, 1},
		 {"shift", input.shift ? 1 : 0, 0, 1},
		 {"passages", input.passages ? 1 : 0, 0, 1},
		 {"through", state.passage ? 1 : 0, 0, 1},
		 {"warp0", sent[0], kNone, kMostU16},
		 {"warp1", sent[1], kNone, kMostU16},
		 {"warp2", sent[2], kNone, kMostU16},
		 {"warp3", sent[3], kNone, kMostU16},
		 {"moved0", moved[0], kNone, kTileMost},
		 {"moved1", moved[1], kNone, kTileMost},
		 {"moved2", moved[2], kNone, kTileMost},
		 {"moved3", moved[3], kNone, kTileMost},
		 {"moved4", moved[4], kNone, kTileMost},
		 {"moved5", moved[5], kNone, kTileMost},
		 {"moved6", moved[6], kNone, kTileMost},
		 {"moved7", moved[7], kNone, kTileMost},
		 {"strength", *strength ? 1 : 0, 0, 1},
		 {"slope_ride", scripts.slopeRide ? 1 : 0, 0, 1},
		 {"gym", *turns, 0, kMostU16},
		 {"water", scripts.waterLevel ? std::int64_t{*scripts.waterLevel} : kNone, kNone, script::kWaterLevels - 1},
		 {"walkways", walkwaysInput(scripts), kNoWalkways, std::int64_t{script::kWalkwayRooms} * script::kRotations - 1},
		 {"canalave", canalave ? 1 : 0, 0, 1},
		 {"distortion", distortion ? 1 : 0, 0, 1},
		 {"beside0", beside[0], kNobody, kSnowball},
		 {"beside1", beside[1], kNobody, kSnowball},
		 {"beside2", beside[2], kNobody, kSnowball},
		 {"beside3", beside[3], kNobody, kSnowball},
		 {"trigger0", triggered[0], kNone, kTileMost},
		 {"trigger1", triggered[1], kNone, kTileMost},
		 {"trigger2", triggered[2], kNone, kTileMost},
		 {"trigger3", triggered[3], kNone, kTileMost}}};
}

// Which boulder k a person is (id kFirstBoulderId + k); an error for any other, where the game stops
// (boulder-holes.md).
Result<std::uint32_t> boulderOf(const Person &b) {
	if (b.id < kFirstBoulderId || b.id >= kFirstBoulderId + kBoulders) {
		return fail(std::format("person {} falls into a hole and is no boulder", b.id));
	}
	return static_cast<std::uint32_t>(b.id - kFirstBoulderId);
}

// One update of a fall, by its kind (boulder-holes.md); each returns whether the fall is over.
using FallUpdate = Result<bool> (*)(FieldState &next, std::vector<Person>::iterator b, std::uint32_t update);

Result<bool> sinkUpdate(FieldState &next, std::vector<Person>::iterator b, std::uint32_t) {
	b->y -= kFallStep;
	if (b->y > kPitFloor) {
		return false;
	}
	b->y = kPitFloor;
	auto k = boulderOf(*b);
	if (!k) {
		return std::unexpected(k.error());
	}
	next.distortion = (next.distortion | 1U << (kSunkBits + *k)) & ~(1U << *k);
	return true;
}

Result<bool> fillUpdate(FieldState &next, std::vector<Person>::iterator b, std::uint32_t update) {
	const std::uint32_t drops = updatesOf(kFillStages);
	if (update < drops) {
		b->y -= dropOf(kFillStages, update);
	}
	const std::uint8_t value = next.fall->value;
	if (update + 1 == drops) {
		const auto [dx, dz] = ahead(b->facing);
		b->x += dx;
		b->z += dz;
		auto k = boulderOf(*b);
		if (!k) {
			return std::unexpected(k.error());
		}
		next.distortion = (next.distortion | 1U << value) & ~(1U << (kSunkBits + *k));
		b->id = static_cast<std::uint16_t>(kFilledId + *k);
		return false;
	}
	if (update + 1 < drops + std::uint32_t{kSettleUpdates}) {
		return false;
	}
	next.distortion &= ~(1U << (kFigureBit - value));
	next.holeScript = kFillScripts[value - kFirstFillValue];
	return true;
}

Result<bool> throughUpdate(FieldState &next, std::vector<Person>::iterator b, std::uint32_t update) {
	b->y -= dropOf(kThroughStages, update);
	if (update + 1 < updatesOf(kThroughStages)) {
		return false;
	}
	auto k = boulderOf(*b);
	if (!k) {
		return std::unexpected(k.error());
	}
	next.distortion = (next.distortion | 1U << *k) & ~(1U << (kSunkBits + *k));
	next.people.erase(b);
	return true;
}

constexpr std::array<FallUpdate, 3> kFallUpdates{sinkUpdate, fillUpdate, throughUpdate};  // by FallKind

// A boulder falling into a hole moves an update every kFallEvery frames from kFallFrom, by the hole's kind.
Result<void> fallBoulder(FieldState &next) {
	const auto b = std::ranges::find_if(next.people, [&](const Person &p) { return p.index == next.fall->person; });
	if (b == next.people.end()) {
		next.fall.reset();
		return {};
	}
	const std::uint16_t t = ++next.fall->elapsed;
	if (t < kFallFrom || (t - kFallFrom) % kFallEvery != 0) {
		return {};
	}
	auto over = kFallUpdates[static_cast<std::size_t>(next.fall->kind)](next, b, static_cast<std::uint32_t>(t - kFallFrom) / kFallEvery);
	if (!over) {
		return std::unexpected(over.error());
	}
	if (*over) {
		next.fall.reset();
	}
	return {};
}

// The boulder being pushed slides on; one the rules just began pushing starts. A boulder that ends on a hole falls.
Result<void> pushBoulder(const FieldState &state, FieldState &next, FieldWorld &world) {
	const auto boulder = [&](std::uint16_t index) {
		return std::ranges::find_if(next.people, [&](const Person &p) { return p.index == index; });
	};
	if (next.fall) {
		if (auto fell = fallBoulder(next); !fell) {
			return fell;
		}
	}
	if (next.push) {
		const auto b = boulder(next.push->person);
		if (b == next.people.end()) {
			next.push.reset();
		} else if (++next.push->elapsed < kBoulderFrames) {
			b->frame = next.push->elapsed;
		} else {
			const auto [dx, dz] = ahead(b->facing);
			b->x += dx;
			b->z += dz;
			b->motion = Motion::Stand;
			b->frame = b->length = 0;
			next.push.reset();
			auto hole = world.holeAt(next.zone, b->x, b->z);
			if (!hole) {
				return std::unexpected(hole.error());
			}
			if (*hole) {
				const FallKind kind = fallKind(**hole, next.distortion);
				const auto value = static_cast<std::uint8_t>(kind == FallKind::Fill ? **hole : 0);
				next.fall = Fall{b->index, kind, value, 0};
			}
		}
	}
	if (next.motion == Motion::Push && state.motion != Motion::Push) {
		const auto [dx, dz] = ahead(next.facing);
		const auto b = std::ranges::find_if(next.people, [&](const Person &p) {
			return !p.hidden && p.grounded && p.x == next.x + dx && p.z == next.z + dz;
		});
		if (b == next.people.end()) {
			return fail("the rules push a boulder where there is none");
		}
		b->facing = next.facing;
		b->motion = Motion::Push;
		b->frame = 0;
		b->length = kBoulderFrames;
		next.push = Push{b->index, 0};
	}
	return {};
}

// The snowballs breaking go on; the rules sliding the player onto a snowball's tile breaks it (ice-and-snow.md).
void breakSnowballs(const FieldState &state, FieldState &next) {
	for (BrokenSnowball &b : next.brokenSnowballs) {
		++b.elapsed;
	}
	std::erase_if(next.brokenSnowballs, [](const BrokenSnowball &b) { return b.elapsed >= kSnowballFrames; });
	if (next.motion != Motion::Ice || state.motion == Motion::Ice) {
		return;
	}
	const auto [dx, dz] = ahead(next.facing);
	const auto ball = std::ranges::find_if(next.people, [&](const Person &p) {
		return p.look == kSnowballLook && !p.hidden && p.grounded && p.x == next.x + dx && p.z == next.z + dz;
	});
	if (ball != next.people.end()) {
		next.brokenSnowballs.push_back({ball->x, ball->z, ball->y, 0});
		next.people.erase(ball);
	}
}

// Movement 0x30 (game-scripts.md, Movement 0x30): as the player starts a step, a follower takes one step toward the
// tile the player leaves, along x first, over the frames of the player's step, facing the way they go; a run is a
// fast walk; a turn alone does not move them.
void followPlayer(const FieldState &state, FieldState &next) {
	const bool began = (next.motion == Motion::Walk || next.motion == Motion::Run) && next.frame == 0 && next.length > 0;
	for (Person &p : next.people) {
		const bool listed = std::ranges::any_of(next.scripted, [&](const Scripted &m) { return m.object == p.index; });
		if (p.movement != kFollowMovement || p.hidden || listed) {
			continue;
		}
		const std::int32_t dx = state.x - p.x, dz = state.z - p.z;
		if (began && (dx != 0 || dz != 0)) {
			p.facing = dx > 0 ? Facing::Right : dx < 0 ? Facing::Left : dz > 0 ? Facing::Down : Facing::Up;
			p.motion = Motion::Walk;
			p.frame = 0;
			p.length = next.length;
		} else if (p.motion == Motion::Walk && p.length > 0 && ++p.frame >= p.length) {
			const auto [ax, az] = ahead(p.facing);
			p.x += ax;
			p.z += az;
			p.motion = Motion::Stand;
			p.frame = p.length = 0;
		}
	}
}

}  // namespace

Result<void> Field::changeZone(const FieldState &state, FieldState &next, const script::ScriptState &scripts) {
	// A warp from outdoors into another zone keeps the tile it was taken from for Dig (field-movement.md, From the
	// party menu); a step between the overworld's zones is outdoors on both sides.
	auto from = world_->outdoors(state.zone);
	auto into = world_->outdoors(next.zone);
	if (!from || !into) {
		return std::unexpected(!from ? from.error() : into.error());
	}
	if (*from && !*into) {
		next.escape = Location{state.zone, state.x, state.z, state.facing};
	}
	next.push.reset();
	next.brokenSnowballs.clear();
	next.talking.reset();
	next.scripted.clear();  // the zone's people are placed anew; a list left running is dropped (O40)
	// A walk across the border keeps the people 108 kept; a warp places everyone anew (script-commands/100-199.md,
	// Command 108).
	std::vector<Person> carried;
	const bool walked = std::abs(next.x - state.x) + std::abs(next.z - state.z) == 1;
	next.arrived = walked ? Arrival::Walked : Arrival::Warped;
	if (!walked) {
		next.previousZone = state.zone;  // a warp is a map change; a walk across the border is not
		auto exit = doorExit(state.zone, next);
		if (!exit) {
			return std::unexpected(exit.error());
		}
		next.doorExit = *exit;
		if (next.doorExit) {
			constexpr std::uint8_t kRunning = 16, kStride = 8;
			next.facing = Facing::Down;
			next.motion = Motion::Stand;
			next.frame = next.length = 0;
			next.cycle = static_cast<std::uint8_t>(next.cycle >= kRunning ? 0 : next.cycle / kStride * kStride);
		}
	}
	if (walked) {
		std::ranges::copy_if(state.people, std::back_inserter(carried), [](const Person &p) { return p.kept; });
	}
	if (auto entered = world_->enter(next, scripts, carried); !entered) {
		return std::unexpected(entered.error());
	}
	return {};
}

Result<FieldState> Field::step(const FieldState &state, const FieldInput &given, const script::ScriptState &scripts) {
	if (state.partyUse) {
		return playUse(state, scripts);
	}
	if (state.passage) {
		return pass(state, scripts);
	}
	if (state.doorExit) {
		return walkOut(state);
	}
	if (state.climb || (state.lift && liftRiding(*state.lift)) ||
		std::ranges::any_of(state.scripted, [](const Scripted &m) { return m.object == kPlayerId; })) {
		// A script moves the player (94, 191's climb, or 604's lift): the rules and the pad wait; the frame count goes
		// on, as the pad's every-other-frame reading counts by it.
		FieldState next = state;
		++next.frames;
		return next;
	}
	FieldInput input = scripts.contexts.empty() ? given : FieldInput{};
	// B runs only with the running shoes (script-commands/300-399.md, Commands 345 and 346).
	input.run = input.run && scripts.runningShoes;
	auto fields = fieldsOf(state);
	auto in = rulesInputs(state, input, scripts, *world_);
	if (!in) {
		return std::unexpected(in.error());
	}
	if (auto r = rules_.step(fields, *in); !r) {
		return fail(r.error().message);
	}
	FieldState next = stateOf(state, fields);
	next.scented = false;
	if (auto pushed = pushBoulder(state, next, *world_); !pushed) {
		return std::unexpected(pushed.error());
	}
	breakSnowballs(state, next);
	followPlayer(state, next);
	next.escape = state.escape;
	if (next.zone != state.zone) {
		if (auto changed = changeZone(state, next, scripts); !changed) {
			return std::unexpected(changed.error());
		}
	}
	if (const std::int64_t taken = fields[AtPassing].value; taken != 0) {
		const TakenWarp way = takenWarp(taken);
		auto leaving = leave(next, way.warp, way.target, way.door);
		if (!leaving) {
			return std::unexpected(leaving.error());
		}
		next.passage = *leaving;
	}
	return next;
}

// The leave's last frame: the rules take the warp, and the arrival begins.
Result<FieldState> Field::goThrough(const FieldState &state, const script::ScriptState &scripts) {
	auto fields = fieldsOf(state);
	auto in = rulesInputs(state, {}, scripts, *world_);
	if (!in) {
		return std::unexpected(in.error());
	}
	if (auto r = rules_.step(fields, *in); !r) {
		return fail(r.error().message);
	}
	FieldState next = stateOf(state, fields);
	followPlayer(state, next);
	const PassageKind kind = state.passage->kind;
	next.passage.reset();
	if (next.zone != state.zone) {
		// Dig leads back to the tile the warp was pushed from, before the walk in at a door.
		FieldState left = state;
		if (kind == PassageKind::Door && state.passage->door) {
			left.z -= ahead(state.facing)[1];
		}
		if (auto changed = changeZone(left, next, scripts); !changed) {
			return std::unexpected(changed.error());
		}
	}
	if (auto arrived = arrive(next, kind); !arrived) {
		return std::unexpected(arrived.error());
	}
	return next;
}

Result<std::optional<DoorExit>> Field::doorExit(std::uint16_t from, const FieldState &arrived) {
	// The arrival tests for a door unless it leads from a cave (map type 3) outdoors (types 1-2): that arrival is
	// another kind (field-movement.md, Out of a door).
	constexpr std::uint16_t kTypeMask = 0x7F, kCave = 3, kOutdoorFirst = 1, kOutdoorLast = 2;
	auto fromFlags = world_->zoneFlags(from);
	auto toFlags = world_->zoneFlags(arrived.zone);
	if (!fromFlags || !toFlags) {
		return std::unexpected(!fromFlags ? fromFlags.error() : toFlags.error());
	}
	const std::uint16_t to = *toFlags & kTypeMask;
	if ((*fromFlags & kTypeMask) == kCave && to >= kOutdoorFirst && to <= kOutdoorLast) {
		return std::nullopt;
	}
	auto permission = world_->permission(arrived.zone, arrived.x, arrived.z);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	constexpr std::int64_t kBehaviourMask = 0xFF;
	if (*permission == FieldWorld::none || (*permission & kBehaviourMask) != kDoorBehaviour) {
		return std::nullopt;
	}
	auto model = world_->doorAt(arrived.zone, arrived.x, arrived.z, world_->doors());
	if (!model) {
		return std::unexpected(model.error());
	}
	if (!*model) {
		return std::nullopt;  // no door found: the game only waits for the fade, which play does not model
	}
	return DoorExit{arrived.x, arrived.z, **model, 0};
}

Result<FieldState> Field::walkOut(const FieldState &state) {
	FieldState next = state;
	++next.frames;
	DoorExit &exit = *next.doorExit;
	++exit.elapsed;
	// The walk is the field's own (scripts/field/step.lua): a stride of the animation counter on its odd frames, and
	// a whole half of the walk sequence kept once it stands.
	constexpr std::uint16_t kWalkSequence = 16, kStride = 8;
	if (exit.elapsed >= kExitWalk && exit.elapsed < kExitClose) {
		next.motion = Motion::Walk;
		next.frame = static_cast<std::uint16_t>(exit.elapsed - kExitWalk);
		next.length = kExitWalkFrames;
		if (next.frame % 2 == 1) {
			next.cycle = static_cast<std::uint8_t>((next.cycle + 1) % kWalkSequence);
		}
	}
	if (exit.elapsed == kExitClose) {
		next.motion = Motion::Stand;
		next.frame = next.length = 0;
		next.cycle = static_cast<std::uint8_t>(next.cycle / kStride * kStride);
		next.z = exit.z + 1;
		auto ground = world_->height(next.zone, next.x, next.z, next.y);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		if (*ground != FieldWorld::noHeight) {
			next.y = static_cast<std::int32_t>(*ground);
		}
	}
	if (exit.elapsed >= kExitEnd) {
		next.doorExit.reset();
	}
	return next;
}

}  // namespace pt::sim
