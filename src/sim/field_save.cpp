#include "sim/field.h"

#include <algorithm>
#include <format>
#include <limits>
#include <string>
#include <utility>
#include "formats/encounters.h"
#include "fs/tree.h"
#include "script/movement.h"
#include "sim/field_parts.h"
#include "sim/map_block.h"
#include "sim/clock.h"

namespace pt::sim {

using namespace field_parts;

namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'F', 'S'};
// The Distortion World's part (distortion::State): plane, region, turn, sequence, ride, floors.
constexpr std::size_t kDistortionSize = 1 + 2 + 3 + 7 + 8 + 4;
// The Canalave Gym's lift ride (map_block::Ride): a flag, the lift and the frame.
constexpr std::size_t kLiftRideSize = 1 + 1 + 2;
constexpr std::uint64_t kMostRegion = 15;  // the game saves the region in 4 bits
constexpr std::uint32_t kVersion = 59;
// 107's two shifts: three words each.
constexpr std::size_t kShiftsSize = 2 * 3 * 4;
// The player's part, then a count of people, each kPersonSize bytes, then the checksum.
constexpr std::size_t kPassageSize = 1 + 1 + 1 + 1 + 2 + 2 + 2 + 1 + 2;
constexpr std::size_t kSize =
	4 + 4 + 2 + 4 + 4 + 4 + 1 + 1 + 1 + 1 + 1 + 2 + 2 + 1 + 8 + 1 + 6 + 2 + 5 + 1 + 12 + 16 + 1 + 2 + 1 + 13 + 7 + 4 + 3 + 1 + kPassageSize + kDistortionSize + kLiftRideSize +
	kShiftsSize;
constexpr std::size_t kOwnSize = 4 + 4 + 2 + 2 + 1 + 2 + 1 + 2 + 2 + 1 + 1 + 1 + 1;  // OwnMovement
constexpr std::size_t kPersonSize = 2 + 2 + 2 + 2 + 2 + 4 + 4 + 4 + 1 + 1 + 1 + 2 + 2 + 1 + 1 + 1 + 1 + 1 + 1 + 1 + 1 + 2 +
	2 + 2 + kOwnSize;
