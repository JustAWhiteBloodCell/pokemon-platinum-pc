#include "sim/field.h"

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <utility>

#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"

namespace pt::sim {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'F', 'S'};
constexpr std::uint32_t kVersion = 30;
// The player's local id: the first record, before the people's (game-scripts.md, 685).
constexpr std::uint16_t kPlayerId = 255;
// Movement code 0x30: the person follows the player (game-scripts.md, Movement 0x30).
constexpr std::uint16_t kFollowMovement = 0x30;
// 776's stand-in: an index past any event file's people (51 at most in the ROM), and the look the game gives it.
constexpr std::uint16_t kStandInIndex = 0xF1, kStandInLook = 0x2000;
// The player's part, then a count of people, each kPersonSize bytes, then the checksum.
constexpr std::size_t kSize = 4 + 4 + 2 + 4 + 4 + 4 + 1 + 1 + 1 + 2 + 2 + 1 + 8 + 1 + 6 + 2 + 5 + 1 + 12 + 16 + 1 + 2 + 1 + 13;
constexpr std::size_t kPersonSize = 2 + 2 + 2 + 2 + 2 + 4 + 4 + 4 + 1 + 1 + 1 + 2 + 2 + 1 + 1 + 1 + 1;
constexpr std::uint64_t kMostCycle = 31;
// More people than this in a save is damage: an event file holds at most a few dozen.
constexpr std::size_t kMostPeople = 1024;
constexpr std::int32_t kBlockTiles = static_cast<std::int32_t>(formats::Block::side);

// FNV-1a: enough to catch damage, not meant against tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t hash = 2166136261u;
	for (const std::uint8_t byte : bytes) {
		hash = (hash ^ byte) * 16777619u;
	}
	return hash;
}

constexpr unsigned kByteBits = 8;

// Positions are 20.12 fixed point (maps.md): a tile is 16 units, and a block's units count from its centre, half a
// block (256 units) from its corner. A value shifted down by `kTileBits` is in tiles.
constexpr int kFractionBits = 12, kTileBits = 16;
constexpr std::int64_t kOneUnit = std::int64_t{1} << kFractionBits, kTileSize = 16, kHalfBlock = 256;

void put(std::vector<std::uint8_t> &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (kByteBits * static_cast<unsigned>(i))));
	}
}

std::uint64_t get(std::span<const std::uint8_t> bytes, std::size_t &at, int count) {
	std::uint64_t value = 0;
	for (int i = 0; i < count; ++i) {
		value |= std::uint64_t{bytes[at++]} << (kByteBits * static_cast<unsigned>(i));
	}
	return value;
}

// A climb wall for the facing (field-movement.md, Facing a field move's tile).
bool isClimbWall(std::uint8_t behaviour, Facing facing) {
	constexpr std::uint8_t kWallUpDown = 0x4B, kWallSideways = 0x4C;
	return behaviour == (facing == Facing::Up || facing == Facing::Down ? kWallUpDown : kWallSideways);
}

// The facing's step on the grid.
std::array<std::int32_t, 2> ahead(Facing facing) {
	switch (facing) {
	case Facing::Up: return {0, -1};
	case Facing::Down: return {0, 1};
	case Facing::Left: return {-1, 0};
	case Facing::Right: return {1, 0};
	}
	return {0, 0};
}

// Movement codes 14-17 stand facing up, down, left and right (script-commands/100-199.md, Command 109).
constexpr std::uint16_t kFaceMovement = 14;

// The state's fields as the rules see them, in `fieldsOf`'s order.
enum FieldAt : std::uint8_t {
	AtZone,
	AtX,
	AtZ,
	AtY,
	AtFacing,
	AtMotion,
	AtFrame,
	AtLength,
	AtFrames,
	AtCycle,
	AtRide,
	AtGear,
	AtSpeed,
	AtBackZone,
	AtBackWarp,
	AtBackX,
	AtBackZ,
	AtBackFacing,
	FieldCount
};

constexpr std::int64_t value(auto e) { return static_cast<std::int64_t>(e); }
constexpr std::int64_t kMostU16 = UINT16_MAX;

// The state and input as the rules see them: named integers with their ranges.
std::array<lua::Field, FieldCount> fieldsOf(const FieldState &s) {
	return {{{"zone", s.zone, 0, kMostU16},
			 {"x", s.x, INT32_MIN, INT32_MAX},
			 {"z", s.z, INT32_MIN, INT32_MAX},
			 {"y", s.y, INT32_MIN, INT32_MAX},
			 {"facing", value(s.facing), 0, value(Facing::Right)},
			 {"motion", value(s.motion), 0, value(Motion::Slope)},
			 {"frame", s.frame, 0, kMostU16},
			 {"length", s.length, 0, kMostU16},
			 {"frames", static_cast<std::int64_t>(s.frames), 0, INT64_MAX},
			 {"cycle", s.cycle, 0, static_cast<std::int64_t>(kMostCycle)},
			 {"ride", value(s.ride), 0, value(Ride::Surf)},
			 {"gear", s.fastGear ? 1 : 0, 0, 1},
			 {"speed", s.speed, 0, kBikeTopSpeed},
			 {"back_zone", s.returnPoint.zone, 0, UINT32_MAX},
			 {"back_warp", s.returnPoint.warp, 0, UINT32_MAX},
			 {"back_x", s.returnPoint.x, 0, UINT32_MAX},
			 {"back_z", s.returnPoint.z, 0, UINT32_MAX},
			 {"back_facing", s.returnPoint.facing, 0, UINT32_MAX}}};
}

// The state with the rules' fields put back into it; the rest is as it was.
FieldState stateOf(FieldState s, std::span<const lua::Field> f) {
	s.zone = static_cast<std::uint16_t>(f[AtZone].value);
	s.x = static_cast<std::int32_t>(f[AtX].value);
	s.z = static_cast<std::int32_t>(f[AtZ].value);
	s.y = static_cast<std::int32_t>(f[AtY].value);
	s.facing = static_cast<Facing>(f[AtFacing].value);
	s.motion = static_cast<Motion>(f[AtMotion].value);
	s.frame = static_cast<std::uint16_t>(f[AtFrame].value);
	s.length = static_cast<std::uint16_t>(f[AtLength].value);
	s.frames = static_cast<std::uint64_t>(f[AtFrames].value);
	s.cycle = static_cast<std::uint8_t>(f[AtCycle].value);
	s.ride = static_cast<Ride>(f[AtRide].value);  // in range: the rules' fields are checked against theirs
	s.fastGear = f[AtGear].value == 1;
	s.speed = static_cast<std::uint8_t>(f[AtSpeed].value);
	const auto word = [&](FieldAt at) { return static_cast<std::uint32_t>(f[at].value); };
	s.returnPoint = {word(AtBackZone), word(AtBackWarp), word(AtBackX), word(AtBackZ), word(AtBackFacing)};
	return s;
}

class RomSource final : public FieldSource {
public:
	RomSource(const rom::Image &image, std::vector<formats::Zone> zones, std::vector<Town> towns, GymGrid gym,
			  WalkwayRooms walkways, ListedRecords listed)
		: tree_(image), zones_(std::move(zones)), towns_(std::move(towns)), gym_(std::move(gym)),
		  walkways_(std::move(walkways)), listed_(std::move(listed)) {}

	Result<std::vector<Town>> towns() override { return towns_; }
	Result<GymGrid> gymGrid() override { return gym_; }
	Result<WalkwayRooms> walkways() override { return walkways_; }
	Result<std::vector<ListedRecord>> listedPeople(std::uint16_t zone) override {
		const auto found = listed_.find(zone);
		return found == listed_.end() ? std::vector<ListedRecord>{} : found->second;
	}

	Result<std::uint16_t> gridOf(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		return zones_[zone].matrix;
	}

	Result<FieldGrid> grid(std::uint16_t number) override {
		auto bytes = tree_.member(kGrids, number);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto grid = formats::readGrid(*bytes, count(kBlocks), formats::zoneCount);
		if (!grid) {
			return std::unexpected(grid.error());
		}
		FieldGrid out{grid->width, grid->height, grid->zones, {}};
		const std::size_t buildings = count("fielddata/build_model/build_model.narc");
		std::map<std::uint16_t, std::shared_ptr<const formats::Block>> read;
		for (const std::uint16_t member : grid->blocks) {
			if (member == formats::Grid::none) {
				out.blocks.push_back(nullptr);
				continue;
			}
			if (!read.contains(member)) {
				auto data = tree_.member(kBlocks, member);
				if (!data) {
					return std::unexpected(data.error());
				}
				auto block = formats::readBlock(*data, buildings);
				if (!block) {
					return fail("block " + std::to_string(member) + ": " + block.error().message);
				}
				read[member] = std::make_shared<const formats::Block>(std::move(*block));
			}
			out.blocks.push_back(read[member]);
		}
		return out;
	}

	Result<std::vector<formats::Warp>> warps(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return e->warps;
	}

	Result<std::vector<formats::Person>> people(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return e->people;
	}

	Result<std::vector<formats::Trigger>> triggers(std::uint16_t zone) override {
		auto e = events(zone);
		if (!e) {
			return std::unexpected(e.error());
		}
		return e->triggers;
	}

	Result<formats::ScriptRef> zoneScripts(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		return formats::ScriptRef{zones_[zone].script, zones_[zone].messages, 0};
	}
	Result<formats::LevelScripts> levelScripts(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		auto bytes = tree_.member(kScripts, zones_[zone].levelScript);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto read = formats::readLevelScripts(*bytes);
		if (!read) {
			return fail("zone " + std::to_string(zone) + ": " + read.error().message);
		}
		return *read;
	}
	Result<std::uint8_t> weather(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		constexpr std::size_t kWeatherByte = 2;  // of the bytes from 0x12
		return zones_[zone].rest[kWeatherByte];
	}
	Result<std::uint16_t> zoneFlags(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		constexpr std::size_t kFlagsByte = 4;  // of the bytes from 0x12
		return static_cast<std::uint16_t>(zones_[zone].rest[kFlagsByte] | zones_[zone].rest[kFlagsByte + 1] << kByteBits);
	}

private:
	Result<formats::Events> events(std::uint16_t zone) const {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		auto bytes = tree_.member("fielddata/eventdata/zone_event.narc", zones_[zone].events);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		return formats::readEvents(*bytes);
	}

	static constexpr const char *kBlocks = "fielddata/land_data/land_data.narc";
	static constexpr const char *kGrids = "fielddata/mapmatrix/map_matrix.narc";
	static constexpr const char *kScripts = "fielddata/script/scr_seq.narc";

	std::size_t count(const char *path) const {
		auto a = tree_.archive(path);
		return a ? a->size() : 0;
	}

	fs::Tree tree_;
	std::vector<formats::Zone> zones_;
	std::vector<Town> towns_;
	GymGrid gym_;
	WalkwayRooms walkways_;
	ListedRecords listed_;
};

// Overlay 9's listed records (`parseListed`).
Result<ListedRecords> readListed(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kListedOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("the listed people's overlay 9 is missing");
	}
	auto code = rom::codeAt(image, {kListedOverlay, 0}, ov->ramSize);
	if (!code) {
		return fail("the listed people's overlay: " + code.error().message);
	}
	auto listed = parseListed(*code, ov->ramAddress);
	if (!listed) {
		return fail("the listed people: " + listed.error().message);
	}
	return listed;
}

}  // namespace

