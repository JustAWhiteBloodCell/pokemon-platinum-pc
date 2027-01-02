#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "formats/event.h"
#include "formats/gamescript.h"
#include "formats/map.h"
#include "formats/save.h"
#include "formats/tornworld.h"
#include "lua/rules.h"
#include "rom/rom.h"
#include "script/runner.h"
#include "script/state.h"
#include "sim/field_passage.h"
#include "sim/distortion_state.h"
#include "sim/map_block_state.h"
#include "sim/field_holes.h"
#include "sim/field_motion.h"
#include "sim/field_own_movement.h"
#include "sim/field_snowball.h"
#include "sim/field_spins.h"
#include "sim/field_walkways.h"

// The field: where the player stands and how they move (docs/re/field-movement.md). The state is one value that saves
// and loads whole; the movement rules are Lua (scripts/field/, docs/design/scripting.md) over that state, asking the
// world about permissions, heights, zones and warps through host functions. Their evidence: field-movement.md.
namespace pt::sim {

using rom::Error;
using rom::Result;

// One of the zone's people as the field keeps them, placed from its event file on entering; the drawing only reads them.
struct Person {
	std::uint16_t index = 0;  // in the zone's event file
	std::uint16_t id = 0;     // the event's id, what scripts name the person by (events.md)
	std::uint16_t look = 0;   // which character (looks.md), resolved: never a look that names a variable
	std::uint16_t flag = 0;   // the event's flag: set, the person is not placed; 101 sets it as it removes them
	std::uint16_t movement = 0;  // the event's word 4, which the game keeps in the person's record (+0x14) for 685
	std::int32_t x = 0, z = 0;  // tile on the zone's grid
	std::int32_t y = 0;         // height, 20.12 fixed point
	Facing facing = Facing::Down;  // the event's facing word, 0 up, 1 down, 2 left, 3 right (field-movement.md)
	Motion motion = Motion::Stand;
	std::uint16_t frame = 0, length = 0;
	std::uint8_t cycle = 0;  // as FieldState::cycle
	OwnMovement own;         // how they move by `movement`
	bool hidden = false;  // hidden by a script; nothing sets it yet (a person whose event flag is set is not placed)
	// Ground was found under the person when placed. Those without are not drawn and do not move, unless
	// `shownGroundless` (script-commands/800-899.md, Command 813).
	bool grounded = true;
	bool shownGroundless = false;  // the game's status bit 0x2000: set by 813, 817 and 824, cleared by 814, 818 and 825
	bool facingLocked = false;  // movement actions 71 and 72 (game-scripts.md, Movement lists)
	bool paused = false;        // the person's own movement, by commands 98 and 99 (game-scripts.md)
	bool kept = false;          // stays when the player walks into another zone, by command 108 (game-scripts.md)
	// Not drawn, by 434 until 433 (script-commands/400-499.md, Commands 433 and 434); it still blocks and talks.
	bool unseen = false;
	// The event's script is 0xFFFF: the game's status bit 0x02000000, and no script's id names the person (`namedBy`).
	bool scriptless = false;
	// The event's script, sight kind (word 6) and range (word 14), kept with the person (trainer-sight.md): a person
	// 108 keeps can walk into a zone whose event file does not have it.
	std::uint16_t script = 0;
	std::uint16_t sight = 0;
	std::uint16_t range = 0;
	bool operator==(const Person &) const = default;
};

// Whether a script's person id names `p` (game-scripts.md, People named by id): the game takes the first person
// present with the id, never one whose event has no script; those are still drawn and still block.
[[nodiscard]] inline bool namedBy(const Person &p, std::uint16_t id) {
	return p.id == id && !p.hidden && !p.scriptless;
}

// A movement list a script gave an object (command 94), being played: the object is the player (255) or a person by
// event index; `elapsed` counts the frames since the field took it.
struct Scripted {
	std::uint16_t object = 0;
	std::vector<script::MoveStep> steps;
	std::uint32_t elapsed = 0;
	bool operator==(const Scripted &) const = default;
};

// The walk out of a door after a warp onto a door tile (field-movement.md, Out of a door): the door's tile, the model of
// the door near it, and the frames since the arrival. The door opens at once, the player is hidden until `kExitShown`,
// walks a tile down from `kExitWalk`, the door closes from `kExitClose`, and the pad and rules wait until `kExitEnd`.
struct DoorExit {
	std::int32_t x = 0, z = 0;
	std::uint16_t model = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const DoorExit &) const = default;
};
inline constexpr std::uint8_t kDoorBehaviour = 0x69;
inline constexpr std::uint16_t kExitShown = 28, kExitWalk = 31, kExitWalkFrames = 16, kExitEnd = 76;
inline constexpr std::uint16_t kExitClose = kExitWalk + kExitWalkFrames;
// 191's climb (script-commands/100-199.md, Command 191): frames since it started, the next tile's frame, whether last,
// and the height of the wall's first tile, where the ride waits.
struct Climb {
	std::uint16_t elapsed = 0, next = 0;
	bool last = false;
	std::int32_t foot = 0;
	bool operator==(const Climb &) const = default;
};
// Frames to the climb's first tile, to its second, between the wall's tiles after, and to the tile past the wall.
inline constexpr std::uint16_t kClimbFirst = 16, kClimbSecond = 10, kClimbStep = 8, kClimbLast = 16;

// Where a climb is: the hop onto the ride, on the wall with it, or the hop off; and the frames of the move done.
enum class ClimbPart : std::uint8_t { On, Wall, Off };
[[nodiscard]] std::pair<ClimbPart, std::uint16_t> climbMove(const Climb &climb);
// 193's ride of a waterfall (100-199.md, Command 193): frames since it began, and how much higher the far tile is.
struct FallRide {
	std::uint16_t elapsed = 0;
	std::int32_t rise = 0;
	bool operator==(const FallRide &) const = default;
};

inline constexpr std::uint16_t strengthFlag = 0x962;

// A place the player is sent: the game's location record without its warp word (field-movement.md, From the party
// menu).
struct Location {
	std::uint16_t zone = 0;
	std::int32_t x = 0, z = 0;
	Facing facing = Facing::Down;
	bool operator==(const Location &) const = default;
};

