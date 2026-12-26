#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "formats/tornworld.h"
#include "rom/rom.h"
#include "script/state.h"
#include "sim/distortion_state.h"
#include "sim/field.h"

// The Distortion World's field (docs/design/distortion-world.md): planes, regions and their grids, plane transitions,
// and the step triggers whose sequences move the story on. The spec is docs/re/distortion-world.md.
namespace pt::sim::distortion {

using formats::tornworld::Tile;
using rom::Result;

// An op of a sequence: its number, and what its argument points to (distortion-world.md, Step triggers and
// sequences, the ops' table). Each op reads only its own fields.
struct Op {
	std::uint8_t number = 0;
	// 3, 5, 6, 8, 9, 17: the word; 0: the person (kPlayerPerson for the player); 2: the listed person.
	std::uint32_t value = 0;
	std::uint32_t action = 0;  // 0: the movement action
	std::uint16_t zone = 0;    // 2: the listed person's zone
	std::uint32_t frames = 0;  // 7: the effect's life, in steps
	// 1: the platform's object, whether it carries the player, its move in tiles and its speed per step (fx32 units).
	// 4, 10: the wall walk's move in tiles at the end and its speed per step too.
	std::uint16_t object = 0;
	bool carry = false;
	Tile move{};
	std::array<std::int32_t, 3> speed{};
	// 4, 10: the axis the walk moves on (0 x, 1 y, 2 z), whether it leads to the zone below, and on that axis the
	// target and the mid target where the zone changes, in 1/16 tiles as 20.12.
	std::uint8_t axis = 0;
	bool down = false;
	std::int32_t target = 0, mid = 0;
};
inline constexpr std::uint32_t kPlayerPerson = 0xFF;
// Op 1 moves a platform; its routines are a start, a judder and the travel, and past them it is done.
inline constexpr std::uint8_t kPlatformOp = 1, kPlatformTravel = 2, kPlatformDone = 3;

// A step trigger row (distortion-world.md, Step triggers and sequences).
struct Trigger {
	Tile at;
	ListedWhen when = ListedWhen::Always;
	std::uint16_t value = 0;
	std::uint16_t sequence = 0;  // into Tables::sequences
};

// A zone's data: its origin in the shared space, its regions, transitions and their grids, and its step triggers.
struct Zone {
	Tile origin;  // the shared space's tile of the zone grid's (0, 0) at height 0
	formats::tornworld::Zone data;
	std::vector<formats::tornworld::Grid> grids;  // by region
	std::vector<Trigger> triggers;
};

// A lift of a zone's list (distortion-world.md, Lifts): its id, its tile in the shared space, its ride's row, its
// kind, the link both its ends share, and the condition that puts it up: kLiftAlways, or bit `when` of
// State::liftBits set.
enum class LiftKind : std::uint16_t { Up = 0, Down = 1, Platform = 2 };
inline constexpr std::uint32_t kLiftAlways = 0xB;
struct Lift {
	std::uint16_t id = 0;
	Tile at{};
	std::uint16_t row = 0;
	LiftKind kind = LiftKind::Up;
	std::uint32_t value = 0;
	std::uint32_t link = 0;
	std::uint32_t when = kLiftAlways;
};
// A ride's row: the move in tiles and the speed per step in 1/16 tiles as 20.12, for x, y and z.
// A ride's row: its move and speed, and its word: the next row the ride goes on with, or kBitsWord for the last row,
// whose ride sets the lift bit `sets` and clears `clears` as the zone changes (kNoLiftBit for none).
inline constexpr std::uint16_t kBitsWord = 22;
// Bits a ride changes by the lift's key as it starts (the explainer, `likely`; the moment is a `guess`), and the bit
// that the end of a ride of row 9 (576's key 8 through 577) and op 10's wall walk down into 579 set, which puts up
// 579's lift up to 577 (distortion-world.md, Lifts).
struct KeyBits {
	std::uint16_t key = 0;
	std::uint16_t sets = 0, clears = 0;  // masks
};
inline constexpr std::array<KeyBits, 3> kKeyBits{
	{{10, 0, 1u << 5}, {11, 1u << 6, 1u << 3 | 1u << 5}, {13, 1u << 3, 1u << 4}}};
inline constexpr std::uint16_t kLoopRow = 9, kLoopBit = 7;

struct RideRow {
	Tile move{};
	std::array<std::int32_t, 3> speed{};
	std::uint16_t word = 0;
	std::uint16_t sets = kNoLiftBit, clears = kNoLiftBit;
};

// The wall walks' press spots (distortion-world.md, Wall walks): in the zone, holding right on x, y and z from `at.z`
// to `lastZ` starts the sequence at `pointer`.
struct WallSpot {
	std::uint16_t zone = 0;
	Tile at{};
	std::int16_t lastZ = 0;
	std::uint32_t pointer = 0;
};
inline constexpr std::array<WallSpot, 2> kWallSpots{{{577, {0x68, 0xAA, 0x4C}, 0x4F, 0x02251438},
													 {579, {0x68, 0x80, 0x4C}, 0x4F, 0x022513D8}}};
struct Wall {
	WallSpot spot;
	std::uint16_t sequence = 0;  // into the sequences
};
// Overlay 9's tables and tw_arc's zones, by zone.
struct Tables {
	std::map<std::uint16_t, Zone> zones;
	std::vector<std::vector<Op>> sequences;
	std::map<std::uint16_t, std::vector<Lift>> lifts;
	std::vector<RideRow> rides;  // by row
	std::vector<Wall> walls;
};

// Overlay 9's table of the zones' order (distortion-world.md, Lifts): kZoneOrderRows rows of three u32, a zone, the
// zone above and the zone below, kNoZoneLink for none. The zone below each zone that has one; a row with a zone past
// u16 is an error.
inline constexpr std::size_t kZoneOrderTable = 0x022530A4 - 0x02249960;
inline constexpr std::size_t kZoneOrderRows = 10, kZoneOrderRow = 12;
inline constexpr std::uint32_t kNoZoneLink = 593;
[[nodiscard]] Result<std::map<std::uint16_t, std::uint16_t>> parseZonesBelow(std::span<const std::uint8_t> code);

// Overlay 9's lift lists and ride rows (distortion-world.md, Lifts), read from the overlay's bytes loaded at `base`.
// A pointer outside the code, a list without its end, a kind past 2, a row past the table or a row that moves in x or z
// is an error.
inline constexpr std::size_t kLiftTable = 0x02252C38 - 0x02249960, kRideTable = 0x02253830 - 0x02249960;
struct Lifts {
	std::map<std::uint16_t, std::vector<Lift>> zones;
	std::vector<RideRow> rides;
};
[[nodiscard]] Result<Lifts> parseLifts(std::span<const std::uint8_t> code, std::uint32_t base);

// Overlay 9's step triggers (distortion-world.md, Step triggers and sequences): the table at kTriggerTable, read from
// the overlay's bytes loaded at `base`, with each sequence once. A pointer outside the code, a sequence without its
// end, or an unknown condition is an error.
inline constexpr std::size_t kTriggerTable = 0x93D8;  // RAM 0x02252D38
struct Triggers {
	std::map<std::uint16_t, std::vector<Trigger>> zones;
	std::vector<std::vector<Op>> sequences;
	std::vector<Wall> walls;
};
// The wall walks' sequences at `walls`' pointers are read too.
[[nodiscard]] Result<Triggers> parseTriggers(std::span<const std::uint8_t> code, std::uint32_t base,
										   std::span<const WallSpot> walls = {});

// Reads tw_arc, tw_arc_attr and overlay 9's tables from the ROM.
[[nodiscard]] Result<Tables> readTables(const rom::Image &image);

// The tile a step in `way` goes to on `plane` (distortion-world.md, Planes).
[[nodiscard]] Tile next(Plane plane, Tile at, Facing way);

// The plane a region's face gives.
[[nodiscard]] Plane planeOf(formats::tornworld::Face face);

// The permission word of `at` in region `index` of the zone, none outside its box.
[[nodiscard]] std::optional<std::uint16_t> cell(const Zone &zone, std::size_t index, Tile at);

// The region a step onto `at` uses on `plane`: the current region if `at` is in it and not blocked there, else
// another region of the same face whose cell for `at` does not block. None when every way blocks.
[[nodiscard]] std::optional<std::uint8_t> regionFor(const Zone &zone, const State &state, Tile at);

// The walk's frames in planes 2-5, as the normal walk's (field-movement.md, Timings; scripts/field/timing.lua):
// from the frame that decides a motion to the frame it ends on.
inline constexpr std::uint16_t kTurnFrames = 5, kWalkFrames = 15, kRunFrames = 7, kBumpFrames = 33;
// The hop on 0x5A-0x5D (distortion-world.md, The hop on 0x5A-0x5D): 48 frames, 3 tiles.
inline constexpr std::uint16_t kHopFrames = 47;
inline constexpr std::int16_t kHopTiles = 3;
inline constexpr std::uint8_t kHopUp = 0x5A, kHopDown = 0x5B, kHopLeft = 0x5C, kHopRight = 0x5D;

// A frame of a motion under way in planes 2-5: at its end the player is on the tile it leads to. Nothing for Stand.
void move(const Zone &zone, FieldState &field, State &state);

// A frame of the walk in planes 2-5, in place of the field's step: the pad is read on even frames, as the normal
// walk's; a step goes to `next`'s tile on the plane, blocked as `regionFor` says, and a hop tile the way it names
// carries the player 3 tiles (Motion::Leap). B runs with `runningShoes`.
void walk(const Zone &zone, FieldState &field, State &state, const FieldInput &input, bool runningShoes);

// The region that holds `at` with an open cell, as the overlay picks one after a platform's ride; none if no region
// does.
[[nodiscard]] std::optional<std::uint8_t> regionAt(const Zone &zone, Tile at);

// The player's tile in the shared space: the zone grid's tile and the height in tiles, moved by the zone's origin.
[[nodiscard]] Tile tileOf(const Zone &zone, const FieldState &field);

// How far op 1 has moved its platform while `routine` of it has counted `counter` steps, in units as 20.12.
[[nodiscard]] std::array<std::int32_t, 3> platformMoved(const Op &op, std::uint8_t routine, std::uint16_t counter);

// What a frame of the Distortion World asks of its caller.
struct Asked {
	std::optional<std::uint16_t> sound;  // a sound to play
};

// Starts the zone's script `number` in the scripts' state; the caller holds the script files.
using StartScript = std::function<Result<void>(std::uint16_t number)>;

// The sound at a transition's end (distortion-world.md, Plane transitions).
inline constexpr std::uint16_t kTurnSound = 0x647;

// Whether the zone's group of floating floors is shown (distortion-world.md, Floating floors), and a change of it, which
// asks for the sound when it is one.
inline constexpr std::uint16_t kFloorSound = 0x5CC;
[[nodiscard]] bool floorsShown(const Zone &zone, const State &state, std::uint32_t group);
void showFloors(const Zone &zone, State &state, script::ScriptState &scripts, std::uint32_t group, bool shown);

// A model the zone draws beside its map (distortion-world.md, Floating floors): a floating floor or a lift.
struct Floating {
	std::uint16_t kind = 0;              // the model
	std::array<std::int32_t, 3> at{};    // of its origin, in sixteenths of a tile (model units) on the zone's grid
	bool bobs = false;
	bool trodden = false;                // the player is on its tile
	bool shown = true;
	bool loops = false;                  // its animation, all the time
	bool slow = false;                   // comes at half the pace
};

// The zone put up below this one, on the way down (overlay 9's list); none for the last of the way and the two apart.
[[nodiscard]] std::optional<std::uint16_t> zoneBelow(std::uint16_t number);
// From this zone's grid to that of `other`, in units: add it to a place on `other`'s to have it on this one's.
[[nodiscard]] std::array<std::int32_t, 3> unitsTo(const Zone &zone, const Zone &other);
// What floating() gives for the zone below, on this zone's grid, each as the zone's file has it first; none where none
// is below.
[[nodiscard]] std::vector<Floating> floatingBelow(const Tables &tables, std::uint16_t number, const FieldState &field,
												  const script::ScriptState &scripts);
// The zone's, always as many and in the same order while the player is in it: its floors, then its lifts and moving
// platforms, then its single models. A lift not placed is not shown; the one that rides is under the player.
[[nodiscard]] std::vector<Floating> floating(const Tables &tables, std::uint16_t number, const FieldState &field,
											 const script::ScriptState &scripts);
// 580's lift down is drawn only once a flag its scene sets is on (distortion-world.md, Lifts): whether this step set it
// with the player in the zone, which asks for kFloorSound.
[[nodiscard]] bool lateLiftComes(std::uint16_t number, const script::ScriptState &before, const script::ScriptState &after);
// The draws of the field generator as the field is built in the zone, one a floor that bobs, its own and the zone
// below's; and as a ride leads into it from `from`, those of the zone that is newly put up.
[[nodiscard]] std::uint32_t floorDraws(const Tables &tables, std::uint16_t number);
[[nodiscard]] std::uint32_t floorDraws(const Tables &tables, std::uint16_t number, std::uint16_t from);

// On a direction press, before `press`: each of the zone's floors' areas that holds the player's tile and has the press
// as its key shows or hides its group.
void pressFloors(const Zone &zone, const FieldState &field, State &state, script::ScriptState &scripts, Facing way);

// On a direction press, before the walk: a transition on the player's tile whose key is the press starts `turn`.
// Returns whether the press is used up.
[[nodiscard]] bool press(const Zone &zone, const FieldState &field, State &state, Facing way);

// Whether a step trigger's or a lift's condition holds.
[[nodiscard]] Result<bool> holds(ListedWhen when, std::uint16_t value, const FieldState &field,
								 const script::ScriptState &scripts);

// After a walk ends on a tile: the zone's first step trigger on the tile whose condition holds starts its sequence.
[[nodiscard]] Result<void> afterStep(const Zone &zone, const FieldState &field, State &state,
									 const script::ScriptState &scripts);

// The overlay's fixed spots (distortion-world.md, Fixed spots): the zone script that a step onto a spot, facing its way
// with variable 0x4055 at least its value, starts in zone `number`. None elsewhere.
[[nodiscard]] Result<std::optional<std::uint16_t>> spotScript(std::uint16_t number, const Zone &zone,
															  const FieldState &field,
															  const script::ScriptState &scripts);

// The direction the pad holds, z first (FieldInput), none for none.
[[nodiscard]] std::optional<Facing> wayOf(const FieldInput &input);

// On a direction press, after `press`: holding right on a wall walk's spot starts its sequence. Returns whether one
// did.
[[nodiscard]] bool wallPress(const Tables &tables, std::uint16_t number, const Zone &zone, const FieldState &field,
							 State &state, Facing way);

// Whether what is being played takes the player into another zone and goes on there: a lift's ride or a wall walk.
[[nodiscard]] bool carries(const Tables &tables, const State &state);

// Whether a transition, a sequence or a lift's ride is being played: then the pad is not read.
[[nodiscard]] inline bool busy(const State &state) { return state.turn || state.sequence || state.ride; }

// A ride's frames (tools/harness/distortion_lift.py): from the frame the step onto the lift ends, the first step of
// the move comes kRideStart frames later and one every kRideEvery frames after; the zone changes the frame after the
// step that takes the player past half the move. A row followed by another (576's lift through 577 to 579) changes
// no zone; the next row's move starts at once (a `guess`), and the last row's changes the zone to the other end's.
inline constexpr std::uint16_t kRideStart = 53, kRideEvery = 2;

// Whether a lift is placed: always, or by its bit (Lift::when). One not placed is not there to ride.
[[nodiscard]] bool placed(const Lift &lift, const State &state);

// After a walk ends on a tile: a lift of the zone that rides (up or down) on the player's x and z, whose condition
// holds, starts its ride, the player at the lift's height (the map has no ground under a lift). Returns whether one
// did.
[[nodiscard]] Result<bool> rideLift(const Tables &tables, std::uint16_t number, const Zone &zone, FieldState &field,
									State &state, const script::ScriptState &scripts);

// A frame of a lift's ride: a step of the move in y on its frames, the zone the lift leads to from the frame after the
// move passes its half (the field's tile taken to that zone's grid), and the ride's end at the move's last step.
[[nodiscard]] Result<void> rideFrame(const Tables &tables, FieldState &field, State &state);

// A frame of what is being played: the transition's move, or the sequence's routines.
[[nodiscard]] Result<Asked> frame(const Tables &tables, const Zone &zone, FieldState &field, State &state,
								  script::ScriptState &scripts, const StartScript &start);

}  // namespace pt::sim::distortion