std::vector<std::uint8_t> save(const FieldState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	out.reserve(kSize + 2 + kPersonSize * s.people.size() + 4);
	put(out, kVersion, 4);
	put(out, s.zone, 2);
	put(out, static_cast<std::uint32_t>(s.x), 4);
	put(out, static_cast<std::uint32_t>(s.z), 4);
	put(out, static_cast<std::uint32_t>(s.y), 4);
	put(out, static_cast<std::uint8_t>(s.facing), 1);
	put(out, s.facingLocked ? 1 : 0, 1);
	put(out, static_cast<std::uint8_t>(s.motion), 1);
	put(out, s.frame, 2);
	put(out, s.length, 2);
	put(out, s.cycle, 1);
	put(out, s.frames, 8);
	put(out, static_cast<std::uint8_t>(s.ride), 1);
	put(out, s.fastGear ? 1 : 0, 1);
	put(out, s.speed, 1);
	put(out, s.climb ? 1 : 0, 1);
	put(out, s.climb ? s.climb->elapsed : 0, 2);
	put(out, s.climb ? s.climb->next : 0, 2);
	put(out, s.climb && s.climb->last ? 1 : 0, 1);
	put(out, s.weather, 2);
	put(out, s.push ? 1 : 0, 1);
	put(out, s.push ? s.push->person : 0, 2);
	put(out, s.push ? s.push->elapsed : 0, 2);
	put(out, s.lift ? 1 : 0, 1);
	put(out, s.lift ? s.lift->row : 0, 1);
	put(out, s.lift ? s.lift->floor : 0, 1);
	put(out, s.lift ? s.lift->elapsed : 0, 2);
	put(out, s.arrived ? 1 : 0, 1);
	put(out, s.previousZone, 2);
	for (const std::uint32_t word : {s.returnPoint.zone, s.returnPoint.warp, s.returnPoint.x, s.returnPoint.z,
									 s.returnPoint.facing}) {
		put(out, word, 4);
	}
	put(out, s.registered, 2);
	const auto location = [&](const std::optional<Location> &l) {
		put(out, l ? 1 : 0, 1);
		put(out, l ? l->zone : 0, 2);
		put(out, static_cast<std::uint32_t>(l ? l->x : 0), 4);
		put(out, static_cast<std::uint32_t>(l ? l->z : 0), 4);
		put(out, l ? static_cast<std::uint8_t>(l->facing) : 0, 1);
	};
	location(s.escape);
	put(out, s.partyUse ? static_cast<std::uint8_t>(s.partyUse->use) : 0, 1);
	put(out, s.partyUse ? s.partyUse->elapsed : 0, 2);
	location(s.partyUse ? std::optional<Location>(s.partyUse->to) : std::nullopt);
	put(out, s.scented ? 1 : 0, 1);
	put(out, s.focusStandIn ? 1 : 0, 1);
	put(out, s.talking ? 1 : 0, 1);
	put(out, s.talking.value_or(0), 2);
	put(out, s.doorExit ? 1 : 0, 1);
	put(out, static_cast<std::uint32_t>(s.doorExit ? s.doorExit->x : 0), 4);
	put(out, static_cast<std::uint32_t>(s.doorExit ? s.doorExit->z : 0), 4);
	put(out, s.doorExit ? s.doorExit->model : 0, 2);
	put(out, s.doorExit ? s.doorExit->elapsed : 0, 2);
	put(out, s.people.size(), 2);
	for (const Person &p : s.people) {
		put(out, p.index, 2);
		put(out, p.id, 2);
		put(out, p.look, 2);
		put(out, p.flag, 2);
		put(out, p.movement, 2);
		put(out, static_cast<std::uint32_t>(p.x), 4);
		put(out, static_cast<std::uint32_t>(p.z), 4);
		put(out, static_cast<std::uint32_t>(p.y), 4);
		put(out, static_cast<std::uint8_t>(p.facing), 1);
		put(out, p.facingLocked ? 1 : 0, 1);
		put(out, static_cast<std::uint8_t>(p.motion), 1);
		put(out, p.frame, 2);
		put(out, p.length, 2);
		put(out, p.cycle, 1);
		put(out, p.hidden ? 1 : 0, 1);
		put(out, p.grounded ? 1 : 0, 1);
		put(out, p.paused ? 1 : 0, 1);
		put(out, p.kept ? 1 : 0, 1);
		put(out, p.unseen ? 1 : 0, 1);
	}
	put(out, s.scripted.size(), 2);
	for (const Scripted &m : s.scripted) {
		put(out, m.object, 2);
		put(out, m.elapsed, 4);
		put(out, m.steps.size(), 2);
		for (const script::MoveStep &st : m.steps) {
			put(out, st.action, 2);
			put(out, st.count, 2);
		}
	}
	put(out, s.templates.size(), 2);
	for (const script::TemplateMove &t : s.templates) {
		put(out, t.id, 2);
		put(out, t.x, 2);
		put(out, t.z, 2);
		put(out, static_cast<std::uint8_t>(t.what), 1);
		put(out, t.movement, 2);
	}
	put(out, s.warps.size(), 2);
	for (const script::WarpChange &w : s.warps) {
		put(out, w.index, 1);
		put(out, w.zone, 2);
	}
	for (const auto *moves : {&s.movedWarps, &s.movedSigns}) {
		put(out, moves->size(), 2);
		for (const script::WarpMove &w : *moves) {
			put(out, w.index, 2);
			put(out, w.x, 2);
			put(out, w.z, 2);
		}
	}
	put(out, checksum(out), 4);
	return out;
}

Result<FieldState> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() < kSize + 2 + 4 || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a field state");
	}
	std::size_t at = bytes.size() - 4;
	if (get(bytes, at, 4) != checksum(bytes.first(bytes.size() - 4))) {
		return fail("the field state is damaged");
	}
	at = 4;
	if (get(bytes, at, 4) != kVersion) {
		return fail("a field state of another version");
	}
	FieldState s;
	s.zone = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.x = static_cast<std::int32_t>(get(bytes, at, 4));
	s.z = static_cast<std::int32_t>(get(bytes, at, 4));
	s.y = static_cast<std::int32_t>(get(bytes, at, 4));
	const auto facing = get(bytes, at, 1), locked = get(bytes, at, 1), motion = get(bytes, at, 1);
	if (facing > value(Facing::Right) || locked > 1 || motion > value(Motion::Slope)) {
		return fail("the field state has a facing or motion out of range");
	}
	s.facing = static_cast<Facing>(facing);
	s.facingLocked = locked == 1;
	s.motion = static_cast<Motion>(motion);
	s.frame = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.length = static_cast<std::uint16_t>(get(bytes, at, 2));
	const auto cycle = get(bytes, at, 1);
	if (cycle > kMostCycle) {
		return fail("the field state has an animation counter out of range");
	}
	s.cycle = static_cast<std::uint8_t>(cycle);
	s.frames = get(bytes, at, 8);
	const auto ride = get(bytes, at, 1);
	if (ride > value(Ride::Surf)) {
		return fail("the field state has a ride out of range");
	}
	s.ride = static_cast<Ride>(ride);
	const auto gear = get(bytes, at, 1), speed = get(bytes, at, 1);
	if (gear > 1 || speed > kBikeTopSpeed) {
		return fail("the field state has a bike's gear or speed out of range");
	}
	s.fastGear = gear == 1;
	s.speed = static_cast<std::uint8_t>(speed);
	const auto climbing = get(bytes, at, 1), climbed = get(bytes, at, 2), savedNext = get(bytes, at, 2),
			   savedLast = get(bytes, at, 1);
	if (climbing > 1 || savedLast > 1 || (climbing == 1 && climbed >= savedNext) ||
		(climbing == 0 && (climbed != 0 || savedNext != 0 || savedLast != 0))) {
		return fail("the field state has a damaged climb");
	}
	if (climbing == 1) {
		s.climb = Climb{static_cast<std::uint16_t>(climbed), static_cast<std::uint16_t>(savedNext), savedLast == 1};
	}
	s.weather = static_cast<std::uint16_t>(get(bytes, at, 2));
	const auto pushing = get(bytes, at, 1), pushed = get(bytes, at, 2), pushElapsed = get(bytes, at, 2);
	const auto lifted = get(bytes, at, 1), liftRow = get(bytes, at, 1), liftFloor = get(bytes, at, 1),
			   liftElapsed = get(bytes, at, 2);
	if (lifted > 1 || liftRow >= script::kLiftRows || liftFloor >= script::kLiftFloors ||
		(lifted == 0 && (liftRow != 0 || liftFloor != 0 || liftElapsed != 0))) {
		return fail("the field state has a damaged lift");
	}
	if (lifted == 1) {
		s.lift = LiftRide{static_cast<std::uint8_t>(liftRow), static_cast<std::uint8_t>(liftFloor),
						  static_cast<std::uint16_t>(liftElapsed)};
	}
	const auto arrived = get(bytes, at, 1);
	if (pushing > 1 || arrived > 1 || (pushing == 1 && pushElapsed >= kBoulderFrames) ||
		(pushing == 0 && (pushed != 0 || pushElapsed != 0))) {
		return fail("the field state has a damaged push");
	}
	if (pushing == 1) {
		s.push = Push{static_cast<std::uint16_t>(pushed), static_cast<std::uint16_t>(pushElapsed)};
	}
	s.arrived = arrived == 1;
	s.previousZone = static_cast<std::uint16_t>(get(bytes, at, 2));
	for (std::uint32_t *word : {&s.returnPoint.zone, &s.returnPoint.warp, &s.returnPoint.x, &s.returnPoint.z,
								&s.returnPoint.facing}) {
		*word = static_cast<std::uint32_t>(get(bytes, at, 4));
	}
	s.registered = static_cast<std::uint16_t>(get(bytes, at, 2));
	// A location's flag, zone, x, z and facing; none when the flag is 0 and the rest is 0.
	const auto location = [&](std::optional<Location> &l) -> bool {
		const auto there = get(bytes, at, 1), lz = get(bytes, at, 2), lx = get(bytes, at, 4), ly = get(bytes, at, 4),
				   lf = get(bytes, at, 1);
		if (there > 1 || lf > 3 || (there == 0 && (lz | lx | ly | lf) != 0)) {
			return false;
		}
		if (there == 1) {
			l = Location{static_cast<std::uint16_t>(lz), static_cast<std::int32_t>(lx), static_cast<std::int32_t>(ly),
						 static_cast<Facing>(lf)};
		}
		return true;
	};
	if (!location(s.escape)) {
		return fail("the field state has a damaged escape location");
	}
	const auto use = get(bytes, at, 1), elapsed = get(bytes, at, 2);
	std::optional<Location> to;
	if (!location(to) || use > static_cast<std::uint8_t>(PartyUse::EscapeRope) || (!to && (use | elapsed) != 0)) {
		return fail("the field state has a damaged party menu use");
	}
	if (to) {
		s.partyUse = Using{static_cast<PartyUse>(use), static_cast<std::uint16_t>(elapsed), *to};
	}
	const auto scented = get(bytes, at, 1);
	if (scented > 1) {
		return fail("the field state has a damaged Sweet Scent");
	}
	s.scented = scented == 1;
	const auto focus = get(bytes, at, 1);
	if (focus > 1) {
		return fail("the field state has a damaged camera mark");
	}
	s.focusStandIn = focus == 1;
	const auto talking = get(bytes, at, 1), talked = get(bytes, at, 2);
	if (talking > 1 || (talking == 0 && talked != 0)) {
		return fail("the field state has a damaged talk");
	}
	if (talking == 1) {
		s.talking = static_cast<std::uint16_t>(talked);
	}
	const auto exiting = get(bytes, at, 1), exitX = get(bytes, at, 4), exitZ = get(bytes, at, 4),
			   exitModel = get(bytes, at, 2), exitElapsed = get(bytes, at, 2);
	if (exiting > 1 || (exiting == 1 && exitElapsed >= kExitEnd) ||
		(exiting == 0 && (exitX | exitZ | exitModel | exitElapsed) != 0)) {
		return fail("the field state has a damaged walk out of a door");
	}
	if (exiting == 1) {
		s.doorExit = DoorExit{static_cast<std::int32_t>(exitX), static_cast<std::int32_t>(exitZ),
							  static_cast<std::uint16_t>(exitModel), static_cast<std::uint16_t>(exitElapsed)};
	}
	const auto count = static_cast<std::size_t>(get(bytes, at, 2));
	if (count > kMostPeople || bytes.size() < kSize + 2 + kPersonSize * count + 2 + 4) {
		return fail("the field state has the wrong length for its people");
	}
	for (std::size_t i = 0; i < count; ++i) {
		Person p;
		p.index = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.id = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.look = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.flag = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.movement = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.x = static_cast<std::int32_t>(get(bytes, at, 4));
		p.z = static_cast<std::int32_t>(get(bytes, at, 4));
		p.y = static_cast<std::int32_t>(get(bytes, at, 4));
		const auto pf = get(bytes, at, 1), pl = get(bytes, at, 1), pm = get(bytes, at, 1);
		p.frame = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.length = static_cast<std::uint16_t>(get(bytes, at, 2));
		const auto pc = get(bytes, at, 1);
		const auto hidden = get(bytes, at, 1);
		const auto grounded = get(bytes, at, 1);
		const auto paused = get(bytes, at, 1);
		const auto kept = get(bytes, at, 1);
		const auto unseen = get(bytes, at, 1);
		if (pf > value(Facing::Right) || pl > 1 || (pm > value(Motion::Bump) && pm != value(Motion::Push)) || pc > kMostCycle || hidden > 1 || grounded > 1 || paused > 1 || kept > 1 || unseen > 1) {
			return fail("the field state has a person out of range");
		}
		p.facing = static_cast<Facing>(pf);
		p.facingLocked = pl == 1;
		p.motion = static_cast<Motion>(pm);
		p.cycle = static_cast<std::uint8_t>(pc);
		p.hidden = hidden == 1;
		p.grounded = grounded == 1;
		p.paused = paused == 1;
		p.kept = kept == 1;
		p.unseen = unseen == 1;
		s.people.push_back(p);
	}
	const std::size_t end = bytes.size() - 4;
	const auto fits = [&](std::size_t n) { return at + n <= end; };
	const auto movements = get(bytes, at, 2);
	for (std::uint64_t i = 0; i < movements; ++i) {
		if (!fits(8)) {
			return fail("the field state's movements run past its end");
		}
		Scripted m;
		m.object = static_cast<std::uint16_t>(get(bytes, at, 2));
		m.elapsed = static_cast<std::uint32_t>(get(bytes, at, 4));
		const auto steps = get(bytes, at, 2);
		if (steps > script::kMovementMostSteps || !fits(4 * steps)) {
			return fail("the field state has a movement list too long");
		}
		for (std::uint64_t k = 0; k < steps; ++k) {
			script::MoveStep st;
			st.action = static_cast<std::uint16_t>(get(bytes, at, 2));
			st.count = static_cast<std::uint16_t>(get(bytes, at, 2));
			if (!script::action(st.action)) {
				return fail("the field state has a movement action with no meaning");
			}
			m.steps.push_back(st);
		}
		const bool known = m.object == kPlayerId || std::ranges::any_of(s.people, [&](const Person &p) {
			return p.index == m.object;
		});
		if (!known) {
			return fail("the field state moves an object it does not have");
		}
		s.scripted.push_back(std::move(m));
	}
	if (!fits(2)) {
		return fail("the field state ends before its templates");
	}
	const auto templates = get(bytes, at, 2);
	if (!fits(9 * templates)) {
		return fail("the field state's templates run past its end");
	}
	for (std::uint64_t i = 0; i < templates; ++i) {
		script::TemplateMove t;
		t.id = static_cast<std::uint16_t>(get(bytes, at, 2));
		t.x = static_cast<std::uint16_t>(get(bytes, at, 2));
		t.z = static_cast<std::uint16_t>(get(bytes, at, 2));
		const auto what = get(bytes, at, 1);
		t.movement = static_cast<std::uint16_t>(get(bytes, at, 2));
		if (what > 2) {
			return fail("the field state has a bad template change");
		}
		t.what = static_cast<script::TemplateMove::What>(what);
		if (std::ranges::any_of(s.templates, [&](const script::TemplateMove &o) { return o.id == t.id && o.what == t.what; })) {
			return fail("the field state changes one template twice the same way");
		}
		s.templates.push_back(t);
	}
	if (!fits(2)) {
		return fail("the field state ends before its warps");
	}
	const auto warps = get(bytes, at, 2);
	if (warps > 4 || !fits(3 * warps)) {
		return fail("the field state has too many warp changes");
	}
	for (std::uint64_t i = 0; i < warps; ++i) {
		script::WarpChange w;
		const auto index = get(bytes, at, 1);
		w.zone = static_cast<std::uint16_t>(get(bytes, at, 2));
		if (index > 3 || std::ranges::any_of(s.warps, [&](const script::WarpChange &o) { return o.index == index; })) {
			return fail("the field state has a bad warp change");
		}
		w.index = static_cast<std::uint8_t>(index);
		s.warps.push_back(w);
	}
	if (!fits(2)) {
		return fail("the field state ends before its moved warps");
	}
	const auto moved = get(bytes, at, 2);
	if (moved > kMovableWarps || !fits(6 * moved)) {
		return fail("the field state has too many moved warps");
	}
	for (std::uint64_t i = 0; i < moved; ++i) {
		script::WarpMove w;
		w.index = static_cast<std::uint16_t>(get(bytes, at, 2));
		w.x = static_cast<std::uint16_t>(get(bytes, at, 2));
		w.z = static_cast<std::uint16_t>(get(bytes, at, 2));
		if (w.index >= kMovableWarps ||
			std::ranges::any_of(s.movedWarps, [&](const script::WarpMove &o) { return o.index == w.index; })) {
			return fail("the field state has a bad moved warp");
		}
		s.movedWarps.push_back(w);
	}
	const auto signs = get(bytes, at, 2);
	if (signs > kMovableSigns || !fits(6 * signs)) {
		return fail("the field state has too many moved signs");
	}
	for (std::uint64_t i = 0; i < signs; ++i) {
		script::WarpMove w;
		w.index = static_cast<std::uint16_t>(get(bytes, at, 2));
		w.x = static_cast<std::uint16_t>(get(bytes, at, 2));
		w.z = static_cast<std::uint16_t>(get(bytes, at, 2));
		if (std::ranges::any_of(s.movedSigns, [&](const script::WarpMove &o) { return o.index == w.index; })) {
			return fail("the field state has a sign moved twice");
		}
		s.movedSigns.push_back(w);
	}
	if (at != end) {
		return fail("the field state has bytes after its moved signs");
	}
	return s;
}