// A field move the party menu uses (field-movement.md, From the party menu), or the bag's Escape Rope, which checks
// and warps as Dig without its cut-in (field-menus.md, Escape Rope); our own numbering.
enum class PartyUse : std::uint8_t {
	Fly = 0,
	Defog = 1,
	Flash = 2,
	Teleport = 3,
	Dig = 4,
	SweetScent = 5,
	EscapeRope = 6,
	Chatter = 7
};
// The party menu's check: `Allowed` closes the menu and uses the move; the others keep it open with a message.
enum class UseCheck : std::uint8_t { Allowed = 0, NotHere = 1, NoBadge = 2, Companion = 3 };
// The frame, counting the A that picks the move as 1 (for Fly, the town map's A), of Teleport's, Dig's and Fly's warp
// and of Sweet Scent's encounter or script; and from the warp, the frames until the first the pad is read on (the
// player spins or lands meanwhile and ends facing down).
inline constexpr std::uint16_t teleportFrames = 405, kDigFrames = 406, flyFrames = 346, sweetScentFrames = 320;
inline constexpr std::uint16_t kPartyArrivalFrames = 297, kFlyArrivalFrames = 291;
// The same for the Escape Rope, counting the A on USE as 1.
inline constexpr std::uint16_t kRopeFrames = 289, kRopeArrivalFrames = 140;

// A lift of 603 and 604 (field-movement.md, Lifts): its row of script::kLifts, the floor it stands at or rides to, and
// the frames since 604 started the ride, counting that frame as 0; kLiftStill while it stands. The ride steps the
// lift and the player kLiftStep (twice for the League's going up) every kLiftStepFrames frames from kLiftFirstStep;
// the sound starts on kLiftSoundFrame and stops with the last step, kLiftArrivedSound plays kLiftArrivedAfter frames
// after it, and the player is free again kLiftEndAfter frames after it.
struct LiftRide {
	std::uint8_t row = 0, floor = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const LiftRide &) const = default;
};
inline constexpr std::uint16_t kLiftStill = 0xFFFF;
inline constexpr std::uint16_t kLiftFirstStep = 4, kLiftStepFrames = 2, kLiftSoundFrame = 2;
inline constexpr std::uint16_t kLiftArrivedAfter = 2, kLiftEndAfter = 4;
inline constexpr std::int32_t kLiftStep = 1 << 12;  // 1.0 in 20.12
inline constexpr std::uint16_t kLiftSound = 0x611, kLeagueLiftSound = 0x614, kLiftArrivedSound = 0x61A;
// The steps of the ride to `ride.floor`, the frame of the last, and the lift's height in 20.12 at `ride.elapsed`.
[[nodiscard]] std::uint16_t liftSteps(const LiftRide &ride);
[[nodiscard]] std::uint16_t liftLastStep(const LiftRide &ride);
[[nodiscard]] std::int32_t liftHeight(const LiftRide &ride);
// The player stands still while the lift rides, until kLiftEndAfter frames after its last step.
[[nodiscard]] bool liftRiding(const LiftRide &ride);
// What the ride plays in its frame: the sounds started, and those stopped.
struct LiftSounds {
	std::vector<std::uint16_t> started, stopped;
};
[[nodiscard]] LiftSounds liftSounds(const LiftRide &ride);

// A heal point's town as Fly sees it (field-movement.md, Fly): its outside tile, whether entering that zone opens it,
// and its number, whose event flag `firstTownFlag` + number marks it open.
struct Town {
	std::uint16_t zone = 0, x = 0, z = 0;
	bool opensOnEntry = false;
	std::uint16_t number = 0;
	bool operator==(const Town &) const = default;
};
inline constexpr rom::CodeTable kTowns{std::nullopt, 0xE97B4};
inline constexpr std::size_t kTownCount = 20;
// The Eterna Gym's walkable tiles by its count of turns (script-commands/700-799.md, Commands 713 and 714): over x
// 5-17, z 7-19, a 13 x 13 grid of bytes, rows by z, for each count 0 to script::kGymTurns; a non-zero byte blocks the
// tile.
inline constexpr std::uint16_t kGymZone = 67;
inline constexpr std::int32_t kGymGridX = 5, kGymGridZ = 7, kGymGridSide = 13;
inline constexpr std::size_t kGymGridCells = std::size_t{kGymGridSide} * kGymGridSide;
inline constexpr std::size_t kGymGrids = std::size_t{script::kGymTurns} + 1;
inline constexpr rom::CodeTable kGymGrid{8, 0x3388};  // overlay 8, loaded at 0x02249960: the grids at 0x0224CCE8
struct GymGrid {
	std::uint16_t zone = kGymZone;
	std::vector<std::uint8_t> cells;  // kGymGrids grids of kGymGridCells, by count
};
// The hidden items (talking.md, Signs): ARM9's table of kHiddenItemCount entries of kHiddenItemSize bytes, a u16 item,
// a u8 count, a byte not read, a zero u16, then the u16 index: the item script's number less kItemScripts. A sign
// whose script is an item script starts it with the entry's item in 0x8000, its count in 0x8001 and its flag (the
// script less kHiddenItemFlags) in 0x8002.
inline constexpr rom::CodeTable kHiddenItemTable{std::nullopt, 0xEA378};
inline constexpr std::size_t kHiddenItemCount = 257, kHiddenItemSize = 8;
inline constexpr std::uint16_t kItemScripts = 8000, kItemScriptsEnd = 8800, kHiddenItemFlags = 7270;
struct HiddenItem {
	std::uint16_t item = 0;
	std::uint8_t count = 0;
	std::uint16_t index = 0;
	bool operator==(const HiddenItem &) const = default;
};
// The table from its bytes; too few bytes, or a word that should be zero and is not, are errors.
[[nodiscard]] Result<std::vector<HiddenItem>> parseHiddenItems(std::span<const std::uint8_t> code);
// What every map load clears, by a warp (`warped`) or across a zone's edge (map-load.md).
void clearMapLoadFlags(script::ScriptState &scripts, bool warped);