// More people than this in a save is damage: an event file holds at most a few dozen.
constexpr std::size_t kMostPeople = 1024;
// FNV-1a: enough to catch damage, not meant against tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t hash = 2166136261u;
	for (const std::uint8_t byte : bytes) {
		hash = (hash ^ byte) * 16777619u;
	}
	return hash;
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
	put(out, s.sliding ? 1 : 0, 1);
	put(out, s.onBridge ? 1 : 0, 1);
	put(out, s.mud, 1);
	put(out, s.unseen ? 1 : 0, 1);
	put(out, s.climb ? 1 : 0, 1);
	put(out, s.climb ? s.climb->elapsed : 0, 2);
	put(out, s.climb ? s.climb->next : 0, 2);
	put(out, s.climb && s.climb->last ? 1 : 0, 1);
	put(out, s.climb ? static_cast<std::uint32_t>(s.climb->foot) : 0, 4);
	put(out, s.fallRide ? 1 : 0, 1);
	put(out, s.fallRide ? s.fallRide->elapsed : 0, 2);
	put(out, s.fallRide ? static_cast<std::uint32_t>(s.fallRide->rise) : 0, 4);
	put(out, s.weather, 2);
	put(out, s.calendarDay, 2);
	put(out, s.push ? 1 : 0, 1);
	put(out, s.push ? s.push->person : 0, 2);
	put(out, s.push ? s.push->elapsed : 0, 2);
	put(out, s.fall ? 1 : 0, 1);
	put(out, s.fall ? s.fall->person : 0, 2);
	put(out, s.fall ? static_cast<std::uint8_t>(s.fall->kind) : 0, 1);
	put(out, s.fall ? s.fall->value : 0, 1);
	put(out, s.fall ? s.fall->elapsed : 0, 2);
	put(out, s.distortion, 4);
	put(out, s.holeScript ? 1 : 0, 1);
	put(out, s.holeScript.value_or(0), 2);
	put(out, s.lift ? 1 : 0, 1);
	put(out, s.lift ? s.lift->row : 0, 1);
	put(out, s.lift ? s.lift->floor : 0, 1);
	put(out, s.lift ? s.lift->elapsed : 0, 2);
	const distortion::State &d = s.distortionField;
	put(out, static_cast<std::uint8_t>(d.plane), 1);
	put(out, d.region ? 1 : 0, 1);
	put(out, d.region.value_or(0), 1);
	put(out, d.turn ? 1 : 0, 1);
	put(out, d.turn ? d.turn->transition : 0, 1);
	put(out, d.turn ? d.turn->frame : 0, 1);
	put(out, d.sequence ? 1 : 0, 1);
	put(out, d.sequence ? d.sequence->sequence : 0, 2);
	put(out, d.sequence ? d.sequence->op : 0, 1);
	put(out, d.sequence ? d.sequence->routine : 0, 1);
	put(out, d.sequence ? d.sequence->counter : 0, 2);
	put(out, d.sequence ? d.sequence->rest : 0, 1);
	put(out, d.ride ? 1 : 0, 1);
	put(out, d.ride ? d.ride->zone : 0, 2);
	put(out, d.ride ? d.ride->lift : 0, 1);
	put(out, d.ride ? d.ride->frame : 0, 2);
	put(out, d.ride ? d.ride->row : 0, 2);
	put(out, d.liftBits, 2);
	put(out, d.changedFloors, 4);
	put(out, s.liftRide ? 1 : 0, 1);
	put(out, s.liftRide ? s.liftRide->lift : 0, 1);
	put(out, s.liftRide ? s.liftRide->frame : 0, 2);
	const map_block::BagSlide slide = s.bagSlide.value_or(map_block::BagSlide{});
	put(out, s.bagSlide ? 1 : 0, 1);
	put(out, slide.person, 2);
	put(out, slide.way, 1);
	put(out, slide.tiles, 1);
	put(out, slide.frame, 2);
	put(out, static_cast<std::uint8_t>(s.arrived), 1);
	put(out, s.standstill, 1);
	put(out, s.previousZone, 2);
	put(out, s.cameraZone, 2);
	put(out, static_cast<std::uint32_t>(s.groundRise), 4);
	put(out, s.cameraHeights.begun ? 1 : 0, 1);
	for (const std::int32_t h : s.cameraHeights.seen) {
		put(out, static_cast<std::uint32_t>(h), 4);
	}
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
	const Passage passage = s.passage.value_or(Passage{.kind = PassageKind{}});
	put(out, s.passage ? 1 : 0, 1);
	put(out, static_cast<std::uint8_t>(passage.kind), 1);
	put(out, passage.arriving ? 1 : 0, 1);
	put(out, passage.walks ? 1 : 0, 1);
	put(out, passage.elapsed, 2);
	put(out, passage.warp, 2);
	put(out, passage.target, 2);
	put(out, passage.door ? 1 : 0, 1);
	put(out, passage.door.value_or(0), 2);
	for (const auto &shift : {s.drawShift, s.cameraShift}) {
		for (const std::int32_t v : shift) {
			put(out, static_cast<std::uint32_t>(v), 4);
		}
	}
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
		put(out, p.shownGroundless ? 1 : 0, 1);
		put(out, p.scriptless ? 1 : 0, 1);
		put(out, p.script, 2);
		put(out, p.sight, 2);
		put(out, p.range, 2);
		put(out, static_cast<std::uint32_t>(p.own.homeX), 4);
		put(out, static_cast<std::uint32_t>(p.own.homeZ), 4);
		put(out, static_cast<std::uint16_t>(p.own.rangeX), 2);
		put(out, static_cast<std::uint16_t>(p.own.rangeZ), 2);
		put(out, static_cast<std::uint8_t>(p.own.phase), 1);
		put(out, p.own.left, 2);
		put(out, p.own.leg, 1);
		put(out, p.own.stopAfter, 2);
		put(out, p.own.steps, 2);
		put(out, p.own.look, 1);
		put(out, p.own.otherSide ? 1 : 0, 1);
		put(out, p.own.turned ? 1 : 0, 1);
		put(out, static_cast<std::uint8_t>(p.own.way), 1);
		put(out, p.own.far ? 1 : 0, 1);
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
	put(out, s.approaches.size(), 1);
	for (const Approach &a : s.approaches) {
		put(out, a.index, 2);
		put(out, a.slot, 1);
		put(out, static_cast<std::uint8_t>(a.direction), 1);
		put(out, a.steps, 1);
		put(out, a.turnsPlayer ? 1 : 0, 1);
		put(out, a.elapsed, 4);
	}
	put(out, s.brokenSnowballs.size(), 1);
	for (const BrokenSnowball &b : s.brokenSnowballs) {
		for (const std::int32_t v : {b.x, b.z, b.y}) {
			put(out, static_cast<std::uint32_t>(v), 4);
		}
		put(out, b.elapsed, 1);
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
	if (facing > value(Facing::Right) || locked > 1 || motion > value(kLastMotion)) {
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
	const auto gear = get(bytes, at, 1), speed = get(bytes, at, 1), sliding = get(bytes, at, 1),
			   onBridge = get(bytes, at, 1), mud = get(bytes, at, 1), hiddenPlayer = get(bytes, at, 1);
	if (gear > 1 || speed > kBikeTopSpeed || sliding > 1 || onBridge > 1 || mud > kMostMud || hiddenPlayer > 1) {
		return fail("the field state has a bike's gear or speed, the mud's hold or a mark of the player's, out of range");
	}
	s.fastGear = gear == 1;
	s.speed = static_cast<std::uint8_t>(speed);
	s.sliding = sliding == 1;
	s.onBridge = onBridge == 1;
	s.mud = static_cast<std::uint8_t>(mud);
	s.unseen = hiddenPlayer == 1;
	const auto climbing = get(bytes, at, 1), climbed = get(bytes, at, 2), savedNext = get(bytes, at, 2),
			   savedLast = get(bytes, at, 1), savedFoot = get(bytes, at, 4);
	if (climbing > 1 || savedLast > 1 || (climbing == 1 && climbed >= savedNext) ||
		(climbing == 0 && (climbed != 0 || savedNext != 0 || savedLast != 0 || savedFoot != 0))) {
		return fail("the field state has a damaged climb");
	}
	if (climbing == 1) {
		s.climb = Climb{static_cast<std::uint16_t>(climbed), static_cast<std::uint16_t>(savedNext), savedLast == 1,
						static_cast<std::int32_t>(savedFoot)};
	}
	const auto falls = get(bytes, at, 1), fallen193 = get(bytes, at, 2), fallRise = get(bytes, at, 4);
	if (falls > 1 || (falls == 0 && (fallen193 != 0 || fallRise != 0))) {
		return fail("the field state has a damaged waterfall ride");
	}
	if (falls == 1) {
		s.fallRide = FallRide{static_cast<std::uint16_t>(fallen193), static_cast<std::int32_t>(fallRise)};
	}
	s.weather = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.calendarDay = static_cast<std::uint16_t>(get(bytes, at, 2));
	if (s.calendarDay >= clock::kCalendarRows) {
		return fail("the field state has a day the calendar has not");
	}
	const auto pushing = get(bytes, at, 1), pushed = get(bytes, at, 2), pushElapsed = get(bytes, at, 2);
	const auto falling = get(bytes, at, 1), fallen = get(bytes, at, 2), fallKindByte = get(bytes, at, 1),
			   fallValue = get(bytes, at, 1), fallElapsed = get(bytes, at, 2);
	s.distortion = static_cast<std::uint32_t>(get(bytes, at, 4));
	const auto scripted = get(bytes, at, 1), holeScript = get(bytes, at, 2);
	constexpr std::uint64_t kMostFallKind = static_cast<std::uint8_t>(FallKind::Through);
	const bool filling = fallKindByte == static_cast<std::uint8_t>(FallKind::Fill);
	if (falling > 1 || fallKindByte > kMostFallKind ||
		(filling ? fallValue < kFirstFillValue || fallValue > kLastFillValue : fallValue != 0) ||
		(falling == 0 && (fallen != 0 || fallKindByte != 0 || fallElapsed != 0))) {
		return fail("the field state has a damaged fall");
	}
	if (scripted > 1 || (scripted == 0 && holeScript != 0)) {
		return fail("the field state has a damaged hole script");
	}
	if (falling == 1) {
		s.fall = Fall{static_cast<std::uint16_t>(fallen), static_cast<FallKind>(fallKindByte),
					  static_cast<std::uint8_t>(fallValue), static_cast<std::uint16_t>(fallElapsed)};
	}
	if (scripted == 1) {
		s.holeScript = static_cast<std::uint16_t>(holeScript);
	}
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
	const auto plane = get(bytes, at, 1), regioned = get(bytes, at, 1), region = get(bytes, at, 1);
	const auto turning = get(bytes, at, 1), transition = get(bytes, at, 1), turnFrame = get(bytes, at, 1);
	const auto running = get(bytes, at, 1), sequence = get(bytes, at, 2), op = get(bytes, at, 1),
			   routine = get(bytes, at, 1), counter = get(bytes, at, 2), rest = get(bytes, at, 1);
	using distortion::Plane;
	if (plane < static_cast<std::uint8_t>(Plane::Normal) || plane > static_cast<std::uint8_t>(Plane::Ceiling) ||
		regioned > 1 || region > kMostRegion || (regioned == 0 && region != 0) ||
		(plane == static_cast<std::uint8_t>(Plane::Normal)) != (regioned == 0) || turning > 1 ||
		(turning == 0 && (transition != 0 || turnFrame != 0)) || running > 1 ||
		(running == 0 && (sequence != 0 || op != 0 || routine != 0 || counter != 0 || rest != 0)) ||
		rest >= distortion::kSequenceStep) {
		return fail("the field state has a damaged Distortion World part");
	}
	distortion::State &d = s.distortionField;
	d.plane = static_cast<Plane>(plane);
	if (regioned == 1) {
		d.region = static_cast<std::uint8_t>(region);
	}
	if (turning == 1) {
		d.turn = distortion::Turn{static_cast<std::uint8_t>(transition), static_cast<std::uint8_t>(turnFrame)};
	}
	if (running == 1) {
		d.sequence = distortion::Running{static_cast<std::uint16_t>(sequence), static_cast<std::uint8_t>(op),
										 static_cast<std::uint8_t>(routine), static_cast<std::uint16_t>(counter),
										 static_cast<std::uint8_t>(rest)};
	}
	const auto tornRiding = get(bytes, at, 1), rideZone = get(bytes, at, 2), rideLift = get(bytes, at, 1),
			   tornFrame = get(bytes, at, 2), rideRow = get(bytes, at, 2);
	if (tornRiding > 1 || (tornRiding == 0 && (rideZone | rideLift | tornFrame | rideRow) != 0)) {
		return fail("the field state has a damaged Distortion World ride");
	}
	if (tornRiding == 1) {
		d.ride = distortion::Ride{static_cast<std::uint16_t>(rideZone), static_cast<std::uint8_t>(rideLift),
								  static_cast<std::uint16_t>(tornFrame), static_cast<std::uint16_t>(rideRow)};
	}
	const auto liftBits = get(bytes, at, 2);
	if (liftBits >= 1u << distortion::kLiftBits) {
		return fail("the field state has Distortion World lift bits past the last");
	}
	d.liftBits = static_cast<std::uint16_t>(liftBits);
	const auto floors = get(bytes, at, 4);
	if (floors >= 1u << formats::tornworld::kFloorGroups) {
		return fail("the field state has floating floors past the last group");
	}
	d.changedFloors = static_cast<std::uint32_t>(floors);
	const auto riding = get(bytes, at, 1), lift = get(bytes, at, 1), rideFrame = get(bytes, at, 2);
	if (riding > 1 || (riding == 1 && lift >= map_block::kLifts) || (riding == 0 && (lift != 0 || rideFrame != 0))) {
		return fail("the field state has a damaged lift ride");
	}
	if (riding == 1) {
		s.liftRide = map_block::Ride{static_cast<std::uint8_t>(lift), static_cast<std::uint16_t>(rideFrame)};
	}
	const auto bagSliding = get(bytes, at, 1), bag = get(bytes, at, 2), way = get(bytes, at, 1);
	const auto tiles = get(bytes, at, 1), slideFrame = get(bytes, at, 2);
	const map_block::BagSlide slide{static_cast<std::uint16_t>(bag), static_cast<std::uint8_t>(way),
									static_cast<std::uint8_t>(tiles), static_cast<std::uint16_t>(slideFrame)};
	const bool slideBad = bagSliding == 1 ? way > value(Facing::Right) || tiles >= map_block::kGridSide ||
											 slideFrame > map_block::pushEnds(slide)
									   : bagSliding != 0 || slide != map_block::BagSlide{};
	if (slideBad) {
		return fail("the field state has a damaged bag slide");
	}
	if (bagSliding == 1) {
		s.bagSlide = slide;
	}
	const auto arrived = get(bytes, at, 1);
	if (pushing > 1 || arrived > static_cast<std::uint8_t>(Arrival::Warped) || (pushing == 1 && pushElapsed >= kBoulderFrames) ||
		(pushing == 0 && (pushed != 0 || pushElapsed != 0))) {
		return fail("the field state has a damaged push");
	}
	if (pushing == 1) {
		s.push = Push{static_cast<std::uint16_t>(pushed), static_cast<std::uint16_t>(pushElapsed)};
	}
	s.arrived = static_cast<Arrival>(arrived);
	s.standstill = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.previousZone = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.cameraZone = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.groundRise = static_cast<std::int32_t>(get(bytes, at, 4));
	const auto heightsBegun = get(bytes, at, 1);
	if (heightsBegun > 1) {
		return fail("the field state has damaged camera heights");
	}
	s.cameraHeights.begun = heightsBegun == 1;
	for (std::int32_t &h : s.cameraHeights.seen) {
		h = static_cast<std::int32_t>(get(bytes, at, 4));
	}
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
	const auto passes = get(bytes, at, 1), kind = get(bytes, at, 1), arriving = get(bytes, at, 1), walks = get(bytes, at, 1);
	Passage passage{.kind = static_cast<PassageKind>(kind), .arriving = arriving == 1, .walks = walks == 1};
	passage.elapsed = static_cast<std::uint16_t>(get(bytes, at, 2));
	passage.warp = static_cast<std::uint16_t>(get(bytes, at, 2));
	passage.target = static_cast<std::uint16_t>(get(bytes, at, 2));
	const auto hasDoor = get(bytes, at, 1), door = get(bytes, at, 2);
	if (hasDoor == 1) {
		passage.door = static_cast<std::uint16_t>(door);
	}
	if (passes > 1 || kind > static_cast<std::uint8_t>(kLastPassageKind) || arriving > 1 || walks > 1 || hasDoor > 1 ||
		(hasDoor == 0 && door != 0) || (passes == 0 && passage != Passage{.kind = PassageKind{}}) ||
		(passes == 1 && passage.elapsed >= passageEnd(passage))) {
		return fail("the field state has a damaged warp");
	}
	if (passes == 1) {
		s.passage = passage;
	}
	for (auto *shift : {&s.drawShift, &s.cameraShift}) {
		for (std::int32_t &v : *shift) {
			v = static_cast<std::int32_t>(get(bytes, at, 4));
		}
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
		const auto shownGroundless = get(bytes, at, 1);
		const auto scriptless = get(bytes, at, 1);
		p.script = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.sight = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.range = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.own.homeX = static_cast<std::int32_t>(get(bytes, at, 4));
		p.own.homeZ = static_cast<std::int32_t>(get(bytes, at, 4));
		p.own.rangeX = static_cast<std::int16_t>(get(bytes, at, 2));
		p.own.rangeZ = static_cast<std::int16_t>(get(bytes, at, 2));
		const auto phase = get(bytes, at, 1);
		p.own.left = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.own.leg = static_cast<std::uint8_t>(get(bytes, at, 1));
		p.own.stopAfter = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.own.steps = static_cast<std::uint16_t>(get(bytes, at, 2));
		p.own.look = static_cast<std::uint8_t>(get(bytes, at, 1));
		const auto otherSide = get(bytes, at, 1), turned = get(bytes, at, 1), stepWay = get(bytes, at, 1),
				   far = get(bytes, at, 1);
		if (phase > static_cast<std::uint8_t>(OwnPhase::OnTheSpot) || p.own.leg > kLastLeg || p.own.look > kLooks ||
			otherSide > 1 || turned > 1 || stepWay > value(Facing::Right) || far > 1) {
			return fail("the field state has a person's own movement out of range");
		}
		p.own.phase = static_cast<OwnPhase>(phase);
		p.own.otherSide = otherSide != 0;
		p.own.turned = turned != 0;
		p.own.way = static_cast<Facing>(stepWay);
		p.own.far = far != 0;
		if (pf > value(Facing::Right) || pl > 1 || (pm > value(Motion::Bump) && pm != value(Motion::Push)) || pc > kMostCycle || hidden > 1 || grounded > 1 || paused > 1 || kept > 1 || unseen > 1 || shownGroundless > 1 || scriptless > 1) {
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
		p.shownGroundless = shownGroundless == 1;
		p.scriptless = scriptless == 1;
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
		// The stand-in's number may name no one: a person a border took away (FieldWorld::enter).
		const bool known = m.object == kPlayerId || m.object == kStandInIndex ||
						   std::ranges::contains(s.people, m.object, &Person::index);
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
	if (!fits(1)) {
		return fail("the field state ends before its approaches");
	}
	const auto approaches = get(bytes, at, 1);
	constexpr std::size_t kApproachSize = 2 + 1 + 1 + 1 + 1 + 4;
	if (approaches > kApproachSlots || !fits(kApproachSize * approaches)) {
		return fail("the field state has too many approaches");
	}
	for (std::uint64_t i = 0; i < approaches; ++i) {
		Approach a;
		a.index = static_cast<std::uint16_t>(get(bytes, at, 2));
		const auto slot = get(bytes, at, 1), direction = get(bytes, at, 1);
		a.steps = static_cast<std::uint8_t>(get(bytes, at, 1));
		const auto turns = get(bytes, at, 1);
		a.elapsed = static_cast<std::uint32_t>(get(bytes, at, 4));
		const bool known = std::ranges::any_of(s.people, [&](const Person &p) { return p.index == a.index; });
		if (slot >= kApproachSlots || direction > value(Facing::Right) || turns > 1 || !known ||
			std::ranges::any_of(s.approaches, [&](const Approach &o) { return o.slot == slot; })) {
			return fail("the field state has a bad approach");
		}
		a.slot = static_cast<std::uint8_t>(slot);
		a.direction = static_cast<Facing>(direction);
		a.turnsPlayer = turns == 1;
		s.approaches.push_back(a);
	}
	constexpr std::size_t kBrokenSize = 4 + 4 + 4 + 1;
	const auto broken = fits(1) ? get(bytes, at, 1) : 0;
	if (!fits(kBrokenSize * broken)) {
		return fail("the field state ends in its broken snowballs");
	}
	for (std::uint64_t i = 0; i < broken; ++i) {
		BrokenSnowball b;
		for (std::int32_t *v : {&b.x, &b.z, &b.y}) {
			*v = static_cast<std::int32_t>(get(bytes, at, 4));
		}
		b.elapsed = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (b.elapsed >= kSnowballFrames) {
			return fail("the field state has a snowball broken too long ago");
		}
		s.brokenSnowballs.push_back(b);
	}
	if (at != end) {
		return fail("the field state has bytes after its broken snowballs");
	}
	return s;
}

}  // namespace pt::sim