namespace {

std::array<std::int32_t, 3> drawnAt(std::int32_t x, std::int32_t z, std::int32_t y, Facing facing, Motion motion,
									std::uint16_t frame, std::uint16_t length) {
	constexpr std::int32_t kTile = FieldWorld::kTileUnits;
	std::int32_t px = x * kTile + kTile / 2, pz = z * kTile + kTile / 2;
	const bool moves = motion == Motion::Walk || motion == Motion::Run || motion == Motion::Hop ||
					   motion == Motion::Jump || motion == Motion::Slide || motion == Motion::Slope;
	if (moves && length > 0) {
		const auto [dx, dz] = ahead(facing);
		const std::int64_t tiles = motion == Motion::Jump ? kLedgeTiles : motion == Motion::Slide ? -1 : 1;
		const std::int32_t along = static_cast<std::int32_t>(tiles * kTile * frame / length);
		px += dx * along;
		pz += dz * along;
	}
	return {px, y, pz};
}

}  // namespace

std::array<std::int32_t, 3> cameraPosition(const FieldState &state) {
	if (state.focusStandIn) {
		const auto standIn = std::ranges::find(state.people, kStandInIndex, &Person::index);
		if (standIn != state.people.end()) {
			return position(*standIn);
		}
	}
	return position(state);
}

std::array<std::int32_t, 3> position(const FieldState &s) {
	if (s.climb) {
		// The climb's way to its next tile, from the frame it took the last one.
		const Climb &c = *s.climb;
		const std::uint16_t length = c.next == kClimbFirst ? kClimbFirst
									 : c.next == kClimbFirst + kClimbSecond ? kClimbSecond
									 : c.last ? kClimbLast : kClimbStep;
		const auto done = static_cast<std::uint16_t>(length - std::min<std::uint16_t>(length, c.next - c.elapsed));
		return drawnAt(s.x, s.z, s.y, s.facing, Motion::Walk, done, length);
	}
	return drawnAt(s.x, s.z, s.y, s.facing, s.motion, s.frame, s.length);
}

std::array<std::int32_t, 3> position(const Person &p) {
	if (p.motion == Motion::Push && p.length > 0) {
		// A pushed boulder slides 1/16 tile every 2 frames (field-movement.md, Strength).
		constexpr std::uint16_t kSlides = 16, kSlideFrames = 2;
		return drawnAt(p.x, p.z, p.y, p.facing, Motion::Walk, static_cast<std::uint16_t>((p.frame + 1) / kSlideFrames),
					   kSlides);
	}
	return drawnAt(p.x, p.z, p.y, p.facing, p.motion, p.frame, p.length);
}

Result<script::Files> scriptFiles(const rom::Image &image) {
	const fs::Tree tree(image);
	auto archive = tree.archive("fielddata/script/scr_seq.narc");
	if (!archive) {
		return fail("the script files: " + archive.error().message);
	}
	return script::Files([files = std::move(*archive)](std::uint16_t n) -> rom::Result<rom::Bytes> {
		auto m = files.member(n);
		if (!m) {
			return std::unexpected(rom::Error{m.error().message});
		}
		return *m;
	});
}

Result<std::unique_ptr<FieldSource>> romFieldSource(const rom::Image &image) {
	const fs::Tree tree(image);
	auto size = [&](const char *path) {
		auto a = tree.archive(path);
		return a ? a->size() : 0;
	};
	const formats::ZoneLimits limits{size("fielddata/areadata/area_data.narc"),
									 size("fielddata/mapmatrix/map_matrix.narc"), size("fielddata/script/scr_seq.narc"),
									 size("msgdata/pl_msg.narc"), size("fielddata/encountdata/pl_enc_data.narc"),
									 size("fielddata/eventdata/zone_event.narc")};
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return fail("the ARM9 code lies outside the ROM");
	}
	const rom::Bytes code = image.bytes().subspan(arm9.romOffset, arm9.size);
	auto zones = formats::readZones(code, limits);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	constexpr std::size_t kTownSize = 16;
	if (!rom::fits(code, kTowns.offset, kTownCount * kTownSize)) {
		return fail("the heal point table lies outside the ARM9 code");
	}
	std::vector<Town> towns;
	for (std::size_t i = 0; i < kTownCount; ++i) {
		const std::size_t at = kTowns.offset + i * kTownSize;
		towns.push_back({rom::le16(code, at + 6), rom::le16(code, at + 8), rom::le16(code, at + 0xA), code[at + 0xD] != 0,
						 rom::le16(code, at + 0xE)});
	}
	auto grids = rom::codeAt(image, kGymGrid, kGymGrids * kGymGridCells);
	if (!grids) {
		return fail("the Eterna Gym's grids: " + grids.error().message);
	}
	GymGrid gym{kGymZone, {grids->begin(), grids->end()}};
	auto walkways = readWalkways(image);
	if (!walkways) {
		return std::unexpected(walkways.error());
	}
	auto listed = readListed(image);
	if (!listed) {
		return std::unexpected(listed.error());
	}
	return std::make_unique<RomSource>(image, std::move(*zones), std::move(towns), std::move(gym), std::move(*walkways),
									   std::move(*listed));
}

Result<ListedRecords> parseListed(std::span<const std::uint8_t> code, std::uint32_t base) {
	constexpr std::size_t kPointer = 4, kPair = 8;
	// The offset a pointer leads to, if `size` bytes lie there.
	const auto at = [&](std::uint32_t pointer, std::size_t size) -> Result<std::size_t> {
		if (pointer < base || !rom::fits(code, pointer - base, size)) {
			return fail(std::format("pointer {:#x} leads outside overlay 9", pointer));
		}
		return std::size_t{pointer - base};
	};
	ListedRecords out;
	for (std::size_t n = 0;; ++n) {
		if (n == kMostListedZones) {
			return fail(std::format("the table has no end in {} zones", kMostListedZones));
		}
		const std::size_t pair = kListedTable + n * kPair;
		if (!rom::fits(code, pair, kPair)) {
			return fail("the table runs past the overlay's end");
		}
		const std::uint32_t zone = rom::le32(code, pair), list = rom::le32(code, pair + kPointer);
		if (list == 0) {
			return out;
		}
		if (zone > kMostU16 || out.contains(static_cast<std::uint16_t>(zone))) {
			return fail(std::format("zone {} is out of range or twice in the table", zone));
		}
		auto &records = out[static_cast<std::uint16_t>(zone)];
		for (std::size_t i = 0;; ++i) {
			if (i == kMostListed) {
				return fail(std::format("zone {}'s list has no end in {} records", zone, kMostListed));
			}
			auto entry = at(list + static_cast<std::uint32_t>(i * kPointer), kPointer);
			if (!entry) {
				return std::unexpected(entry.error());
			}
			const std::uint32_t pointer = rom::le32(code, *entry);
			if (pointer == 0) {
				break;
			}
			auto r = at(pointer, kListedRecordSize);
			if (!r) {
				return std::unexpected(r.error());
			}
			const std::uint16_t kind = rom::le16(code, *r);
			if (kind >= kListedKinds) {
				return fail(std::format("zone {} record {}: condition kind {}", zone, i, kind));
			}
			const std::size_t p = *r + kListedPersonAt;
			formats::Person e;
			e.id = rom::le16(code, p);
			e.look = rom::le16(code, p + 2);
			e.movement = rom::le16(code, p + 4);
			e.kind = rom::le16(code, p + 6);
			e.flag = rom::le16(code, p + 8);
			e.script = rom::le16(code, p + 10);
			e.facing = rom::le16(code, p + 12);
			e.parameter = rom::le16(code, p + 14);
			e.unknown16 = rom::le16(code, p + 16);
			e.rangeX = rom::le16(code, p + 20);
			e.rangeZ = rom::le16(code, p + 22);
			e.x = rom::le16(code, p + 24);
			e.z = rom::le16(code, p + 26);
			e.height = rom::le16(code, p + 30);
			records.push_back({static_cast<ListedWhen>(kind), rom::le16(code, *r + 2), e});
		}
	}
}