// The Distortion World's listed people (field-movement.md, Listed people): overlay 9's table at kListedTable holds
// pairs of a u32 zone and a pointer to a null-ended list of pointers to kListedRecordSize-byte records: a u16 condition
// kind and its value, two u16 words of a pose (not read), then an event file's person (events.md).
inline constexpr std::uint32_t kListedOverlay = 9;
inline constexpr std::size_t kListedTable = 0x9554;  // RAM 0x02252EB4, the overlay loaded at 0x02249960
inline constexpr std::size_t kListedRecordSize = 0x28, kListedPersonAt = 8;
inline constexpr std::size_t kMostListedZones = 64, kMostListed = 32;  // over the 10 zones, 580's 20 records
// When a record's person is up: always; while a bit (the value) of the Distortion World's progress word is clear or
// set; while variable 0x4055 is, is at most or is at least the value; only when 785 adds it; while a flag is clear
// (not read: no record has it); while variable 0x405B is the value.
enum class ListedWhen : std::uint16_t {
	Always, BitClear, BitSet, ProgressIs, ProgressAtMost, ProgressAtLeast, Added, FlagClear, StageIs
};
inline constexpr std::uint16_t kListedKinds = 9, kProgressVariable = 0x4055, kStageVariable = 0x405B;
// The progress word as the harness finds it after a warp from the house state: bits 0-2 set, the others clear
// (tools/harness/field_listed_people.py). `FieldState::distortion` keeps it; only a boulder's fall changes it (O131).
inline constexpr std::uint32_t kDistortionBits = 0x7;
struct ListedRecord {
	ListedWhen when = ListedWhen::Always;
	std::uint16_t value = 0;
	formats::Person person;
	std::uint16_t zone = 0;  // whose list it is in: set by FieldWorld::listed
};
using ListedRecords = std::map<std::uint16_t, std::vector<ListedRecord>>;  // by zone
// The table from overlay 9's bytes, loaded at `base`; a pointer outside them, or an unknown kind, is an error.
[[nodiscard]] Result<ListedRecords> parseListed(std::span<const std::uint8_t> code, std::uint32_t base);
// Whether the record's person is up, `added` when 785 adds it.
[[nodiscard]] Result<bool> listedUp(const ListedRecord &record, const script::ScriptState &scripts, bool added,
								   std::uint32_t progress);
// Listed people's indices start here, in FieldWorld::listed's order.
inline constexpr std::uint16_t kFirstListedIndex = 0x100;

inline constexpr std::uint16_t firstTownFlag = 0x9B0, scentNothingScript = 2028;
inline constexpr std::uint16_t kFlashScript = 10015, kDefogScript = 10014, kChatterScript = 8900;
inline constexpr std::uint16_t kPartySlotVariable = 0x8000;  // the member the scripts name and show
inline constexpr std::uint16_t kCompanionFlag = 0x961;
inline constexpr std::uint8_t kDarkWeather = 16, kFogWeather = 14;
// The calendar (field-weather.md, The calendar): a header's weather from kFirstCalendarWeather on picks a column of
// ARM9's table, a byte each, with a row for each day of a leap year. An error for a column or a day it has not.
inline constexpr rom::CodeTable kWeatherCalendar{std::nullopt, 0xE98F4};
inline constexpr std::size_t kCalendarColumns = 5;
inline constexpr std::uint8_t kFirstCalendarWeather = 0x20;
[[nodiscard]] Result<std::uint8_t> weatherOn(std::span<const std::uint8_t> calendar, std::uint8_t header,
											 std::uint16_t day);
// Set while Flash lights the dark and Defog holds the fog off, through every zone of the caves' map type.
inline constexpr std::uint16_t kFlashFlag = 0x97A, kDefogFlag = 0x97B;
inline constexpr std::uint16_t kMapTypeBits = 0x7F, kCaveMapType = 3, kBikesBit = 0x1000;  // zone header flags
// The Bicycle's check (field-movement.md, The bicycle), as the game numbers its results: allowed, getting off refused,
// someone with the player, or not here (the game's -1).
enum class BikeCheck : std::uint8_t { Allowed = 0, CantGetOff = 1, Companion = 2, NotHere = 3 };
// The flag that keeps the player on the bike (the explainer's reading: Cycling Road's).
inline constexpr std::uint16_t kKeepBikeFlag = 0x996;

// Trainer sight (trainer-sight.md): a trainer who sees the player, by event index, its trainer id, the
// way it looks and the tiles from it to the player (1 to its range).
struct Seen {
	std::uint16_t index = 0;
	std::uint16_t trainer = 0;
	Facing direction = Facing::Down;
	std::uint8_t distance = 0;
	bool operator==(const Seen &) const = default;
};
// How the trainers who saw the player fight, as the sight script reads it (184): one, a double trainer with its
// partner, or two single trainers.
enum class SightKind : std::uint8_t { One = 0, Double = 1, Two = 2 };
struct Sight {
	SightKind kind = SightKind::One;
	std::vector<Seen> seen;  // 1 or 2: slots 0 and 1
	bool operator==(const Sight &) const = default;
};
// An event's looks of this range name a saved variable, which holds the look (looks.md).
inline constexpr std::uint16_t kFirstVariableLook = 101, kLastVariableLook = 116;
constexpr bool namesVariable(std::uint16_t look) {
	return look >= kFirstVariableLook && look <= kLastVariableLook;
}
inline constexpr std::uint16_t kSightScript = 3928;  // the common script a sighting starts
inline constexpr std::uint16_t kFirstBeatenFlag = 0x550;  // + the trainer id: beaten
// Trainer scripts: their number less kFirstTrainerScript - 1 below kSecondTrainerScripts, else less
// kSecondTrainerScripts - 1, is the trainer id.
inline constexpr std::uint16_t kFirstTrainerScript = 3000, kSecondTrainerScripts = 5000;
using TrainerDoubled = std::function<Result<bool>(std::uint16_t trainer)>;  // the trainer's data asks for two

// A trainer walking up to the player after a sighting (trainer-sight.md, The approach), from the frame 182 starts it:
// it faces the player, the "!" shows, a pause, distance - 1 steps, then the player turns to face it.
struct Approach {
	std::uint16_t index = 0;  // the trainer, by event index
	std::uint8_t slot = 0;    // its approach record, 0 or 1
	Facing direction = Facing::Down;  // the trainer's way to the player
	std::uint8_t steps = 0;           // distance - 1
	bool turnsPlayer = true;          // slot 0, or either of two single trainers
	std::uint32_t elapsed = 0;        // frames since 182
	bool operator==(const Approach &) const = default;
};
// Frames from 182 (tools/harness/field_approach.py): the "!" shows from kEmoteFrom until kEmoteTo, steps of
// kApproachStepFrames start at kApproachWalkFrom, and the player turns at kApproachTurnFrom, a step's frames later a
// step.
inline constexpr std::uint32_t kEmoteFrom = 3, kEmoteTo = 77;
inline constexpr std::uint32_t kApproachWalkFrom = 141, kApproachStepFrames = 16, kApproachTurnFrom = 155;
inline constexpr std::uint8_t kApproachSlots = 2;
// A hidden trainer (movement codes kFirstHiddenMovement to kLastHiddenMovement) sits kHiddenDepth under its tile. Its
// approach has no "!": it rises at kRiseFrom, hops until kRiseTo, and the rest comes kEmoteTo - kRiseTo frames sooner
// (tools/harness/field_approach.py).
inline constexpr std::uint16_t kFirstHiddenMovement = 0x33, kLastHiddenMovement = 0x36;
inline constexpr std::int32_t kHiddenDepth = 0x20000;
inline constexpr std::uint32_t kRiseFrom = 3, kRiseTo = 19;
struct FieldState;
// How another zone was entered: over a grid's edge, or by a warp.
enum class Arrival : std::uint8_t { None, Walked, Warped };
// Whether the "!" shows over the trainer.
[[nodiscard]] bool emoting(const FieldState &state, const Approach &a);
// How far above its tile the person is drawn, fx32: below it while hidden, and the hop of a hidden trainer's rise.
[[nodiscard]] std::int32_t riseOf(const FieldState &state, const Person &p);
// The cover over a hidden trainer's tile until it rises: 0 to 3, its movement code less kFirstHiddenMovement.
[[nodiscard]] std::optional<std::uint8_t> coverOf(const FieldState &state, const Person &p);
// Starts a trainer's approach (182), for the person of event index `index`, `distance` tiles from the player.
void startApproach(FieldState &state, const Approach &a, std::uint8_t distance);
// A frame of every approach; returns the slots whose approach ended on it (183 then reads them as done).
std::vector<std::uint8_t> playApproaches(FieldState &state);