Result<bool> listedUp(const ListedRecord &record, const script::ScriptState &scripts, bool added) {
	// A variable the condition compares with its value.
	const auto compared = [&](std::uint16_t id, auto holds) -> Result<bool> {
		auto v = script::variable(scripts, id);
		if (!v) {
			return fail(std::format("a listed person's condition: {}", v.error().message));
		}
		return holds(*v);
	};
	const bool bit =
		record.value < std::numeric_limits<std::uint32_t>::digits && (kDistortionBits >> record.value & 1) != 0;
	switch (record.when) {
	case ListedWhen::Always:
		return true;
	case ListedWhen::BitClear:
		return !bit;
	case ListedWhen::BitSet:
		return bit;
	case ListedWhen::ProgressIs:
		return compared(kProgressVariable, [&](std::uint16_t v) { return v == record.value; });
	case ListedWhen::ProgressAtMost:
		return compared(kProgressVariable, [&](std::uint16_t v) { return v <= record.value; });
	case ListedWhen::ProgressAtLeast:
		return compared(kProgressVariable, [&](std::uint16_t v) { return v >= record.value; });
	case ListedWhen::Added:
		return added;
	case ListedWhen::FlagClear:
		return fail("a listed person's flag condition (kind 7) is not read");
	case ListedWhen::StageIs:
		return compared(kStageVariable, [&](std::uint16_t v) { return v == record.value; });
	}
	return fail("an unknown listed condition");
}

Result<WalkwayRooms> parseWalkways(std::span<const std::uint8_t> code, std::uint32_t base) {
	// The bytes a pointer leads to, if `size` of them lie in the code.
	const auto at = [&](std::uint32_t pointer, std::size_t size) -> Result<std::size_t> {
		if (pointer < base || !rom::fits(code, pointer - base, size)) {
			return fail(std::format("the walkways' pointer {:#x} leads outside overlay 8", pointer));
		}
		return std::size_t{pointer - base};
	};
	const std::size_t pointers = 4 * std::size_t{script::kWalkwayRooms};
	if (!rom::fits(code, kWalkwayProps, pointers) || !rom::fits(code, kWalkwayRects, pointers) ||
		!rom::fits(code, kWalkwayLists, kWalkwayListSize * script::kWalkwayRooms)) {
		return fail("the walkways' tables lie past overlay 8's end");
	}
	WalkwayRooms rooms;
	for (std::size_t n = 0; n < script::kWalkwayRooms; ++n) {
		WalkwayRoom &room = rooms[n];
		auto props = at(rom::le32(code, kWalkwayProps + 4 * n), kWalkwayPropCounts[n] * kWalkwayPropSize);
		if (!props) {
			return std::unexpected(props.error());
		}
		for (std::size_t i = 0; i < kWalkwayPropCounts[n]; ++i) {
			const std::size_t p = *props + i * kWalkwayPropSize;
			room.props.push_back({rom::le32(code, p), code[p + 4], code[p + 5], code[p + 6], code[p + 7]});
		}
		const std::size_t list = kWalkwayLists + n * kWalkwayListSize;
		const std::uint32_t count = rom::le32(code, list);
		std::size_t rects = 0;
		for (std::size_t r = 0; r < script::kRotations; ++r) {
			auto indices = at(rom::le32(code, list + 4 + 4 * r), count);
			if (!indices) {
				return std::unexpected(indices.error());
			}
			room.blocking[r].assign(code.begin() + static_cast<std::ptrdiff_t>(*indices),
									code.begin() + static_cast<std::ptrdiff_t>(*indices + count));
			for (const std::uint8_t i : room.blocking[r]) {
				rects = std::max(rects, std::size_t{i} + 1);
			}
		}
		auto first = at(rom::le32(code, kWalkwayRects + 4 * n), rects * kWalkwayRectSize);
		if (!first) {
			return std::unexpected(first.error());
		}
		for (std::size_t i = 0; i < rects; ++i) {
			const std::size_t r = *first + i * kWalkwayRectSize;
			room.rects.push_back({code[r], code[r + 1], code[r + 2], code[r + 3]});
		}
	}
	return rooms;
}

Result<WalkwayRooms> readWalkways(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kWalkwayOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("the walkways' overlay 8 is missing");
	}
	auto code = rom::codeAt(image, {kWalkwayOverlay, 0}, ov->ramSize);
	if (!code) {
		return fail("the walkways' overlay: " + code.error().message);
	}
	auto rooms = parseWalkways(*code, ov->ramAddress);
	if (!rooms) {
		return fail("the walkways: " + rooms.error().message);
	}
	return rooms;
}

std::int64_t walkwaysInput(const script::ScriptState &scripts) {
	if (!scripts.walkways) {
		return kNoWalkways;
	}
	return std::int64_t{scripts.walkways->room} * script::kRotations + scripts.walkways->rotation;
}

FieldWorld::FieldWorld(std::unique_ptr<FieldSource> source) : source_(std::move(source)) {}

Result<const FieldGrid *> FieldWorld::gridFor(std::uint16_t zone) {
	if (!gridOf_.contains(zone)) {
		auto number = source_->gridOf(zone);
		if (!number) {
			return std::unexpected(number.error());
		}
		gridOf_[zone] = *number;
	}
	const std::uint16_t number = gridOf_[zone];
	if (!grids_.contains(number)) {
		auto grid = source_->grid(number);
		if (!grid) {
			return std::unexpected(grid.error());
		}
		if (grid->blocks.size() != std::size_t{grid->width} * grid->height ||
			(!grid->zones.empty() && grid->zones.size() != grid->blocks.size())) {
			return fail("grid " + std::to_string(number) + ": planes of the wrong size");
		}
		grids_[number] = std::move(*grid);
	}
	return &grids_[number];
}

Result<const std::vector<formats::Warp> *> FieldWorld::warpsOf(std::uint16_t zone) {
	if (!warps_.contains(zone)) {
		auto w = source_->warps(zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		warps_[zone] = std::move(*w);
	}
	return &warps_[zone];
}

namespace {

// The cell and the tile within its block, if the tile is on the grid.
struct Place {
	std::size_t cell = 0;
	std::int32_t lx = 0, lz = 0;
};

std::optional<Place> placeOf(const FieldGrid &g, std::int32_t x, std::int32_t z) {
	if (x < 0 || z < 0 || x >= g.width * kBlockTiles || z >= g.height * kBlockTiles) {
		return std::nullopt;
	}
	return Place{static_cast<std::size_t>(z / kBlockTiles) * g.width + static_cast<std::size_t>(x / kBlockTiles),
				 x % kBlockTiles, z % kBlockTiles};
}

}  // namespace

Result<std::int64_t> FieldWorld::permission(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || !(*g)->blocks[at->cell]) {
		return none;
	}
	// Rows by z (maps.md).
	return (*g)->blocks[at->cell]->permissions[static_cast<std::size_t>(at->lz * kBlockTiles + at->lx)];
}

Result<bool> FieldWorld::gymBlocks(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int64_t count) {
	if (!gym_) {
		auto read = source_->gymGrid();
		if (!read) {
			return std::unexpected(read.error());
		}
		if (read->cells.size() != kGymGrids * kGymGridCells) {
			return fail(std::format("the Eterna Gym's grids hold {} bytes", read->cells.size()));
		}
		gym_ = std::move(*read);
	}
	const std::int32_t gx = x - kGymGridX, gz = z - kGymGridZ;
	if (zone != gym_->zone || count < 0 || count >= std::int64_t{kGymGrids} || gx < 0 || gz < 0 || gx >= kGymGridSide ||
		gz >= kGymGridSide) {
		return false;
	}
	return gym_->cells[static_cast<std::size_t>(count) * kGymGridCells + static_cast<std::size_t>(gz * kGymGridSide + gx)] != 0;
}

Result<bool> FieldWorld::walkwayBlocks(std::int32_t x, std::int32_t z, std::int64_t input) {
	if (input < 0 || input >= std::int64_t{script::kWalkwayRooms} * script::kRotations) {
		return false;
	}
	if (!walkways_) {
		auto read = source_->walkways();
		if (!read) {
			return std::unexpected(read.error());
		}
		walkways_ = std::move(*read);
	}
	const WalkwayRoom &room = (*walkways_)[static_cast<std::size_t>(input / script::kRotations)];
	for (const std::uint8_t i : room.blocking[static_cast<std::size_t>(input % script::kRotations)]) {
		if (i >= room.rects.size()) {
			return fail(std::format("the walkways list rectangle {} of {}", i, room.rects.size()));
		}
		const WalkwayRect &r = room.rects[i];
		if (x >= r.x && x < r.x + r.width && z >= r.z && z < r.z + r.depth) {
			return true;
		}
	}
	return false;
}

Result<std::optional<std::uint16_t>> FieldWorld::doorAt(std::uint16_t zone, std::int32_t x, std::int32_t z,
															  std::span<const std::uint32_t> doors) {
	return propIn(zone, {x - 1, x + 2}, {z, z + 1}, doors);
}

Result<std::optional<std::uint16_t>> FieldWorld::propOn(std::uint16_t zone, std::int32_t x, std::int32_t z,
															  std::span<const std::uint32_t> models) {
	return propIn(zone, {x, x}, {z, z}, models);
}

Result<std::optional<std::uint16_t>> FieldWorld::propIn(std::uint16_t zone, std::array<std::int32_t, 2> xs,
															  std::array<std::int32_t, 2> zs,
															  std::span<const std::uint32_t> models) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const FieldGrid &grid = **g;
	// A placement may lie past its block's edge (maps.md), so the blocks beside the range are searched too.
	const auto blockOf = [](std::int32_t t) { return t < 0 ? -1 : t / kBlockTiles; };
	for (std::int32_t bz = blockOf(zs[0]) - 1; bz <= blockOf(zs[1]) + 1; ++bz) {
		for (std::int32_t bx = blockOf(xs[0]) - 1; bx <= blockOf(xs[1]) + 1; ++bx) {
			if (bx < 0 || bz < 0 || bx >= grid.width || bz >= grid.height) {
				continue;
			}
			const auto &block = grid.blocks[static_cast<std::size_t>(bz) * grid.width + static_cast<std::size_t>(bx)];
			if (!block) {
				continue;
			}
			for (const formats::Placement &p : block->placements) {
				if (std::ranges::find(models, p.model) == models.end()) {
					continue;
				}
				// From the block's centre in 20.12 units to the tile, 16 units a tile.
				constexpr std::int64_t kToCorner = kHalfBlock << kFractionBits;
				const std::int64_t tx = bx * kBlockTiles + ((std::int64_t{p.position[0]} + kToCorner) >> kTileBits);
				const std::int64_t tz = bz * kBlockTiles + ((std::int64_t{p.position[2]} + kToCorner) >> kTileBits);
				if (tx >= xs[0] && tx <= xs[1] && tz >= zs[0] && tz <= zs[1]) {
					return static_cast<std::uint16_t>(p.model);
				}
			}
		}
	}
	return std::nullopt;
}

Result<std::int64_t> FieldWorld::height(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || !(*g)->blocks[at->cell]) {
		return noHeight;
	}
	const formats::HeightMap &h = (*g)->blocks[at->cell]->heights;
	// The tile's middle, from the block's centre (maps.md: plates are in the block's own units, from its centre).
	const auto middle = [](std::int64_t t) { return (t * kTileSize + kTileSize / 2 - kHalfBlock) << kFractionBits; };
	const std::int64_t px = middle(at->lx), pz = middle(at->lz);
	const auto strip = std::ranges::find_if(h.strips, [&](const formats::Strip &s) { return s.value >= pz; });
	if (strip == h.strips.end()) {
		return noHeight;
	}
	std::int64_t best = noHeight;
	for (std::size_t k = strip->first; k < std::size_t{strip->first} + strip->count && k < h.access.size(); ++k) {
		if (h.access[k] >= h.plates.size()) {
			continue;
		}
		const formats::Plate &p = h.plates[h.access[k]];
		if (p.low >= h.points.size() || p.high >= h.points.size() || p.normal >= h.normals.size() ||
			p.constant >= h.constants.size()) {
			continue;
		}
		const auto &lo = h.points[p.low], &hi = h.points[p.high];
		if (px < lo[0] || px > hi[0] || pz < lo[1] || pz > hi[1]) {
			continue;
		}
		const auto &n = h.normals[p.normal];
		if (n[1] == 0) {
			continue;
		}
		// n . (x, y, z) + d = 0 (maps.md, Height).
		const std::int64_t sum = (n[0] * px + n[2] * pz) / kOneUnit + h.constants[p.constant];
		const std::int64_t plateY = -sum * kOneUnit / n[1];
		if (best == noHeight || std::abs(plateY - y) < std::abs(best - y)) {
			best = plateY;
		}
	}
	return best;
}

Result<std::int64_t> FieldWorld::zoneAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || (*g)->zones.empty()) {
		return zone;
	}
	return (*g)->zones[at->cell];
}

Result<std::int64_t> FieldWorld::warpAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto w = warpsOf(zone);
	if (!w) {
		return std::unexpected(w.error());
	}
	for (std::size_t i = 0; i < (*w)->size(); ++i) {
		if ((**w)[i].x == x && (**w)[i].z == z) {
			return static_cast<std::int64_t>(i);
		}
	}
	return none;
}