// A party menu use being played: frames since the A, and where a warp goes.
struct Using {
	PartyUse use = PartyUse::Teleport;
	std::uint16_t elapsed = 0;
	Location to{};
	bool operator==(const Using &) const = default;
};

// The heights the camera has yet to come to, a frame each, the next first (overworld-view.md, The field camera): its
// height comes 12 frames after its place. Before the first frame of a place it has the height at once.
struct CameraHeights {
	static constexpr std::size_t kLate = 12;
	bool begun = false;
	std::array<std::int32_t, kLate + 1> seen{};
	bool operator==(const CameraHeights &) const = default;
};

struct FieldState {
	std::uint16_t zone = 0;
	std::int32_t x = 0, z = 0;  // tile on the zone's grid, from its top-left corner
	std::int32_t y = 0;         // height, 20.12 fixed point
	Facing facing = Facing::Down;
	Motion motion = Motion::Stand;
	std::uint16_t frame = 0;   // frames of the motion done
	std::uint16_t length = 0;  // frames the motion takes
	std::uint64_t frames = 0;  // steps so far
	// The character's animation counter (docs/design/play.md, "Which frame, when"): the frame within its facing's
	// 16-frame walk sequence, 0-15, or 16 + the frame within the run sequence. The picture is the frame / 4.
	std::uint8_t cycle = 0;
	bool facingLocked = false;  // as Person::facingLocked
	Ride ride = Ride::Walk;
	// The bike's gear, as the save keeps it (block 0 + 0x130C): false the steady one a new save starts in, true the
	// one that speeds up; B switches it on the bike. The speed level, 0-3, the game's player record +0x24
	// (field-movement.md, The bicycle); while sliding, the slide count (ice-and-snow.md, Rises);
	// on push tiles, the way (Motion::Spin).
	bool fastGear = false;
	std::uint8_t speed = 0;
	// The last step ended on ice (behaviour 0x20): the next goes on the way the player faces, whatever is held
	// (ice-and-snow.md). In a Spin, whether another tile follows.
	bool sliding = false;
	// Walking or riding on a bridge, not under it: on from a bridge's end (behaviour 0x70) until a tile that is no
	// bridge's (field-movement.md, Bridges). The save keeps it.
	bool onBridge = false;
	// Held in deep mud: 0 free, else 1 + the presses so far (field-movement.md, Deep mud).
	std::uint8_t mud = 0;
	// 434 with the player's id hides the player from drawing until 433 (400-499.md); a zone entry shows them (`guess`).
	bool unseen = false;
	// The item on Y, save section 3's word at + 0x770 (block 0 + 0xDA0), 0 for none: the bag's REGISTER sets it
	// (field-movement.md, The bicycle).
	std::uint16_t registered = 0;
	std::optional<Climb> climb{};  // while 191 climbs a wall: the pad and the rules leave the player alone
	std::optional<FallRide> fallRide{};  // while 193 carries the player; the record's tile changes at its end
	std::optional<DoorExit> doorExit{};  // after a warp onto a door: the pad and the rules leave the player alone
	std::optional<Passage> passage{};  // while a warp is left by and arrived from: the same
	// Today's row of the calendar (clock::calendarRow), which play sets from its clock each frame and entering a zone
	// reads.
	std::uint16_t calendarDay = 0;
	// The zone's weather: its header's, or that day's by the calendar, set on entering it; 195 and 196 clear it
	// (script-commands/100-199.md, Commands 195 and 196).
	std::uint16_t weather = 0;
	// Save section 6's record 2's zone (script-commands/500-599.md, Commands 512 and 284): the zone a map change left,
	// set by every warp, 190 and party move but not by a walk across a border.
	std::uint16_t previousZone = 0;
	// The zone whose camera setting the view keeps: the last one a warp led into, or play began in; a walk across a border
	// leaves it (overworld-view.md, The field camera). For drawing only.
	std::uint16_t cameraZone = 0;
	// For drawing only: how far the ground under the player within a step is above `y`, and the camera's heights
	// (FieldWorld::followGround).
	std::int32_t groundRise = 0;
	CameraHeights cameraHeights{};
	// Save section 6's record 3, the return point: where a warp that leads back takes the player. Arriving on such a
	// warp keeps the warp taken there; 283 sets it (field-movement.md, Warps that lead back).
	formats::LocationRecord returnPoint{};
	std::optional<Push> push{};
	std::optional<Fall> fall{};  // a pushed boulder falling into a hole
	std::vector<BrokenSnowball> brokenSnowballs{};  // breaking, the oldest first
	std::uint32_t distortion = kDistortionBits;  // the Distortion World's progress word (O131)
	// The Distortion World's plane, region and what it plays (docs/design/distortion-world.md, State).
	distortion::State distortionField{};
	// A ride of the Canalave Gym's lifts, the map block's kind 3 (docs/design/map-blocks.md, State).
	std::optional<map_block::Ride> liftRide{};
	std::optional<map_block::BagSlide> bagSlide{};  // the Veilstone Gym's bag being pushed
	// A filled hole's zone script to start (Fall), set by the step and started by play in the same step.
	std::optional<std::uint16_t> holeScript{};
	// The lift of 603 and 604 under the player, as the script set it up and rode it (field-movement.md, Lifts).
	std::optional<LiftRide> lift{};
	Arrival arrived = Arrival::None;  // how the last step entered another zone, until `place` changes the flags for it
	std::uint8_t standstill = 0;  // frames left in which a border just stepped over holds the whole field
	// Where Dig leads: the tile a warp from an outdoor zone into another was taken from (field-movement.md, From the
	// party menu). None until such a warp.
	std::optional<Location> escape{};
	std::optional<Using> partyUse{};  // while it plays, the pad and the rules leave the player alone
	// Sweet Scent's wait ended this step: whoever holds the wild state draws the encounter (sim::scentDraw) on an
	// encounter tile, and otherwise starts `scentNothingScript`.
	bool scented = false;
	// The camera follows the stand-in (102) rather than the player until it is deleted (700-799.md, 102 and 103).
	bool focusStandIn = false;
	std::array<std::int32_t, 3> drawShift{}, cameraShift{};  // 107's (100-199.md), 20.12; a zone entry drops them
	std::vector<Person> people{};  // the zone's, rebuilt when the zone changes
	// The person the player is talking to (their event index), from the talk's start until no script runs.
	std::optional<std::uint16_t> talking{};
	// Movement lists being played, in the order the scripts gave them. While one moves the player, the pad and the
	// rules leave the player alone.
	std::vector<Scripted> scripted{};
	// Event templates of this zone that commands 390 (tile), 392 (movement) and 393 (facing) changed, by local id, one
	// of each at most: what a person built from them would get. Dropped when the zone's events are read again
	// (script-commands/300-399.md, Command 390).
	std::vector<script::TemplateMove> templates{};
	// Warps of this zone that command 645 sent elsewhere, by index: the zone each now leads to. Dropped when the zone's
	// events are read again (script-commands/600-699.md, Command 645).
	std::vector<script::WarpChange> warps{};
	// Warps of this zone that command 394 moved, by index, one each at most: the tile each now stands on. Dropped when
	// the zone's events are read again (script-commands/300-399.md, Command 394).
	std::vector<script::WarpMove> movedWarps{};
	// Signs of this zone that command 395 moved, by index, one each at most: the tile each now stands on. Dropped when
	// the zone's events are read again. Nothing reads signs yet (script-commands/300-399.md, Command 395).
	std::vector<script::WarpMove> movedSigns{};
	// Trainers walking up to the player after a sighting, at most one a slot.
	std::vector<Approach> approaches{};
	bool operator==(const FieldState &) const = default;
};

// The movement code of the person present with local id `id` (command 685): the first placed person with that id who
// is not hidden by a script, or the player (id 255, whose record holds 1); none otherwise.
std::optional<std::uint16_t> movementOf(const FieldState &state, std::uint16_t id);
// The event flag of the first person present with local id `id`, not hidden; none if no one is (command 101).
std::optional<std::uint16_t> flagOf(const FieldState &state, std::uint16_t id);
// Whether a person is drawn: not hidden or unseen, and with ground or shown without (command 813).
bool drawn(const Person &p);

// What the facing check needs to know of the player's team.
struct Party {
	std::uint8_t badges = 0;  // a bit per badge
	bool surfer = false;      // a member knows Surf (move 57)
};

// The party menu's use of a move: none for a move it does not use on the field, or one not built.
[[nodiscard]] std::optional<PartyUse> partyUseOf(std::uint16_t move);

// Whether a tile's behaviour (the permission word's low byte) is water (field-movement.md, Surfing).
[[nodiscard]] bool isWater(std::uint8_t behaviour, bool onBridge);

// What the player holds during one step.
struct FieldInput {
	std::int8_t dx = 0, dz = 0;  // the direction pad: -1, 0 or 1; only one axis counts, z first
	bool run = false;
	bool shift = false;  // B pressed this frame, not held before: on the bike it switches the gear
	bool passages = false;  // a warp takes its time (Passage), rather than moving the player at once
};

// Versioned and checksummed; a state of another version, or a damaged one, is refused whole.
[[nodiscard]] std::vector<std::uint8_t> save(const FieldState &state);
[[nodiscard]] Result<FieldState> load(std::span<const std::uint8_t> bytes);

// Whether the player is hidden in a door they are about to walk out of, until it is open (DoorExit), or by a passage.
[[nodiscard]] inline bool hiddenInWarp(const FieldState &s) {
	return (s.doorExit && s.doorExit->elapsed < kExitShown) || (s.passage && hiddenInPassage(*s.passage));
}
// Where the player is drawn, in 20.12 fixed point from the grid's top-left corner, 16 units a tile: the middle of the
// tile, moved along the way by the part of a walk, run or hop that is done, or of 191's way to its next tile. For
// drawing only.
[[nodiscard]] std::array<std::int32_t, 3> position(const FieldState &state);
// The way the player's motion goes: where they face, but for a Spin.
[[nodiscard]] Facing motionWay(const FieldState &state);
// The same for a person.
[[nodiscard]] std::array<std::int32_t, 3> position(const Person &person);
// Where the camera looks: the stand-in's position while `focusStandIn` holds and it is present, else the player's.
[[nodiscard]] std::array<std::int32_t, 3> cameraPosition(const FieldState &state);
// Whom it looks at, before the shifts and at the height they have now.
[[nodiscard]] std::array<std::int32_t, 3> cameraFocus(const FieldState &state);

// A grid with what the field needs from it (docs/re/maps.md): blocks by cell, and the zone of each cell if it has a
// zone plane.
struct FieldGrid {
	std::uint8_t width = 0, height = 0;  // in blocks
	std::vector<std::uint16_t> zones;    // per cell, or empty
	std::vector<std::shared_ptr<const formats::Block>> blocks;  // per cell, null for none
};

// The kinds of a zone's level script entries, and when the game runs each (field-movement.md, Level scripts). Types
// 2-4 run at once, to their end, inside the frame; type 1 starts an event.
enum class LevelKind : std::uint8_t {
	Rows = 1,  // the first row whose variable holds its value, checked on each idle frame
	Entry = 2,  // every zone change, by warp or by walking, before the zone's people are placed
	Built = 3,  // each start of the field, after Start, once its map is built
	Start = 4,  // each start of the field, first: after a warp, a load, a battle, a screen that closed the field
};

// Where the world's data comes from: the ROM, or a test's own.
// The field rules take moved warps 0-7 (scripts/field/step.lua, `moved0`-`moved7`).
inline constexpr std::size_t kMovableWarps = 8;
// The most signs the field keeps moved in a zone; the game's count per zone is not read here.
inline constexpr std::size_t kMovableSigns = 32;