Result<formats::Warp> FieldWorld::warp(std::uint16_t zone, std::int64_t index) {
	auto w = warpsOf(zone);
	if (!w) {
		return std::unexpected(w.error());
	}
	if (index < 0 || static_cast<std::size_t>(index) >= (*w)->size()) {
		return fail("zone " + std::to_string(zone) + " has no warp " + std::to_string(index));
	}
	return (**w)[static_cast<std::size_t>(index)];
}

// Looks from here on name a saved variable, which holds the look (looks.md).
constexpr std::uint16_t kFirstVariableLook = 101, kLastVariableLook = 116, kFirstLookVariable = 0x4020;

Result<std::optional<Person>> FieldWorld::personOf(std::uint16_t zone, std::size_t index, const formats::Person &e,
												   const script::ScriptState &scripts) {
	auto flagged = script::flag(scripts, e.flag);
	if (!flagged) {
		return fail(std::format("zone {} person {}: {}", zone, index, flagged.error().message));
	}
	if (*flagged) {
		return std::nullopt;
	}
	Person p;
	p.index = static_cast<std::uint16_t>(index);
	p.id = e.id;
	p.flag = e.flag;
	p.look = e.look;
	p.movement = e.movement;
	if (e.look >= kFirstVariableLook && e.look <= kLastVariableLook) {
		auto look = script::variable(scripts, static_cast<std::uint16_t>(kFirstLookVariable + e.look - kFirstVariableLook));
		if (!look) {
			return fail(std::format("zone {} person {}: {}", zone, index, look.error().message));
		}
		p.look = *look;
	}
	p.x = e.x;
	p.z = e.z;
	p.facing = e.facing <= value(Facing::Right) ? static_cast<Facing>(e.facing) : Facing::Down;
	// The event's height word as the high half of a 16.16 value (events.md), then the ground nearest it.
	const std::int32_t given = static_cast<std::int32_t>(static_cast<std::int16_t>(e.height)) * static_cast<std::int32_t>(kOneUnit);
	auto ground = height(zone, p.x, p.z, given);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	p.grounded = *ground != noHeight;
	p.y = p.grounded ? static_cast<std::int32_t>(*ground) : given;
	return p;
}

Result<std::vector<Person>> FieldWorld::people(std::uint16_t zone, const script::ScriptState &scripts) {
	auto events = source_->people(zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	std::vector<Person> out;
	for (std::size_t i = 0; i < events->size(); ++i) {
		auto p = personOf(zone, i, (*events)[i], scripts);
		if (!p) {
			return std::unexpected(p.error());
		}
		if (*p) {
			out.push_back(**p);
		}
	}
	// The listed people whose condition holds, the first record of an id that is up (field-movement.md, Listed
	// people).
	auto records = listed(zone);
	if (!records) {
		return std::unexpected(records.error());
	}
	for (std::size_t i = 0; i < records->size(); ++i) {
		const ListedRecord &r = (*records)[i];
		auto p = listedPerson(zone, i, r, scripts, false);
		if (!p) {
			return std::unexpected(p.error());
		}
		if (*p && std::ranges::find(out, r.person.id, &Person::id) == out.end()) {
			out.push_back(**p);
		}
	}
	return out;
}

Result<formats::Person> FieldWorld::talkEvent(std::uint16_t zone, std::uint16_t index) {
	if (index >= kFirstListedIndex) {
		auto records = listed(zone);
		if (!records) {
			return std::unexpected(records.error());
		}
		const std::size_t at = std::size_t{index} - kFirstListedIndex;
		if (at >= records->size()) {
			return fail(std::format("zone {} has no listed person {}", zone, at));
		}
		return (*records)[at].person;
	}
	auto events = source_->people(zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	if (index >= events->size()) {
		return fail(std::format("zone {} has no person {}", zone, index));
	}
	return (*events)[index];
}

Result<std::uint16_t> FieldWorld::talkScript(std::uint16_t zone, std::uint16_t index) {
	auto e = talkEvent(zone, index);
	if (!e) {
		return std::unexpected(e.error());
	}
	return e->script;
}

Result<std::optional<Person>> FieldWorld::listedPerson(std::uint16_t zone, std::size_t index, const ListedRecord &r,
														const script::ScriptState &scripts, bool added) {
	auto up = listedUp(r, scripts, added);
	if (!up) {
		return std::unexpected(up.error());
	}
	if (!*up) {
		return std::nullopt;
	}
	return personOf(zone, kFirstListedIndex + index, r.person, scripts);
}

Result<std::vector<ListedRecord>> FieldWorld::listed(std::uint16_t zone) {
	auto own = source_->listedPeople(zone);
	if (!own || zone == kMostU16) {
		return own;
	}
	auto next = source_->listedPeople(static_cast<std::uint16_t>(zone + 1));
	if (!next) {
		return std::unexpected(next.error());
	}
	own->insert(own->end(), next->begin(), next->end());
	return own;
}

Result<void> FieldWorld::enter(FieldState &state) {
	return enter(state, script::ScriptState{});
}

Result<void> FieldWorld::enter(FieldState &state, const script::ScriptState &scripts, std::span<const Person> carried) {
	auto p = people(state.zone, scripts);
	if (!p) {
		return std::unexpected(p.error());
	}
	state.people = std::move(*p);
	state.people.insert(state.people.end(), carried.begin(), carried.end());
	auto weather = source_->weather(state.zone);
	if (!weather) {
		return std::unexpected(weather.error());
	}
	state.weather = *weather;
	state.templates.clear();
	state.warps.clear();
	state.movedWarps.clear();
	state.movedSigns.clear();
	return {};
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
		{"zone_at", 3, [=, this](Args a) { return toLua(zoneAt(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"warp_at", 3, [=, this](Args a) { return toLua(warpAt(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"warp_zone", 2, [=](Args a) { return warpField(a, WarpZone); }},
		{"warp_arrival", 2, [=](Args a) { return warpField(a, WarpArrival); }},
		{"warp_x", 2, [=](Args a) { return warpField(a, WarpX); }},
		{"is_water", 1,
		 [](Args a) -> std::expected<std::int64_t, lua::Error> {
			 return a[0] >= 0 && a[0] <= UINT8_MAX && isWater(static_cast<std::uint8_t>(a[0])) ? 1 : 0;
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
		if (p.id == id && !p.hidden) {
			return p.flag;
		}
	}
	return std::nullopt;
}

Result<void> FieldWorld::place(FieldState &state, script::ScriptState &scripts) {
	const auto moves = std::exchange(scripts.templateMoves, {});
	const auto additions = std::exchange(scripts.additions, {});
	if (!moves.empty() || !additions.empty()) {
		auto events = source_->people(state.zone);
		if (!events) {
			return std::unexpected(events.error());
		}
		const auto first = [&](std::uint16_t id, bool scripted) {
			return std::ranges::find_if(*events, [&](const formats::Person &e) {
				return e.id == id && (!scripted || e.script != formats::Person::noScript);
			});
		};
		const auto keep = [&](const script::TemplateMove &m) {
			if (first(m.id, false) == events->end()) {
				return;  // the game changes nothing for an id with no template
			}
			const auto kept = std::ranges::find_if(state.templates,
												   [&](const script::TemplateMove &o) { return o.id == m.id && o.what == m.what; });
			if (kept == state.templates.end()) {
				state.templates.push_back(m);
			} else {
				*kept = m;
			}
		};
		std::size_t kept = 0;
		for (const script::Addition &a : additions) {
			for (; kept < a.after && kept < moves.size(); ++kept) {
				keep(moves[kept]);
			}
			// The first template with the id and a script; a template a script cannot run is never placed.
			const auto e = first(a.id, true);
			if (e == events->end()) {
				continue;
			}
			formats::Person from = *e;
			// 390, 392 and 393 changed the first template with the id, which may be one 100 does not take.
			if (first(a.id, false) == e) {
				for (const script::TemplateMove &t : state.templates) {
					if (t.id != a.id) {
						continue;
					}
					if (t.what == script::TemplateMove::What::Tile) {
						from.x = t.x;
						from.z = t.z;
					} else if (t.what == script::TemplateMove::What::Movement) {
						from.movement = t.movement;
					} else {
						from.facing = t.movement;
					}
				}
			}
			auto p = personOf(state.zone, static_cast<std::size_t>(e - events->begin()), from, scripts);
			if (!p) {
				return std::unexpected(p.error());
			}
			if (*p) {
				state.people.push_back(**p);
			}
		}
		for (; kept < moves.size(); ++kept) {
			keep(moves[kept]);
		}
	}
	// 785 and 786 (script-commands/700-799.md, Commands 785 and 786): 785 puts up the first listed record of the id whose
	// condition holds, nothing for an id already up; 786 takes a listed person away. An id with no such record or
	// person changes nothing, as the game's error routine does. The game's frame before a new person is not kept (O131).
	const auto listedChanges = std::exchange(scripts.listedPeople, {});
	if (!listedChanges.empty()) {
		auto records = listed(state.zone);
		if (!records) {
			return std::unexpected(records.error());
		}
		for (const script::ListedPerson &c : listedChanges) {
			if (c.remove) {
				std::erase_if(state.people, [&](const Person &p) { return p.id == c.id && p.index >= kFirstListedIndex; });
				continue;
			}
			if (std::ranges::any_of(state.people, [&](const Person &p) { return p.id == c.id && !p.hidden; })) {
				continue;
			}
			for (std::size_t i = 0; i < records->size(); ++i) {
				if ((*records)[i].person.id != c.id) {
					continue;
				}
				auto p = listedPerson(state.zone, i, (*records)[i], scripts, true);
				if (!p) {
					return std::unexpected(p.error());
				}
				if (*p) {
					state.people.push_back(**p);
					break;
				}
			}
		}
	}
	// 693 (script-commands/600-699.md, Command 693): the escape location becomes the tile given, facing down.
	if (const auto point = std::exchange(scripts.escapePoint, std::nullopt)) {
		state.escape = Location{point->zone, point->x, point->z, Facing::Down};
	}
	// 433 and 434 (script-commands/400-499.md, Commands 433 and 434): show or hide the person with the id in drawing
	// only.
	for (const script::PersonShown &shown : std::exchange(scripts.peopleShown, {})) {
		for (Person &p : state.people) {
			if (p.id == shown.id && !p.hidden) {
				p.unseen = !shown.shown;
			}
		}
	}
	const auto changes = std::exchange(scripts.warpChanges, {});
	if (!changes.empty()) {
		auto w = warpsOf(state.zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		for (const script::WarpChange &c : changes) {
			if (c.index >= (*w)->size()) {
				continue;  // the game writes past the zone's warps (O68)
			}
			const auto kept = std::ranges::find_if(state.warps, [&](const script::WarpChange &o) { return o.index == c.index; });
			if (kept == state.warps.end()) {
				state.warps.push_back(c);
			} else {
				*kept = c;
			}
		}
	}
	const auto warpMoves = std::exchange(scripts.warpMoves, {});
	if (!warpMoves.empty()) {
		auto w = warpsOf(state.zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		for (const script::WarpMove &m : warpMoves) {
			if (m.index >= (*w)->size()) {
				continue;  // the game writes past the zone's warps (O68)
			}
			if (m.index >= kMovableWarps) {
				return fail(std::format("394 moves warp {} of zone {}; the field rules take warps 0-{}", m.index,
										state.zone, kMovableWarps - 1));
			}
			const auto kept = std::ranges::find_if(state.movedWarps, [&](const script::WarpMove &o) { return o.index == m.index; });
			if (kept == state.movedWarps.end()) {
				state.movedWarps.push_back(m);
			} else {
				*kept = m;
			}
		}
	}
	for (const script::WarpMove &m : std::exchange(scripts.signMoves, {})) {
		const auto kept = std::ranges::find_if(state.movedSigns, [&](const script::WarpMove &o) { return o.index == m.index; });
		if (kept != state.movedSigns.end()) {
			*kept = m;
		} else if (state.movedSigns.size() < kMovableSigns) {
			state.movedSigns.push_back(m);
		} else {
			return fail(std::format("395 moves a sign past the {} the field keeps", kMovableSigns));
		}
	}
	const auto asked = std::exchange(scripts.placements, {});
	for (const script::Placement &pl : asked) {
		const std::int32_t x = pl.x, z = pl.z;
		// y counts half tiles (script-commands/300-399.md, Command 391).
		const std::int32_t given = static_cast<std::int32_t>(pl.y) << 15;
		auto ground = height(state.zone, x, z, given);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		const bool grounded = *ground != noHeight;
		const std::int32_t y = grounded ? static_cast<std::int32_t>(*ground) : given;
		const auto facing = static_cast<Facing>(pl.facing);
		if (pl.id == kPlayerId) {
			state.x = x;
			state.z = z;
			state.y = y;
			state.facing = facing;
			state.motion = Motion::Stand;
			state.frame = state.length = 0;
			continue;
		}
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return p.id == pl.id && !p.hidden; });
		if (who == state.people.end()) {
			return fail(std::format("391 on id {}, whom no one present has", pl.id));
		}
		who->x = x;
		who->z = z;
		who->y = y;
		who->grounded = grounded;
		who->facing = facing;
		who->motion = Motion::Stand;
		who->frame = who->length = 0;
	}
	// 396 (script-commands/500-599.md, Command 396): the person, or the player, turns at once, with no step.
	for (const script::Turn &t : std::exchange(scripts.turns, {})) {
		const auto facing = static_cast<Facing>(t.facing);
		if (t.id == kPlayerId) {
			state.facing = facing;
			continue;
		}
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return p.id == t.id && !p.hidden; });
		if (who == state.people.end()) {
			return fail(std::format("396 on id {}, whom no one present has", t.id));
		}
		who->facing = facing;
	}
	// 714 (script-commands/700-799.md, Commands 713 and 714): the Eterna Gym's turn is shown at once. The game walks
	// the player, turns the clock and opens a door first, and its walkable tiles follow the count (O107).
	scripts.gymTurn.reset();
	// 200 (script-commands/200-299.md, Command 200): on or off the bike at once, standing still. Getting off leaves a
	// surfer surfing.
	if (const auto bike = std::exchange(scripts.bikeAsked, std::nullopt)) {
		if (*bike) {
			state.ride = Ride::Bike;
		} else if (state.ride == Ride::Bike) {
			state.ride = Ride::Walk;
		}
		state.speed = 0;
	}
	// 192 (script-commands/100-199.md, Command 192): the rules give the hop its length (field-movement.md, Surfing).
	if (std::exchange(scripts.surfAsked, false)) {
		state.ride = Ride::Surf;
		state.motion = Motion::Hop;
		state.frame = state.length = 0;
	}
	// 191 (script-commands/100-199.md, Command 191): a tile at a time on fixed frames, the second tile whatever it is,
	// then on while the tile ahead is a wall for the facing, then the tile past it; the mount ends with the last.
	if (std::exchange(scripts.climbAsked, false)) {
		state.climb = Climb{0, kClimbFirst, false};
	} else if (state.climb && ++state.climb->elapsed == state.climb->next) {
		Climb &c = *state.climb;
		const auto [dx, dz] = ahead(state.facing);
		state.x += dx;
		state.z += dz;
		auto ground = height(state.zone, state.x, state.z, state.y);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		if (*ground != noHeight) {
			state.y = static_cast<std::int32_t>(*ground);
		}
		if (c.last) {
			state.climb.reset();
			scripts.mount.reset();
		} else if (c.elapsed == kClimbFirst) {
			c.next = kClimbFirst + kClimbSecond;
		} else {
			auto beyond = permission(state.zone, state.x + dx, state.z + dz);
			if (!beyond) {
				return std::unexpected(beyond.error());
			}
			const bool wall = *beyond != none && isClimbWall(static_cast<std::uint8_t>(*beyond), state.facing);
			c.last = !wall;
			c.next = static_cast<std::uint16_t>(c.elapsed + (wall ? kClimbStep : kClimbLast));
		}
	}
	// Strength and 606's rounds end on entering another zone (field-movement.md, Strength).
	if (std::exchange(state.arrived, false)) {
		if (auto done = entered(state.zone, scripts); !done) {
			return done;
		}
	}
	// 195 and 196 (script-commands/100-199.md, Commands 195 and 196).
	if (std::exchange(scripts.clearWeather, false)) {
		state.weather = 0;
	}
	// 193 (script-commands/100-199.md, Command 193): two tiles ahead at once, on the ground there nearest the player's
	// height.
	if (std::exchange(scripts.waterfallAsked, false)) {
		const auto [dx, dz] = ahead(state.facing);
		const std::int32_t x = state.x + 2 * dx, z = state.z + 2 * dz;
		auto ground = height(state.zone, x, z, state.y);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		state.x = x;
		state.z = z;
		if (*ground != noHeight) {
			state.y = static_cast<std::int32_t>(*ground);
		}
		state.motion = Motion::Stand;
		state.frame = state.length = 0;
	}
	// 190 (script-commands/100-199.md, Command 190): at once, as a walked warp; the game's fade and load are not made
	// (O70).
	if (const auto to = std::exchange(scripts.warpTo, std::nullopt)) {
		auto ground = height(to->zone, to->x, to->z, 0);
		if (!ground) {
			return std::unexpected(ground.error());
		}
		state.previousZone = state.zone;
		state.zone = to->zone;
		state.x = to->x;
		state.z = to->z;
		state.y = *ground != noHeight ? static_cast<std::int32_t>(*ground) : 0;
		state.facing = static_cast<Facing>(to->facing);
		state.motion = Motion::Stand;
		state.frame = state.length = 0;
		state.talking.reset();
		state.scripted.clear();
		state.push.reset();
		if (auto placed = enter(state, scripts); !placed) {
			return std::unexpected(placed.error());
		}
		if (auto done = entered(state.zone, scripts); !done) {
			return done;
		}
	}
	return {};
}

Result<void> FieldWorld::entered(std::uint16_t zone, script::ScriptState &scripts) {
	// 606's rounds belong to the prop of the zone it ran in (script-commands/600-699.md, Commands 606 and 607).
	if (scripts.propRounds && scripts.propRounds->zone != zone) {
		scripts.propRounds.reset();
	}
	if (auto cleared = script::setFlag(scripts, strengthFlag, false); !cleared) {
		return fail(cleared.error().message);
	}
	auto towns = source_->towns();
	if (!towns) {
		return std::unexpected(towns.error());
	}
	const auto town = std::ranges::find_if(*towns, [&](const Town &t) { return t.zone == zone && t.opensOnEntry; });
	if (town != towns->end()) {
		if (auto opened = script::setFlag(scripts, static_cast<std::uint16_t>(firstTownFlag + town->number), true);
			!opened) {
			return fail(opened.error().message);
		}
	}
	return {};
}

Result<std::vector<Location>> FieldWorld::flyTowns(const script::ScriptState &scripts) {
	auto towns = source_->towns();
	if (!towns) {
		return std::unexpected(towns.error());
	}
	std::vector<Location> out;
	for (const Town &t : *towns) {
		auto open = script::flag(scripts, static_cast<std::uint16_t>(firstTownFlag + t.number));
		if (!open) {
			return fail(open.error().message);
		}
		if (*open) {
			out.push_back({t.zone, t.x, t.z, Facing::Down});
		}
	}
	return out;
}

bool anyUngrounded(const FieldState &state) {
	return std::ranges::any_of(state.people, [](const Person &p) { return !p.hidden && !p.grounded; });
}

std::optional<std::uint16_t> movementOf(const FieldState &state, std::uint16_t id) {
	// The game skips records with the hidden status bit, taken here as a person hidden by a script (game-scripts.md,
	// 685).
	if (id == kPlayerId) {
		return std::uint16_t{1};
	}
	for (const Person &p : state.people) {
		if (p.id == id && !p.hidden) {
			return p.movement;
		}
	}
	return std::nullopt;
}

bool isWater(std::uint8_t behaviour) {
	constexpr std::array<std::uint8_t, 16> kWater{0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x19, 0x22,
												 0x2A, 0x50, 0x51, 0x52, 0x53, 0x73, 0x78, 0x7C};
	return std::ranges::contains(kWater, behaviour);
}

namespace {

// The field move's script the faced tile's behaviour starts, if any (field-movement.md, Facing a field move's tile).
std::optional<std::uint16_t> facingScript(const FieldState &state, std::uint8_t behaviour, const Party &party) {
	constexpr std::uint8_t kWaterfall = 0x13;
	constexpr std::uint8_t kSurfBadge = 3;
	constexpr std::uint16_t kClimbScript = 10003, kSurfScript = 10004, kWaterfallScript = 10006;
	if (behaviour == kWaterfall) {
		return kWaterfallScript;
	}
	if (isClimbWall(behaviour, state.facing)) {
		return kClimbScript;
	}
	if (state.ride != Ride::Surf && isWater(behaviour) && (party.badges >> kSurfBadge & 1) != 0 && party.surfer) {
		return kSurfScript;
	}
	return std::nullopt;
}

}  // namespace

Result<bool> FieldWorld::talk(FieldState &state, script::ScriptState &scripts, const script::Files &files,
							  const Party &party) {
	if (state.motion != Motion::Stand || !scripts.contexts.empty()) {
		return false;
	}
	const auto [dx, dz] = ahead(state.facing);
	const std::int32_t x = state.x + dx, z = state.z + dz;
	// Starts script `number`; `what` names the starter in an error.
	const auto run = [&](std::uint16_t number, const std::string &what) -> Result<void> {
		if (auto started = startScript(state, scripts, files, number); !started) {
			return fail(std::format("zone {} {}: {}", state.zone, what, started.error().message));
		}
		return {};
	};
	const auto at =
		std::ranges::find_if(state.people, [&](const Person &p) { return !p.hidden && p.x == x && p.z == z; });
	if (at == state.people.end()) {
		auto permission = this->permission(state.zone, x, z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		const auto number =
			*permission == none ? std::nullopt : facingScript(state, static_cast<std::uint8_t>(*permission), party);
		if (!number) {
			return false;
		}
		if (auto ran = run(*number, std::format("tile ({}, {})", x, z)); !ran) {
			return std::unexpected(ran.error());
		}
		return true;
	}
	auto number = talkScript(state.zone, at->index);
	if (!number) {
		return std::unexpected(number.error());
	}
	if (*number == 0 || *number == formats::Person::noScript) {
		return false;
	}
	if (auto ran = run(*number, std::format("person {}", at->index)); !ran) {
		return std::unexpected(ran.error());
	}
	state.talking = at->index;
	return true;
}

Result<void> FieldWorld::startScript(const FieldState &state, script::ScriptState &scripts, const script::Files &files,
									 std::uint16_t number) {
	auto own = source_->zoneScripts(state.zone);
	if (!own) {
		return std::unexpected(own.error());
	}
	if (auto started = script::start(scripts, files, formats::resolveScript(number, own->file, own->messages));
		!started) {
		return fail(std::format("script {}: {}", number, started.error().message));
	}
	// The script's number, which command 228 reads; set only once the script has started.
	scripts.number = number;
	return {};
}

Result<bool> FieldWorld::outdoors(std::uint16_t zone) {
	auto grid = source_->gridOf(zone);
	if (!grid) {
		return std::unexpected(grid.error());
	}
	return *grid == 0;
}

Result<std::optional<std::uint16_t>> FieldWorld::levelScript(std::uint16_t zone, LevelKind kind,
															 const script::ScriptState &scripts) {
	if (!levels_.contains(zone)) {
		auto read = source_->levelScripts(zone);
		if (!read) {
			return std::unexpected(read.error());
		}
		levels_[zone] = std::move(*read);
	}
	const formats::LevelScripts &levels = levels_.at(zone);
	if (kind != LevelKind::Rows) {
		constexpr std::uint32_t kNumberMask = 0xFFFF;  // the game reads the value's low half
		const auto entry = std::ranges::find(levels.entries, static_cast<std::uint8_t>(kind),
											 &formats::LevelScripts::Entry::type);
		if (entry == levels.entries.end()) {
			return std::nullopt;
		}
		return static_cast<std::uint16_t>(entry->value & kNumberMask);
	}
	for (const formats::LevelScriptRow &row : levels.rows) {
		auto held = script::value(scripts, row.variable);
		auto wanted = held ? script::value(scripts, row.value) : held;
		if (!wanted) {
			return fail("zone " + std::to_string(zone) + "'s level script rows: " + wanted.error().message);
		}
		if (*held == *wanted) {
			return row.script;
		}
	}
	return std::nullopt;
}

Result<std::optional<std::uint16_t>> FieldWorld::trigger(const FieldState &state, const script::ScriptState &scripts) {
	auto triggers = source_->triggers(state.zone);
	if (!triggers) {
		return std::unexpected(triggers.error());
	}
	for (const formats::Trigger &t : *triggers) {
		if (state.x < t.x || state.x >= t.x + t.width || state.z < t.z || state.z >= t.z + t.depth) {
			continue;
		}
		auto held = script::variable(scripts, t.variable);
		if (!held) {
			return fail(std::format("zone {}'s trigger: {}", state.zone, held.error().message));
		}
		if (*held == t.value) {
			return t.script;
		}
	}
	return std::nullopt;
}

Result<BikeCheck> FieldWorld::bikeCheck(const FieldState &state, const script::ScriptState &scripts) {
	auto companion = script::flag(scripts, kCompanionFlag);
	auto keep = companion ? script::flag(scripts, kKeepBikeFlag) : companion;
	if (!keep) {
		return fail(keep.error().message);
	}
	auto here = permission(state.zone, state.x, state.z);
	auto flags = here ? source_->zoneFlags(state.zone) : std::unexpected(here.error());
	if (!flags) {
		return std::unexpected(flags.error());
	}
	// In the game's order: on the bike, a narrow bridge's tile, 0x76-0x7D, where the player cannot get off; the tiles
	// the bike cannot stand on, 3 and 0xA4-0xA7; and a zone without the bike's bit. The game's test of the player's
	// bit 8 is not kept (O112).
	constexpr std::uint16_t kBikesBit = 0x1000;
	constexpr std::uint8_t kBehaviourMask = 0xFF, kDeepGrass = 3, kFirstNoBike = 0xA4, kLastNoBike = 0xA7;
	constexpr std::uint8_t kFirstBridge = 0x76, kLastBridge = 0x7D;
	const auto behaviour = static_cast<std::uint8_t>(*here & kBehaviourMask);
	const bool noBikeTile = behaviour == kDeepGrass || (behaviour >= kFirstNoBike && behaviour <= kLastNoBike);
	const bool onBridge = state.ride == Ride::Bike && behaviour >= kFirstBridge && behaviour <= kLastBridge;
	return *companion                                                       ? BikeCheck::Companion
		   : *keep || onBridge                                              ? BikeCheck::CantGetOff
		   : noBikeTile || (*flags & kBikesBit) == 0 || state.ride == Ride::Surf ? BikeCheck::NotHere
																			 : BikeCheck::Allowed;
}

Result<void> FieldWorld::useBike(FieldState &state, script::ScriptState &scripts) {
	if (state.motion != Motion::Stand || !scripts.contexts.empty() || state.partyUse || state.climb) {
		return fail("the Bicycle while the player moves or a script runs");
	}
	auto allowed = bikeCheck(state, scripts);
	if (!allowed) {
		return std::unexpected(allowed.error());
	}
	if (*allowed != BikeCheck::Allowed) {
		return fail(std::format("the Bicycle is not allowed here (check {})", static_cast<int>(*allowed)));
	}
	if (state.ride == Ride::Bike) {
		state.ride = Ride::Walk;
		scripts.music.reset();
	} else {
		state.ride = Ride::Bike;
		scripts.music = script::kBikeMusic;
	}
	state.speed = 0;
	return {};
}

std::optional<PartyUse> partyUseOf(std::uint16_t move) {
	// The moves' numbers (moves.md).
	constexpr std::array<std::pair<std::uint16_t, PartyUse>, 6> kUses{{
		{19, PartyUse::Fly},
		{91, PartyUse::Dig},
		{100, PartyUse::Teleport},
		{148, PartyUse::Flash},
		{230, PartyUse::SweetScent},
		{432, PartyUse::Defog},
	}};
	const auto use = std::ranges::find(kUses, move, &std::pair<std::uint16_t, PartyUse>::first);
	return use == kUses.end() ? std::nullopt : std::optional{use->second};
}

Result<UseCheck> FieldWorld::check(const FieldState &state, const script::ScriptState &scripts, const Party &party,
								   PartyUse use) {
	auto flags = source_->zoneFlags(state.zone);
	if (!flags) {
		return std::unexpected(flags.error());
	}
	// The retire and park flags block Fly and Teleport, and the park flag Sweet Scent (field-movement.md, From the party
	// menu).
	constexpr std::uint16_t kRetireFlag = 0x967, kParkFlag = 0x979;
	std::array<bool, 3> on{};
	for (std::size_t i = 0; const std::uint16_t f : {kCompanionFlag, kRetireFlag, kParkFlag}) {
		auto set = script::flag(scripts, f);
		if (!set) {
			return fail(set.error().message);
		}
		on[i++] = *set;
	}
	const auto [companion, retire, park] = on;
	constexpr std::uint16_t kTypeMask = 0x7F, kDigBit = 0x4000, kFlyBit = 0x8000;
	constexpr std::uint8_t kCave = 3, kTypeOne = 1, kFlyBadge = 2, kDefogBadge = 4;
	const std::uint16_t type = *flags & kTypeMask;
	const bool fly = (*flags & kFlyBit) != 0;
	const auto badge = [&](std::uint8_t b) { return (party.badges >> b & 1) != 0; };
	switch (use) {
	case PartyUse::Fly:
		return !badge(kFlyBadge) ? UseCheck::NoBadge
			   : !fly           ? UseCheck::NotHere
			   : companion      ? UseCheck::Companion
			   : retire || park ? UseCheck::NotHere
								: UseCheck::Allowed;
	case PartyUse::Teleport:
		return !fly || type == kTypeOne ? UseCheck::NotHere
			   : companion             ? UseCheck::Companion
			   : retire || park        ? UseCheck::NotHere
									   : UseCheck::Allowed;
	case PartyUse::Dig:
	case PartyUse::EscapeRope:
		return type != kCave || (*flags & kDigBit) == 0 ? UseCheck::NotHere
			   : companion                            ? UseCheck::Companion
													  : UseCheck::Allowed;
	case PartyUse::SweetScent: return park ? UseCheck::NotHere : UseCheck::Allowed;
	case PartyUse::Flash: return state.weather == kDarkWeather ? UseCheck::Allowed : UseCheck::NotHere;
	case PartyUse::Defog:
		return !badge(kDefogBadge)             ? UseCheck::NoBadge
			   : state.weather == kFogWeather ? UseCheck::Allowed
											 : UseCheck::NotHere;
	}
	return fail("an unknown party menu use");
}

Result<void> FieldWorld::use(FieldState &state, script::ScriptState &scripts, const script::Files &files,
							 const Party &party, PartyUse use, std::uint8_t slot, std::optional<Location> to) {
	if (state.motion != Motion::Stand || !scripts.contexts.empty() || state.partyUse || state.climb) {
		return fail("a party menu use while the player moves or a script runs");
	}
	auto allowed = check(state, scripts, party, use);
	if (!allowed) {
		return std::unexpected(allowed.error());
	}
	if (*allowed != UseCheck::Allowed) {
		return fail(std::format("the party menu does not allow this use here (check {})", static_cast<int>(*allowed)));
	}
	switch (use) {
	case PartyUse::Flash:
	case PartyUse::Defog: {
		if (auto started = startScript(state, scripts, files, use == PartyUse::Flash ? kFlashScript : kDefogScript);
			!started) {
			return started;
		}
		if (auto set = script::setVariable(scripts, kPartySlotVariable, slot); !set) {
			return fail(set.error().message);
		}
		return {};
	}
	case PartyUse::Teleport:
		if (!to) {
			return fail("Teleport: no heal point to go to");
		}
		state.partyUse = Using{use, 0, *to};
		return {};
	case PartyUse::Dig:
	case PartyUse::EscapeRope:
		if (!state.escape) {
			return fail("Dig or the Escape Rope: no escape location yet");
		}
		state.partyUse = Using{use, 0, *state.escape};
		return {};
	case PartyUse::SweetScent: state.partyUse = Using{use, 0, {}}; return {};
	case PartyUse::Fly: {
		auto towns = flyTowns(scripts);
		if (!towns) {
			return std::unexpected(towns.error());
		}
		if (!to || !std::ranges::contains(*towns, *to)) {
			return fail("Fly: not to an open town's tile");
		}
		state.partyUse = Using{use, 0, *to};
		return {};
	}
	}
	return fail("an unknown party menu use");
}

namespace {

// What a movement moves: the player's part of the state or a person's.
struct Body {
	std::int32_t &x, &z;
	Facing &facing;
	bool &facingLocked;
	Motion &motion;
	std::uint16_t &frame, &length;
};

// Sets `body` as frame `elapsed` of the movement makes it (game-scripts.md, 94: a frame before the first action, each
// repeat its own frames, one after the last). A walk moves a tile on the last frame of each tile's share of the repeat.
// Returns whether it is done.
bool play(const Scripted &m, Body body) {
	std::uint32_t t = m.elapsed;
	if (t <= script::kMovementLead) {
		return false;
	}
	t -= script::kMovementLead;
	for (const script::MoveStep &st : m.steps) {
		const auto a = script::action(st.action);
		if (!a) {
			continue;  // refused by 94 and by load: not reached
		}
		for (std::uint16_t r = 0; r < st.count; ++r) {
			if (t > a->frames) {
				t -= a->frames;
				continue;
			}
			const auto f = static_cast<std::uint16_t>(t);
			const auto dir = static_cast<Facing>(a->direction);
			const Facing faced = body.facingLocked ? body.facing : dir;
			const bool last = f >= a->frames;
			switch (a->act) {
			case script::Act::Face:
				body.facing = faced;
				body.motion = Motion::Stand;
				break;
			case script::Act::Walk: {
				const auto per = static_cast<std::uint16_t>(a->frames / std::max<std::uint8_t>(a->tiles, 1));
				const bool tileDone = per > 0 && f % per == 0;
				body.facing = faced;
				body.motion = last ? Motion::Stand : Motion::Walk;
				body.frame = static_cast<std::uint16_t>(last || per == 0 ? 0 : f % per);
				body.length = static_cast<std::uint16_t>(last ? 0 : per);
				if (tileDone) {
					const auto [dx, dz] = ahead(dir);
					body.x += dx;
					body.z += dz;
				}
				break;
			}
			case script::Act::Turn:
				body.facing = faced;
				body.motion = last ? Motion::Stand : Motion::Turn;
				body.frame = last ? 0 : f;
				body.length = last ? 0 : a->frames;
				break;
			case script::Act::Wait:
				break;
			case script::Act::LockFacing:
				body.facingLocked = true;
				break;
			case script::Act::FreeFacing:
				body.facingLocked = false;
				break;
			}
			return false;
		}
	}
	return t >= script::kMovementTail;
}

}  // namespace

std::uint16_t liftSteps(const LiftRide &ride) {
	const script::LiftRow &row = script::kLifts.at(ride.row);
	const std::uint16_t units = row.height[1] - row.height[0];
	// The League's lift goes up only, two units a step.
	return row.league ? units / 2 : units;
}

std::uint16_t liftLastStep(const LiftRide &ride) {
	return static_cast<std::uint16_t>(kLiftFirstStep + kLiftStepFrames * (liftSteps(ride) - 1));
}

std::int32_t liftHeight(const LiftRide &ride) {
	const script::LiftRow &row = script::kLifts.at(ride.row);
	const std::int32_t to = std::int32_t{row.height[ride.floor]} * kLiftStep;
	if (ride.elapsed == kLiftStill || ride.elapsed >= liftLastStep(ride)) {
		return to;
	}
	const std::int32_t from = std::int32_t{row.height[1 - ride.floor]} * kLiftStep;
	const std::int32_t steps =
		ride.elapsed < kLiftFirstStep ? 0 : (ride.elapsed - kLiftFirstStep) / kLiftStepFrames + 1;
	const std::int32_t step = row.league ? 2 * kLiftStep : kLiftStep;
	return to > from ? std::min(to, from + steps * step) : std::max(to, from - steps * step);
}

bool liftRiding(const LiftRide &ride) {
	return ride.elapsed != kLiftStill && ride.elapsed < liftLastStep(ride) + kLiftEndAfter;
}

LiftSounds liftSounds(const LiftRide &ride) {
	LiftSounds out;
	const std::uint16_t sound = script::kLifts.at(ride.row).league ? kLeagueLiftSound : kLiftSound;
	if (ride.elapsed == kLiftSoundFrame) {
		out.started.push_back(sound);
	}
	if (ride.elapsed == liftLastStep(ride)) {
		out.stopped.push_back(sound);
	}
	if (ride.elapsed == liftLastStep(ride) + kLiftArrivedAfter) {
		out.started.push_back(kLiftArrivedSound);
	}
	return out;
}

namespace {
// The lift of 603 and 604 after the script's frame (field-movement.md, Lifts): set up, it stands; a new floor starts
// the ride; riding, it goes on a frame and, from its first step, carries the player.
void rideLift(FieldState &state, const script::ScriptState &scripts) {
	if (!scripts.rideLift) {
		state.lift.reset();
		return;
	}
	const script::ScriptState::Lift &now = *scripts.rideLift;
	if (!state.lift || state.lift->row != now.row) {
		state.lift = LiftRide{now.row, now.floor, kLiftStill};
		return;
	}
	LiftRide &ride = *state.lift;
	if (ride.floor != now.floor) {
		ride = LiftRide{now.row, now.floor, 0};
	} else if (liftRiding(ride)) {
		++ride.elapsed;
	} else {
		ride.elapsed = kLiftStill;
	}
	if (ride.elapsed != kLiftStill && ride.elapsed >= kLiftFirstStep) {
		state.y = liftHeight(ride);
	}
}
}  // namespace

void FieldWorld::follow(FieldState &state, script::ScriptState &scripts) const {
	rideLift(state, scripts);
	if (scripts.turnToPlayer && state.talking) {
		for (Person &p : state.people) {
			if (p.index == *state.talking) {
				// Facing the player: the player's facing turned round (up and down, left and right).
				p.facing = static_cast<Facing>(static_cast<std::uint8_t>(state.facing) ^ 1);
			}
		}
	}
	scripts.turnToPlayer = false;
	if (scripts.settleTalker && state.talking) {
		for (Person &p : state.people) {
			if (p.index == *state.talking) {
				p.movement = static_cast<std::uint16_t>(kFaceMovement + static_cast<std::uint8_t>(p.facing));
			}
		}
	}
	scripts.settleTalker = false;
	// 101's removals (script-commands/100-199.md, Command 101): the first person present with the id goes.
	for (const std::uint16_t id : scripts.removed) {
		const auto gone = std::ranges::find_if(state.people, [id](const Person &p) { return p.id == id && !p.hidden; });
		if (gone != state.people.end()) {
			state.people.erase(gone);
		}
	}
	scripts.removed.clear();
	// 109's codes (script-commands/100-199.md, Command 109): codes 14-17 also face the person up, down, left or right
	// at once.
	for (const script::MovementSet &set : scripts.movementSets) {
		const auto who =
			std::ranges::find_if(state.people, [&](const Person &p) { return p.id == set.id && !p.hidden; });
		if (who != state.people.end()) {
			who->movement = set.code;
			if (set.code >= kFaceMovement && set.code <= kFaceMovement + value(Facing::Right)) {
				who->facing = static_cast<Facing>(set.code - kFaceMovement);
			}
		}
	}
	scripts.movementSets.clear();
	for (const script::PauseSet &set : scripts.pauses) {
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return p.id == set.id && !p.hidden; });
		if (who != state.people.end()) {
			who->paused = set.paused;
		}
	}
	scripts.pauses.clear();
	for (const script::KeepSet &set : scripts.keeps) {
		const auto who = std::ranges::find_if(state.people, [&](const Person &p) { return p.id == set.id && !p.hidden; });
		if (who != state.people.end()) {
			who->kept = set.kept;  // with no one of the id the game's own outcome is not known
		}
	}
	scripts.keeps.clear();
	// 776 and 777 (script-commands/700-799.md, Commands 776 and 777): the stand-in is hidden, has no look and stands at
	// height 0; it is a person only for 94 to move. 102 puts the camera on it, and deleting it puts the camera back.
	for (const script::StandInChange &c : scripts.standIns) {
		std::erase_if(state.people, [](const Person &p) { return p.index == kStandInIndex; });
		state.focusStandIn = c.made && c.camera;
		if (c.made) {
			Person p;
			p.index = kStandInIndex;
			p.look = kStandInLook;
			p.x = c.x;
			p.z = c.z;
			p.hidden = true;
			state.people.push_back(p);
		}
	}
	scripts.standIns.clear();
	// 817 (script-commands/800-899.md, Commands 817 and 818): people 0x20 and 2 go up.
	if (std::exchange(scripts.raise, false)) {
		for (Person &p : state.people) {
			if (!p.hidden && std::ranges::find(script::kRaisedIds, p.id) != script::kRaisedIds.end()) {
				p.y = script::kRaisedTiles * FieldWorld::kTileUnits;
			}
		}
	}
	// 824's lift (script-commands/800-899.md, Command 824): person 0xF's height by their tile x, in tiles.
	if (std::exchange(scripts.lift, false)) {
		constexpr std::uint16_t kLifted = 0xF;
		const auto who = std::ranges::find_if(state.people, [](const Person &p) { return p.id == kLifted && !p.hidden; });
		if (who != state.people.end()) {
			constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> kByX{{{0x1C, 6}, {0x26, 5}, {0x28, 3}, {0x30, 2}}};
			constexpr std::int32_t kOtherTiles = 4;
			const auto at = std::ranges::find(kByX, who->x, &std::pair<std::int32_t, std::int32_t>::first);
			const std::int32_t tiles = at == kByX.end() ? kOtherTiles : at->second;
			who->y = tiles * FieldWorld::kTileUnits;
		}
	}
	if (scripts.turnPlayer) {
		state.facing = static_cast<Facing>(*scripts.turnPlayer);
		scripts.turnPlayer.reset();
	}
	// The movements already taken go on a frame; then the new ones are taken, to start on the next.
	std::vector<Scripted> going;
	for (Scripted &m : state.scripted) {
		++m.elapsed;
		bool done = true;
		if (m.object == kPlayerId) {
			done = play(m, {state.x, state.z, state.facing, state.facingLocked, state.motion, state.frame, state.length});
		} else {
			for (Person &p : state.people) {
				if (p.index == m.object) {
					done = play(m, {p.x, p.z, p.facing, p.facingLocked, p.motion, p.frame, p.length});
				}
			}
		}
		if (done) {
			scripts.moving = scripts.moving > 0 ? static_cast<std::uint8_t>(scripts.moving - 1) : 0;
		} else {
			going.push_back(std::move(m));
		}
	}
	state.scripted = std::move(going);
	for (script::MoveRequest &r : scripts.moves) {
		// The first person present with that local id, not hidden, as 685 finds one; the game does nothing for an id
		// no one has, and here that movement is counted done at once.
		std::optional<std::uint16_t> object;
		if (r.object == kPlayerId) {
			object = kPlayerId;
		}
		// Object 0xF2 is the first person present with movement code 0x30 (game-scripts.md, Movement lists); with
		// none, the game stops at an assertion (O40).
		constexpr std::uint16_t kFollower = 0xF2;
		if (r.object == script::kStandInObject) {
			object = kStandInIndex;
		}
		for (const Person &p : state.people) {
			const bool named = r.object == kFollower ? p.movement == kFollowMovement : p.id == r.object;
			if (!object && named && !p.hidden) {
				object = p.index;
			}
		}
		if (object) {
			state.scripted.push_back(Scripted{*object, std::move(r.steps), 0});
		} else if (scripts.moving > 0) {
			--scripts.moving;
		}
	}
	scripts.moves.clear();
	if (scripts.contexts.empty()) {
		state.talking.reset();
	}
}

Result<FieldState> Field::step(const FieldState &state, const FieldInput &given, const script::ScriptState &scripts) {
	if (state.partyUse) {
		return playUse(state, scripts);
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
	constexpr std::int64_t kNone = -1;  // the rules' NONE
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
	// Who stands on each tile beside the player (field-movement.md, Strength): no one, a person, who blocks, or a
	// boulder with no one on the tile past it.
	constexpr std::int64_t kNobody = 0, kPerson = 1, kPushable = 2;
	const auto standing = [&](std::int32_t x, std::int32_t z) {
		return std::ranges::find_if(state.people,
									[&](const Person &p) { return !p.hidden && p.grounded && p.x == x && p.z == z; });
	};
	std::array<std::int64_t, script::kFacings> beside{};
	for (std::uint8_t f = 0; f < beside.size(); ++f) {
		const auto [dx, dz] = ahead(static_cast<Facing>(f));
		const auto who = standing(state.x + dx, state.z + dz);
		// A follower does not block: the player steps onto their tile and they take the player's (Movement 0x30).
		if (who != state.people.end() && who->movement != kFollowMovement) {
			const bool boulder = who->look == boulderLook && standing(state.x + dx + dx, state.z + dz + dz) == state.people.end();
			beside[f] = boulder ? kPushable : kPerson;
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
		auto script = there.x < 0 || there.z < 0 ? Result<std::optional<std::uint16_t>>{} : world_->trigger(there, scripts);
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
	// dx, dz, run, shift, strength, the gym's count, the water's level and the walkways
	constexpr std::size_t kPlainInputs = 8;
	const std::array<lua::Field, kPlainInputs + sent.size() + kMovableWarps + beside.size() + triggered.size()> in{
		{{"dx", std::clamp<std::int64_t>(input.dx, -1, 1), -1, 1},
		 {"dz", std::clamp<std::int64_t>(input.dz, -1, 1), -1, 1},
		 {"run", input.run ? 1 : 0, 0, 1},
		 {"shift", input.shift ? 1 : 0, 0, 1},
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
		 {"gym", *turns, 0, kMostU16},
		 {"water", scripts.waterLevel ? std::int64_t{*scripts.waterLevel} : kNone, kNone, script::kWaterLevels - 1},
		 {"walkways", walkwaysInput(scripts), kNoWalkways, std::int64_t{script::kWalkwayRooms} * script::kRotations - 1},
		 {"beside0", beside[0], kNobody, kPushable},
		 {"beside1", beside[1], kNobody, kPushable},
		 {"beside2", beside[2], kNobody, kPushable},
		 {"beside3", beside[3], kNobody, kPushable},
		 {"trigger0", triggered[0], kNone, kTileMost},
		 {"trigger1", triggered[1], kNone, kTileMost},
		 {"trigger2", triggered[2], kNone, kTileMost},
		 {"trigger3", triggered[3], kNone, kTileMost}}};
	if (auto r = rules_.step(fields, in); !r) {
		return fail(r.error().message);
	}
	FieldState next = stateOf(state, fields);
	next.scented = false;
	// The boulder being pushed slides on; one the rules just began pushing starts.
	const auto boulder = [&](std::uint16_t index) {
		return std::ranges::find_if(next.people, [&](const Person &p) { return p.index == index; });
	};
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
	// Movement 0x30 (game-scripts.md, Movement 0x30): as the player starts a step, a follower takes one step toward the
	// tile the player leaves, along x first, over the frames of the player's step, facing the way they go; a run is a
	// fast walk; a turn alone does not move them.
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
	next.escape = state.escape;
	if (next.zone != state.zone) {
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
		next.arrived = true;
		next.push.reset();
		next.talking.reset();
		next.scripted.clear();  // the zone's people are placed anew; a list left running is dropped (O40)
		// A walk across the border keeps the people 108 kept; a warp places everyone anew (script-commands/100-199.md,
		// Command 108).
		std::vector<Person> carried;
		const bool walked = std::abs(next.x - state.x) + std::abs(next.z - state.z) == 1;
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

namespace {

// A warping use's frames: of its warp, counting the A as 1, and from the warp to the first the pad is read on.
std::pair<std::uint16_t, std::uint16_t> warpFrames(PartyUse use) {
	switch (use) {
	case PartyUse::Dig: return {kDigFrames, kPartyArrivalFrames};
	case PartyUse::Fly: return {flyFrames, kFlyArrivalFrames};
	case PartyUse::EscapeRope: return {kRopeFrames, kRopeArrivalFrames};
	case PartyUse::Teleport:
	case PartyUse::Defog:
	case PartyUse::Flash:
	case PartyUse::SweetScent: break;
	}
	return {teleportFrames, kPartyArrivalFrames};
}

// The turns a warping use makes before its warp or after it, as the harness recorded them (field-movement.md, From
// the party menu).
std::span<const SpinStep> spinOf(PartyUse use, bool afterWarp) {
	using Spin = std::span<const SpinStep>;
	switch (use) {
	case PartyUse::EscapeRope: return afterWarp ? Spin() : Spin(kRopeSpin);
	case PartyUse::Dig: return afterWarp ? Spin(kDigArrivalSpin) : Spin(kDigSpin);
	case PartyUse::Teleport: return afterWarp ? Spin(kTeleportArrivalSpin) : Spin(kTeleportSpin);
	case PartyUse::Fly: return afterWarp ? Spin() : Spin(kFlySpin);
	case PartyUse::Defog:
	case PartyUse::Flash:
	case PartyUse::SweetScent: break;
	}
	return {};
}

}  // namespace

Result<FieldState> Field::playUse(const FieldState &state, const script::ScriptState &scripts) {
	FieldState next = state;
	++next.frames;
	next.scented = false;
	const Using u{next.partyUse->use, static_cast<std::uint16_t>(next.partyUse->elapsed + 1), next.partyUse->to};
	next.partyUse = u;
	if (u.use == PartyUse::SweetScent) {
		if (u.elapsed == sweetScentFrames) {
			next.partyUse.reset();
			next.scented = true;
		}
		return next;
	}
	const auto [warpFrame, arrival] = warpFrames(u.use);
	const std::span<const SpinStep> spin = spinOf(u.use, u.elapsed > warpFrame);
	for (const SpinStep &step : spin) {
		if (step.frame == u.elapsed) {
			next.facing = step.facing;
		}
	}
	if (u.elapsed + 1 == warpFrame + arrival) {
		next.partyUse.reset();
	}
	if (u.elapsed != warpFrame) {
		return next;
	}
	auto ground = world_->height(u.to.zone, u.to.x, u.to.z, 0);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	next.previousZone = next.zone;
	next.zone = u.to.zone;
	next.x = u.to.x;
	next.z = u.to.z;
	next.y = *ground != FieldWorld::noHeight ? static_cast<std::int32_t>(*ground) : 0;
	next.facing = u.use == PartyUse::EscapeRope ? u.to.facing : Facing::Down;
	next.motion = Motion::Stand;
	next.frame = next.length = 0;
	next.ride = Ride::Walk;
	next.arrived = true;
	next.push.reset();
	next.talking.reset();
	next.scripted.clear();
	if (auto entered = world_->enter(next, scripts); !entered) {
		return std::unexpected(entered.error());
	}
	return next;
}

}  // namespace pt::sim