class FieldSource {
public:
	virtual ~FieldSource() = default;
	virtual Result<std::uint16_t> gridOf(std::uint16_t zone) = 0;
	virtual Result<FieldGrid> grid(std::uint16_t number) = 0;
	virtual Result<std::vector<formats::Warp>> warps(std::uint16_t zone) = 0;
	virtual Result<std::vector<formats::Person>> people(std::uint16_t zone) = 0;
	virtual Result<std::vector<formats::Trigger>> triggers(std::uint16_t zone) = 0;
	// The zone's own script file and message bank (its header's), for numbers 1-1999.
	virtual Result<formats::ScriptRef> zoneScripts(std::uint16_t zone) = 0;
	// The zone's weather on that row of the calendar, by its header's byte 0x14 (`weatherOn`).
	virtual Result<std::uint8_t> weather(std::uint16_t zone, std::uint16_t day) = 0;
	// The zone header's u16 at +0x16: the map type in bits 0-6, Dig allowed bit 14, Fly and Teleport bit 15
	// (field-movement.md, From the party menu).
	virtual Result<std::uint16_t> zoneFlags(std::uint16_t zone) = 0;
	// The heal points' towns, in the table's order (`kTownCount` of them).
	virtual Result<std::vector<Town>> towns() = 0;
	// The Eterna Gym's zone and grids (`kGymGrid`).
	virtual Result<GymGrid> gymGrid() = 0;
	// The Sunyshore Gym's walkways (`readWalkways`).
	virtual Result<WalkwayRooms> walkways() = 0;
	// The zone's level scripts: the script file its header's +6 names (game-scripts.md, Level scripts).
	virtual Result<formats::LevelScripts> levelScripts(std::uint16_t zone) = 0;
	// The zone's listed records (`parseListed`), none for a zone outside the table.
	virtual Result<std::vector<ListedRecord>> listedPeople(std::uint16_t zone) = 0;
	// The zone below in overlay 9's order (`parseZonesBelow`); none for a zone without one and by default.
	virtual Result<std::optional<std::uint16_t>> zoneBelow(std::uint16_t /*zone*/) { return std::nullopt; }
	// The zone's signs and other background events (events.md, Signs); none by default.
	virtual Result<std::vector<formats::Sign>> signs(std::uint16_t /*zone*/) { return std::vector<formats::Sign>{}; }
	// The hidden items' table (`parseHiddenItems`); none by default.
	virtual Result<std::vector<HiddenItem>> hiddenItems() { return std::vector<HiddenItem>{}; }
	// The zone's boulder holes (`parseHoles`); none by default.
	virtual Result<std::vector<Hole>> holes(std::uint16_t /*zone*/) { return std::vector<Hole>{}; }
	// A Distortion World zone's origin in the shared space (distortion-world.md, tw_arc); none for other zones and by
	// default.
	virtual Result<std::optional<formats::tornworld::Tile>> origin(std::uint16_t /*zone*/) {
		return std::optional<formats::tornworld::Tile>{};
	}
};

// The ROM's zone table, grids, blocks and event files.
[[nodiscard]] Result<std::unique_ptr<FieldSource>> romFieldSource(const rom::Image &image);
// The game's script files (scr_seq.narc) of the ROM, for talking and the script runner; valid while `image` is.
[[nodiscard]] Result<script::Files> scriptFiles(const rom::Image &image);

// The world's answers, read from a source once and kept. Every answer depends only on the arguments and the ROM, so the
// rules stay functions of the state and the input.
class FieldWorld {
public:
	static constexpr std::int64_t none = -1;
	static constexpr std::int64_t noHeight = INT32_MIN;
	static constexpr std::int32_t kTileUnits = 16 << 12;  // a tile is 16 units

	explicit FieldWorld(std::unique_ptr<FieldSource> source);

	// The tile's permission word, or `none` off every block of the zone's grid.
	Result<std::int64_t> permission(std::uint16_t zone, std::int32_t x, std::int32_t z);
	// Whether the Eterna Gym's grid for `count` turns blocks the tile: false in other zones and off the grid.
	Result<bool> gymBlocks(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int64_t count);
	// Whether a rectangle the walkways list for `input` (walkwaysInput) holds the tile; false with `kNoWalkways`. The
	// game tests this in any zone while the map block is the walkways'.
	Result<bool> walkwayBlocks(std::int32_t x, std::int32_t z, std::int64_t input);
	// The ground's height at the tile's middle: of the plates under it, the one nearest `y`. `noHeight` if none.
	Result<std::int64_t> height(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y);
	// How far the tile's own ground rises from its middle toward its edge at `way`; 0 where either has no height.
	Result<std::int64_t> rise(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y, Facing way);
	// The zone of the cell the tile is in, where the grid has a zone plane; else the zone itself.
	Result<std::int64_t> zoneAt(std::uint16_t zone, std::int32_t x, std::int32_t z);
	// The model of a door near the tile, as 360 looks for one (script-commands/300-399.md, Commands 360-364): the first
	// placement, block by block in grid order around the tile, whose model is in `doors` and whose tile lies within x -
	// 1 to x + 2 and z to z + 1. None if there is none.
	Result<std::optional<std::uint16_t>> doorAt(std::uint16_t zone, std::int32_t x, std::int32_t z,
												std::span<const std::uint32_t> doors);
	// The door models doorAt looks for on arriving on a door (the ROM's table; play.h kDoorModelTable); none until set.
	void useDoors(std::vector<std::uint32_t> models) { doors_ = std::move(models); }
	void useCanalaveWalls(map_block::GymWalls walls) { canalaveWalls_ = std::move(walls); }
	[[nodiscard]] const map_block::GymWalls &canalaveWalls() const { return canalaveWalls_; }
	// The zone header's map type and flags (FieldSource::zoneFlags).
	Result<std::uint16_t> zoneFlags(std::uint16_t zone) { return source_->zoneFlags(zone); }
	[[nodiscard]] std::span<const std::uint32_t> doors() const { return doors_; }
	// The model of a prop placed on the tile whose model is in `models`, as 368 looks for a switch
	// (script-commands/300-399.md, Command 368). None if there is none.
	Result<std::optional<std::uint16_t>> propOn(std::uint16_t zone, std::int32_t x, std::int32_t z,
												std::span<const std::uint32_t> models);
	// The first prop of `models` in the blocks around the tile, on any tile, as 587 finds the PC (Commands 587-589).
	Result<std::optional<script::PropAt>> propNear(std::uint16_t zone, std::int32_t x, std::int32_t z,
												   std::span<const std::uint32_t> models);
	// The first prop of `models` in the blocks around the ranges, in grid order, on a tile in them unless `anyTile`.
	Result<std::optional<script::PropAt>> propIn(std::uint16_t zone, std::array<std::int32_t, 2> xs,
												 std::array<std::int32_t, 2> zs, std::span<const std::uint32_t> models,
												 bool anyTile = false);
	// The zone's first warp on the tile from warp `from` on, or `none`: a tile may have several (field-movement.md, Warps).
	Result<std::int64_t> warpAt(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int64_t from = 0);
	Result<formats::Warp> warp(std::uint16_t zone, std::int64_t index);
	// The zone's people as placed by its event file: standing, facing as the event says, on the ground nearest the
	// event's height. A person whose event flag is set in `scripts` is not placed; a look that names a saved
	// variable (101 on) is that variable's value (looks.md).
	Result<std::vector<Person>> people(std::uint16_t zone, const script::ScriptState &scripts,
									  std::uint32_t progress = kDistortionBits);
	// The value of the boulder hole on the tile, if one is there.
	Result<std::optional<std::uint32_t>> holeAt(std::uint16_t zone, std::int32_t x, std::int32_t z);
	// The listed records a zone puts up, each with its zone: its own, then the zone below's in overlay 9's order, as
	// the game loads both (field-movement.md, Listed people). Index i is person kFirstListedIndex + i. In a Distortion
	// World zone the records hold the shared space's tiles (tw_arc); listedPerson takes the zone's origin off them.
	Result<std::vector<ListedRecord>> listed(std::uint16_t zone);
	// The Distortion World's setup at a start of the field (distortion-world.md, Listed people at a field start): in
	// zones 573-583, adds the listed people whose condition holds and who are not up, by their zone and id, as entry
	// places them; takes no one away. Elsewhere it does nothing.
	Result<void> placeListed(FieldState &state, const script::ScriptState &scripts);
	// Fills `state.people` and `state.weather` for its zone: for a state made by hand, as a game's start. `left`
	// is the field before a walk over the border from another zone, whose people 108 kept, and those both zones list, go on.
	Result<void> enter(FieldState &state, const script::ScriptState &scripts, const FieldState *left = nullptr);
	// As above with a new game's script state (no flag set, every variable 0), for callers that keep none yet.
	Result<void> enter(FieldState &state);

	// Talking, called when A is pressed: if the player stands and no script runs, and a person stands on the tile
	// the player faces with a script, that script is started in `scripts` and `state.talking` names the person.
	// With no one there, the faced tile's behaviour may start a field move's script (field-movement.md, Facing a
	// field move's tile): a waterfall 10006, a climb wall 10003, and water 10004 for a walker with `party`'s badge 3
	// and Surf; and facing up at a honey tree script 2008. Returns whether a script started.
	Result<bool> talk(FieldState &state, script::ScriptState &scripts, const script::Files &files,
					  const Party &party = {});
	// A signboard read without A (talking.md, Signboards): when the player stands facing up at one, or at a sign of
	// kind 1, and no script runs, starts its script as talking does. Called as a step or a turn ends, and on an idle
	// frame with up held. Returns whether a script started.
	Result<bool> readBoard(FieldState &state, script::ScriptState &scripts, const script::Files &files);
	// The party menu's check of a use in the player's zone, with `party`'s badges and the flags in `scripts`.
	Result<UseCheck> check(const FieldState &state, const script::ScriptState &scripts, const Party &party, PartyUse use);
	// Uses a move from the party menu, on the frame of the A that picks it, for party member `slot`: Flash, Defog and
	// Chatter start their scripts with the slot in `kPartySlotVariable`; Teleport (to `to`, the heal point's tile),
	// Dig and the Escape Rope (to `state.escape`), Fly (to `to`, one of `flyTowns`, on the frame of the town map's A)
	// and Sweet Scent start `state.partyUse`. Refused: a use the check does not allow, a player not standing or a
	// script running, Teleport without `to`, Fly to a tile that is not an open town's, and Dig with no escape.
	Result<void> use(FieldState &state, script::ScriptState &scripts, const script::Files &files, const Party &party,
					 PartyUse use, std::uint8_t slot, std::optional<Location> to = {});
	// The Bicycle's check in the player's place, with the flags in `scripts`.
	Result<BikeCheck> bikeCheck(const FieldState &state, const script::ScriptState &scripts);
	// Uses the Bicycle: on the bike, gets off and drops the bike's music; else gets on and plays it. The speed level is
	// 0 after either. Refused: a check that does not allow it, a player not standing or a script running.
	Result<void> useBike(FieldState &state, script::ScriptState &scripts);
	// Starts script `number` from the field, as the party menu and the faced tile do.
	Result<void> startScript(const FieldState &state, script::ScriptState &scripts, const script::Files &files,
							 std::uint16_t number);
	// The towns Fly may go to, as their outside tiles facing down, in the table's order: those whose flag is set.
	Result<std::vector<Location>> flyTowns(const script::ScriptState &scripts);
	Result<bool> newTown(std::uint16_t zone, const script::ScriptState &scripts);  // entering `zone` opens it for Fly
	// Whether the zone is outdoors: its grid is the overworld's (0).
	Result<bool> outdoors(std::uint16_t zone);
	// The script number the zone's level scripts give for `kind`, if any: for Entry, Built and Start the first entry of
	// the kind (its value's low half); for Rows the first row whose variable holds its value, both read as operands
	// (`script::value`).
	Result<std::optional<std::uint16_t>> levelScript(std::uint16_t zone, LevelKind kind,
													 const script::ScriptState &scripts);
	// The script of the zone's first step trigger whose area holds the player's tile and whose variable holds its value
	// (events.md, Triggers), if any. Asked when a walk ends on a new tile.
	Result<std::optional<std::uint16_t>> trigger(const FieldState &state, const script::ScriptState &scripts);
	// The trainer sight test (trainer-sight.md), on the player's tile, or the one a step began onto:
	// the first person in order whose line reaches the player and whose trainer is not beaten; with `twoUsable` (two
	// party members able to fight) or the companion, a double trainer with its partner; a second single
	// trainer when either holds, else the first alone. None when no one sees the player, or a double trainer does
	// without two.
	// Whether tile (x, z) stops a person going `way` onto it at height `y` (trainer-sight.md, The sight test): no
	// tile, permission bit 15, behaviour 0xFF, a wall on the side entered, ground 0x14000 or more above or below, or
	// another person when `people`. The sight test's line and a pushed boulder (field-movement.md, Strength) use it.
	Result<bool> stops(const FieldState &state, std::int32_t x, std::int32_t z, Facing way, std::int32_t y, bool people);
	Result<std::optional<Sight>> sight(const FieldState &state, const script::ScriptState &scripts, bool twoUsable,
									   const TrainerDoubled &doubled);

	// After the scripts' frame: makes what they asked of the field (104: the person talked to turns to face the
	// player; 523: the person talked to gets movement code 14 + facing; 58, 59: the player turns; 94: movement
	// lists, played a frame a call, each taking one off `scripts.moving` when done; 182: the trainers' approaches) and
	// forgets the talk once no script runs.
	void follow(FieldState &state, script::ScriptState &scripts) const;
	// After `follow`, in this order:
	// - keeps 390's, 392's and 393's template changes for an id the zone has a template for, and 645's warp changes for
	//   a warp the zone has;
	// - places the people 100 asked for from the zone's templates, with what 390, 392 and 393 changed, and takes the
	//   94 lists that waited for them (field_parts::takeMovements);
	// - puts the people and the player 391 asked for on their tiles, on the ground nearest the height given, standing
	//   and facing as asked (failing for a 391 id no one present has);
	// - makes 191's climb a tile at a time, 192's surf, 193's carry and 195's and 196's clearing of the weather;
	// - makes 693's tile the escape location;
	// - clears Strength's flag after a step into another zone;
	// - last makes 190's warp, entering its zone, which clears it too.
	Result<void> place(FieldState &state, script::ScriptState &scripts);

	// The frame's last: sets what the drawing needs of the ground, `groundRise` and `cameraHeights`; `before` is the state
	// the frame began with.
	Result<void> followGround(const FieldState &before, FieldState &state);

	// The functions rules call, by these names.
	std::vector<lua::HostFunction> hostFunctions();

	// The event of person `index` of the zone: its event file's, or its listed record's.
	Result<formats::Person> talkEvent(std::uint16_t zone, std::uint16_t index);

private:
	Result<const FieldGrid *> gridFor(std::uint16_t zone);
	// height(), `offX` and `offZ` from the tile's middle, 20.12.
	Result<std::int64_t> heightAt(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y, std::int32_t offX,
								  std::int32_t offZ);
	Result<const std::vector<formats::Warp> *> warpsOf(std::uint16_t zone);
	// What entering a zone does to the flags: Strength's ends, and the first town whose outside zone it is, if entering
	// opens it, is opened; a warp out of the caves puts Flash's and Defog's out (field-weather.md, Which weather).
	Result<void> entered(std::uint16_t zone, script::ScriptState &scripts, Arrival arrival);
	// The person template `index` of the zone places, none if its flag is set; `origin` is taken off its tile and
	// height (a Distortion World zone's, for its listed people).
	Result<std::optional<Person>> personOf(std::uint16_t zone, std::size_t index, const formats::Person &e,
										   const script::ScriptState &scripts, formats::tornworld::Tile origin = {});
	// The zone's signs, those 395 moved on their new tiles.
	Result<std::vector<formats::Sign>> signsOf(const FieldState &state);
	// Starts the person's script, if they have one, naming them in 0x800D and `state.talking`.
	Result<bool> talkTo(FieldState &state, script::ScriptState &scripts, const script::Files &files, const Person &person);
	// The script number of person `index` of the zone: its event's, or its listed record's.
	Result<std::uint16_t> talkScript(std::uint16_t zone, std::uint16_t index);
	// The person of listed record `index` (`listed`), none if its condition (with 785 when `added`) or flag says so.
	Result<std::optional<Person>> listedPerson(std::uint16_t zone, std::size_t index, const ListedRecord &r,
											   const script::ScriptState &scripts, bool added, std::uint32_t progress);

	std::unique_ptr<FieldSource> source_;
	std::vector<std::uint32_t> doors_;
	std::map<std::uint16_t, std::uint16_t> gridOf_;
	std::optional<GymGrid> gym_;
	std::optional<WalkwayRooms> walkways_;
	map_block::GymWalls canalaveWalls_;  // the Canalave Gym's walls; without them its map collision stands
	std::map<std::uint16_t, FieldGrid> grids_;
	std::map<std::uint16_t, std::vector<formats::Warp>> warps_;
	std::map<std::uint16_t, formats::LevelScripts> levels_;
};

// The step: the rules over the state, with the world's answers.
class Field {
public:
	// The world must outlive the field.
	[[nodiscard]] static Result<Field> load(const std::filesystem::path &folder, FieldWorld &world);
	[[nodiscard]] static Result<Field> compile(std::span<const lua::Source> sources, FieldWorld &world);

	// The next state; on an error the state is not changed and the error names the rule's file and line. When the zone
	// changes, its people are placed anew, by the flags and variables in `scripts`. While a script runs the pad is
	// not read: the input counts as nothing held (game-scripts.md). B runs only with `scripts.runningShoes`.
	[[nodiscard]] Result<FieldState> step(const FieldState &state, const FieldInput &input,
										  const script::ScriptState &scripts);
	// As above with a new game's script state, for callers that keep none yet: no running shoes, so B does not run.
	[[nodiscard]] Result<FieldState> step(const FieldState &state, const FieldInput &input);

private:
	Field(lua::Rules rules, FieldWorld &world) : rules_(std::move(rules)), world_(&world) {}
	// A step while a party menu use plays: Sweet Scent's wait, or the warp of Teleport or Dig and the arrival after.
	Result<FieldState> playUse(const FieldState &state, const script::ScriptState &scripts);
	// The walk out of a door that a warp from `from` onto `arrived`'s tile starts, if any (DoorExit).
	Result<std::optional<DoorExit>> doorExit(std::uint16_t from, const FieldState &arrived);
	// A step of the walk out of a door: the frame count, the walk's tile, and its end.
	Result<FieldState> walkOut(const FieldState &state);
	// A warp's passage (field_passage.cpp): its start, a step of it, the warp itself, and the arrival's start.
	Result<Passage> leave(const FieldState &state, std::uint16_t warp, std::uint16_t target, bool door);
	Result<FieldState> pass(const FieldState &state, const script::ScriptState &scripts);
	Result<FieldState> goThrough(const FieldState &state, const script::ScriptState &scripts);
	Result<void> arrive(FieldState &next, PassageKind kind);
	// A step into another zone: Dig's way out, the door's exit, and the people carried or placed anew.
	Result<void> changeZone(const FieldState &state, FieldState &next, const script::ScriptState &scripts);
	lua::Rules rules_;
	FieldWorld *world_;  // not owned: outlives the field
};

}  // namespace pt::sim
