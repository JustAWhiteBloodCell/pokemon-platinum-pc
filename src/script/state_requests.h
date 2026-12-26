#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "script/state_types.h"

// The script state's types and limits, second part: the requests the commands leave and the contexts (state.h holds
// the state itself).
namespace pt::script {

// 776 makes the hidden stand-in that special object 0xF1 names, on a tile; 777 deletes it (script-commands/700-799.md,
// Commands 776 and 777). 102 makes it with the camera on it, and 103 deletes it with the camera back on the player
// (Commands 102 and 103).
// A PC box slot's Pokémon, as 591 and 593 read it (script-commands/500-599.md, Commands 590, 591 and 593): its
// original trainer's id's low half (A + 0x04), whether it is an egg, and its nickname (C + 0).
struct BoxMember {
	std::uint16_t trainerId = 0;
	bool egg = false;
	std::array<std::uint16_t, 11> nickname{};
	std::uint16_t species = 0;  // as held, an egg's too
	std::uint8_t form = 0;      // B + 0x18 bits 3-7 (saves.md, Forms)
	bool operator==(const BoxMember &) const = default;
};
// The PC's slots: 18 boxes of 30 (saves.md, Boxes).
inline constexpr std::size_t kBoxSlots = 18 * 30, kSlotsPerBox = 30;

struct StandInChange {
	bool made = false;
	std::uint16_t x = 0, z = 0;
	bool camera = false;
	bool operator==(const StandInChange &) const = default;
};
inline constexpr std::uint16_t kStandInObject = 0xF1;
// The people 817 raises, and how high, in tiles (script-commands/800-899.md, Commands 817 and 818).
inline constexpr std::array<std::uint16_t, 2> kRaisedIds{0x20, 2};
inline constexpr std::int32_t kRaisedTiles = 9;
// What 813, 814, 818 and 825 ask of the people with no ground (script-commands/800-899.md, Command 813): 813 shows
// everyone such a person is and gives them the player's height, 814 and 818 hide them again, and 825 only person
// `kLiftedId`. The field takes them in order, at most `kGroundShows` a frame.
enum class GroundShow : std::uint8_t { ShowAll, HideAll, HideLifted };
inline constexpr GroundShow kLastGroundShow = GroundShow::HideLifted;
inline constexpr std::size_t kGroundShows = 8;
// The person 824 lifts and 825 hides again (Commands 824 and 813).
inline constexpr std::uint16_t kLiftedId = 0xF;
// The object id that names the player in movement and placement commands.
inline constexpr std::uint16_t kPlayerObject = 0xFF;
// The ways an object faces, and the badges a save holds.
// The bike's music, which getting on plays and keeps over the zone's (script-commands/200-299.md, Command 200).
inline constexpr std::uint16_t kBikeMusic = 0x480;
inline constexpr std::uint16_t kFacings = 4, kBadges = 8, kLastSpecies = 493;
// The bytes of the Pokédex's seen bits (save section 7 + 0x44).
inline constexpr std::size_t kDexBytes = 0x40;
// The warps 645 changes, the zone's first.
inline constexpr std::uint8_t kWarpsChanged = 4;
// The Pokétch's apps the game keeps, and the frames 305 holds its script while the touch screen changes
// (script-commands/300-399.md, Commands 305-308).
inline constexpr std::uint16_t kWatchAppCount = 25, kWatchFrames = 18;
// 309 with no link goes on this many frames after it runs (script-commands/300-399.md, Commands 309 and 310).
inline constexpr std::uint16_t kLinkSyncFrames = 3;
// 154's answer when no party member knows the move (script-commands/100-199.md, Commands 154, 214 and 197).
inline constexpr std::uint16_t kNoMember = 6;
// The field-move cut-in 197 starts: the party slot shown and its species (0 for an egg), and frames since it started.
struct CutIn {
	std::uint8_t slot = 0;
	std::uint16_t species = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const CutIn &) const = default;
};
// 197 holds its script `kCutInFrames` frames, and the cut-in asks for the Pokémon's cry `kCutInCryFrame` frames in.
inline constexpr std::uint16_t kCutInFrames = 122, kCutInCryFrame = 73;
// 198's spin into the contest outfit (script-commands/100-199.md, Command 198): frames since it started. The field
// turns the player to `outfitSpinFacing` and, from `kOutfitLookFrame`, draws the outfit look (`ScriptState::
// contestOutfit`); the spin is over at the last turn, `kOutfitSpinFrames`.
struct OutfitSpin {
	std::uint16_t elapsed = 0;
	bool operator==(const OutfitSpin &) const = default;
};
// The frames of the spin's 33 turns: slowing, then quick, then slowing again.
inline constexpr std::array<std::uint16_t, 33> kOutfitSpinTurns{2,  12, 22, 32, 42, 48, 54, 60, 66, 68,  70,
																72, 74, 76, 78, 80, 84, 86, 88, 90, 92,  94,
																96, 98, 100, 106, 112, 118, 124, 134, 148, 166, 188};
inline constexpr std::uint16_t kOutfitLookFrame = 84, kOutfitSpinFrames = 188;
// 198 lets its script go on this many frames after it.
inline constexpr std::uint16_t kOutfitSpinHold = 191;
// The facings it turns through (the field's numbers: down, left, up, right), from the first turn.
inline constexpr std::array<std::uint8_t, 4> kOutfitSpinFacings{1, 2, 0, 3};
// The facing the spin shows at its frame, none before its first turn.
[[nodiscard]] constexpr std::optional<std::uint8_t> outfitSpinFacing(const OutfitSpin &spin) {
	std::size_t turns = 0;
	while (turns < kOutfitSpinTurns.size() && kOutfitSpinTurns[turns] <= spin.elapsed) {
		++turns;
	}
	if (turns == 0) {
		return std::nullopt;
	}
	return kOutfitSpinFacings[(turns - 1) % kOutfitSpinFacings.size()];
}
// Which field move a Mount plays.
enum class MountKind : std::uint8_t { Surf = 0, Climb = 1, Waterfall = 2 };
// 192's Surf, 191's Rock Climb or 193's Waterfall (script-commands/100-199.md, Commands 191, 192 and 193): the party
// slot and its species, and frames since the command. The cut-in starts `kMountCutInFrame` frames in. Surf: the field
// puts the player on the water from `kMountRideFrame`, and the script goes on after `kMountFrames`. Rock Climb: the
// field starts the climb at `kMountRideFrame` and drops the mount when it ends. Waterfall: at `kWaterfallFrames` the
// field carries the player over the waterfall and the script goes on.
struct Mount {
	std::uint8_t slot = 0;
	std::uint16_t species = 0;
	std::uint16_t elapsed = 0;
	MountKind kind = MountKind::Surf;
	bool operator==(const Mount &) const = default;
};
inline constexpr std::uint16_t kMountCutInFrame = 2, kMountRideFrame = 125, kMountFrames = 143, kWaterfallFrames = 316;
// By MountKind: the frame the field is asked for the ride, and the frame the script goes on (none: the field ends it).
inline constexpr std::array<std::uint16_t, 3> kMountAsks{kMountRideFrame, kMountRideFrame, kWaterfallFrames};
inline constexpr std::array<std::optional<std::uint16_t>, 3> kMountEnds{kMountFrames, std::nullopt, kWaterfallFrames};
// The break 670 starts (script-commands/600-699.md, Command 670): its kind (0 Cut, 1 Rock Smash, 2 file 215's), the
// variable it sets to 1 `kBreakFrames` frames after 670, and frames since it started.
struct Break {
	std::uint8_t kind = 0;
	std::uint16_t variable = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const Break &) const = default;
};
inline constexpr std::uint16_t kBreakFrames = 92;

// 617's shake of a person's sprite (script-commands/600-699.md, Command 617): the person's id, the cycles, the degrees
// a step and the two sizes, in world units, as given; `elapsed` counts the frames since 617's. A step comes every
// kShakeStepFrames frames from the frame after 617's: it shows sin(angle) times the sizes on x and z, then adds `speed`
// to the angle, which goes back to 0 at kShakeTurn, one cycle less. The step that ends the last cycle shows no offset,
// and the script goes on in its frame. Only speeds of a multiple of kShakeSpeedUnit are measured.
struct PersonShake {
	std::uint16_t person = 0, cycles = 0, speed = 0, x = 0, z = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const PersonShake &) const = default;
};
inline constexpr std::uint16_t kShakeTurn = 360, kShakeSpeedUnit = 45, kShakeStepFrames = 2;
// The sine of each multiple of kShakeSpeedUnit below kShakeTurn, in 4096ths, as the game's table gives it.
inline constexpr std::array<std::int32_t, kShakeTurn / kShakeSpeedUnit> kShakeSines{0,	   2896, 4096,	2896,
																				   0,	   -2896, -4096, -2896};
// The steps of one cycle and of the whole shake, and the frames from 617's to the last.
[[nodiscard]] constexpr std::uint32_t shakeCycleSteps(const PersonShake &s) {
	return s.speed == 0 ? 0 : (std::uint32_t{kShakeTurn} + s.speed - 1u) / s.speed;
}
[[nodiscard]] constexpr std::uint32_t shakeSteps(const PersonShake &s) {
	return std::uint32_t{s.cycles} * shakeCycleSteps(s);
}
[[nodiscard]] constexpr std::uint32_t shakeFrames(const PersonShake &s) {
	return shakeSteps(s) == 0 ? 0 : kShakeStepFrames * (shakeSteps(s) - 1) + 1;
}
// The offset shown at `s.elapsed`, x then z, in world units of 4096ths.
[[nodiscard]] constexpr std::array<std::int32_t, 2> shakeOffset(const PersonShake &s) {
	if (s.elapsed == 0 || s.elapsed >= shakeFrames(s)) {
		return {0, 0};
	}
	const std::uint32_t step = (s.elapsed - 1u) / kShakeStepFrames;
	const std::uint32_t angle = step % shakeCycleSteps(s) * s.speed;
	const std::int32_t sine = kShakeSines[angle / kShakeSpeedUnit % kShakeSines.size()];
	return {sine * s.x, sine * s.z};
}
inline constexpr std::uint8_t breakKinds = 3;

// A person's own movement paused (98) or let go on (99) (script-commands/000-099.md, Commands 98 and 99).
struct PauseSet {
	std::uint16_t id = 0;
	bool paused = false;
	bool operator==(const PauseSet &) const = default;
};

// Whether a person (by local id) stays when the player walks into another zone, as command 108 sets it.
struct KeepSet {
	std::uint16_t id = 0;
	bool kept = false;
	bool operator==(const KeepSet &) const = default;
};

// A door a script set up with 360 (script-commands/300-399.md, Commands 360-364), by its tag, for 363 and 364 to open
// and close.
struct Door {
	std::uint8_t tag = 0;
	std::uint16_t x = 0, z = 0;  // the tile 360 named
	std::uint16_t model = 0;  // of the prop found
	std::uint8_t animation = 0;  // `kDoorOpens`, `kDoorCloses`, or `kDoorStill` before either
	std::uint16_t elapsed = 0;  // frames since the animation started, up to `doorFrames`
	bool operator==(const Door &) const = default;
};
inline constexpr std::uint8_t kDoorOpens = 0, kDoorCloses = 1, kDoorStill = 0xFF;
// The sound a door's open (animation 0) or close makes, by the door's model (script-commands/300-399.md, Commands
// 360-364).
inline std::optional<std::uint16_t> doorSound(std::uint16_t model, std::uint8_t animation) {
	constexpr std::array<std::uint16_t, 6> kHeavy{70, 75, 298, 427, 456, 484};
	constexpr std::uint16_t kSliding = 442;
	constexpr std::uint16_t kHeavyOpens = 1544, kSlidingOpens = 1492, kOpens = 1541, kCloses = 1543;
	const bool isHeavy = std::ranges::contains(kHeavy, model);
	if (animation == kDoorOpens) {
		return isHeavy ? kHeavyOpens : model == kSliding ? kSlidingOpens : kOpens;
	}
	if (isHeavy || model == kSliding) {
		return std::nullopt;
	}
	return kCloses;
}
inline constexpr std::size_t kMostDoors = 16;
// The animation of a zone's prop of model 0x1F2 that 572 started (script-commands/500-599.md, Command 572), for whoever
// draws it and plays its sounds: the animation (0 or 1), the set the command named (the rounds of its poses), and the
// frames since it started, up to `propAnimationFrames(set)`, when it ends.
struct PropAnimation {
	std::uint8_t animation = 0, set = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const PropAnimation &) const = default;
};
// The sounds the animation asks for, and the frames after 572 they start on; each round of poses takes
// kPropRoundFrames (script-commands/500-599.md, Command 572).
inline constexpr std::uint16_t kPropStartSound = 0x612, kPropStartFrame = 4;
inline constexpr std::uint16_t kPropEndSound = 0x5F1, kPropRoundFrames = 62, kPropEndAfterRounds = 2;
// After the end sound starts, the animation runs this many frames more.
inline constexpr std::uint16_t kPropEndSoundFrames = 66;
constexpr std::uint16_t propEndFrame(std::uint8_t set) {
	return static_cast<std::uint16_t>(kPropEndAfterRounds + kPropRoundFrames * set);
}
constexpr std::uint16_t propAnimationFrames(std::uint8_t set) {
	return static_cast<std::uint16_t>(propEndFrame(set) + kPropEndSoundFrames);
}
// 602's balls on the Hall of Fame machine (script-commands/600-699.md, Command 602), for whoever draws them: the balls
// (V, 1 to kLeagueBalls) and the frames since 602. Ball n shows from kLeagueBallFrom + kLeagueBallEvery n. The balls'
// animation starts kLeagueGlowAfter frames after the last one shows and steps a frame every kLeagueGlowStep, for
// kLeagueGlowFrames; then the balls are gone.
inline constexpr std::uint8_t kLeagueBalls = 6;
inline constexpr std::uint16_t kLeagueBallFrom = 7, kLeagueBallEvery = 34, kLeagueGlowAfter = 32, kLeagueGlowStep = 2;
inline constexpr std::uint16_t kLeagueGlowFrames = 68 * kLeagueGlowStep;  // bm_anime member 31's 68 frames
struct LeagueProp {
	std::uint8_t balls = 1;
	std::uint16_t elapsed = 0;
	bool operator==(const LeagueProp &) const = default;
};
constexpr std::uint16_t leagueGlowFrom(std::uint8_t balls) {
	return static_cast<std::uint16_t>(kLeagueBallFrom + kLeagueBallEvery * (balls - 1) + kLeagueGlowAfter);
}
constexpr std::uint16_t leaguePropFrames(std::uint8_t balls) {
	return static_cast<std::uint16_t>(leagueGlowFrom(balls) + kLeagueGlowFrames);
}
// The balls shown, and the frames since their animation started while it runs.
constexpr std::uint8_t leagueBallsShown(const LeagueProp &p) {
	if (p.elapsed < kLeagueBallFrom || p.elapsed >= leaguePropFrames(p.balls)) {
		return 0;
	}
	return static_cast<std::uint8_t>(std::min<int>(p.balls, (p.elapsed - kLeagueBallFrom) / kLeagueBallEvery + 1));
}
constexpr std::optional<std::uint16_t> leagueGlowFrame(const LeagueProp &p) {
	if (p.elapsed < leagueGlowFrom(p.balls) || p.elapsed >= leaguePropFrames(p.balls)) {
		return std::nullopt;
	}
	return static_cast<std::uint16_t>(p.elapsed - leagueGlowFrom(p.balls));
}
// The looping animation of a zone's prop that 606 started (script-commands/600-699.md, Commands 606 and 607), for
// whoever draws it: the frames since 606, and whether 607 has parked it at the end of a round.
struct PropRounds {
	std::uint16_t elapsed = 0;
	bool parked = false;
	// The zone 606 ran in; entering another ends the rounds (`sim::FieldWorld::entered`). None where no field was
	// given.
	std::optional<std::uint16_t> zone;
	bool operator==(const PropRounds &) const = default;
};
// Its first round ends this many frames after 606, each later one this many after the last; 607 goes on at the end
// of the first round at least kPropRoundMargin frames off, or after kPropParkedFrames once the animation is parked.
inline constexpr std::uint16_t kPropFirstRound = 131, kPropRound = 122, kPropRoundMargin = 8, kPropParkedFrames = 6;
// A Great Marsh visit (script-commands/500-599.md, Commands 514 and 795): save section 6's balls left (+ 0x98) and
// steps (+ 0x96), and the 8-byte record at save section 27 + 0xB80, whose byte `kMarshVisiting` 514 sets as a visit
// starts and whose byte `kMarshCatches` counts the visit's catches.
struct Marsh {
	std::uint16_t balls = 0, steps = 0;
	std::array<std::uint8_t, 8> record{};
	bool operator==(const Marsh &) const = default;
};
inline constexpr std::uint16_t kMarshBalls = 30, kMarshFlag = 0x967;  // a visit's balls; the flag set during a visit
inline constexpr std::size_t kMarshVisiting = 0, kMarshCatches = 7;
// How many poses a door's animation has, by its model, opening as shutting: the frame counts of its files in
// bm_anime.narc. It steps every other frame (script-commands/300-399.md, Commands 360-364).
inline std::uint16_t doorPoses(std::uint16_t model) {
	constexpr std::array<std::uint16_t, 3> kGlass{70, 427, 456}, kTenPoses{128, 298, 484};
	constexpr std::array<std::uint16_t, 2> kNinePoses{441, 442};
	constexpr std::uint16_t kGlassHas = 15, kTen = 10, kNine = 9, kMost = 8;
	return std::ranges::contains(kGlass, model)		 ? kGlassHas
		   : std::ranges::contains(kTenPoses, model)	 ? kTen
		   : std::ranges::contains(kNinePoses, model) ? kNine
													 : kMost;
}
// The PC's models, which 587 looks for, and the frames the PC's screen takes to switch on or off
// (script-commands/500-599.md, Commands 587-589).
inline constexpr std::array<std::uint32_t, 4> kPcModels{119, 112, 115, 248};
inline constexpr std::uint16_t kPcFrames = 37;
// Frames the animation of a prop under a tag takes: a door's shutting one more than its opening
// (tools/harness/script_door_models.py).
inline std::uint16_t doorFrames(std::uint16_t model, std::uint8_t animation) {
	if (std::ranges::contains(kPcModels, model)) {
		return kPcFrames;
	}
	const int steps = 2 * (doorPoses(model) - 1);
	return static_cast<std::uint16_t>(animation == kDoorCloses ? steps : steps - 1);
}

// A sound player's volume asked for by 643 (script-commands/600-699.md, Command 643): the player that plays the
// sequence.
struct SequenceVolume {
	std::uint16_t sequence = 0;
	std::uint8_t volume = 0;
	bool operator==(const SequenceVolume &) const = default;
};
inline constexpr std::uint8_t kMaxSequenceVolume = 127;

inline constexpr std::array<std::uint16_t, 6> kGroup1Kinds{2, 7, 11, 13, 14, 19};

// A Pokémon's name in the game's character codes (saves.md, Party entry, C +0x00): 10 characters and kNameEnd after
// the last.
inline constexpr std::size_t kPokemonNameSlots = 11;
inline constexpr std::uint16_t kNameEnd = 0xFFFF;

// The entries of each of save section 27's groups 1 and 2.
inline constexpr std::size_t kGroupEntries = 4;
// An entry of save section 27's groups 1 and 2 (script-commands/500-599.md, Commands 566 and 568).
struct Record {
	std::uint8_t kind = 0;  // 0: empty
	std::uint8_t count = 0;
	std::array<std::uint8_t, 4> date{};  // weekday, day, month, year - 2000
	std::uint16_t value = 0;
	std::uint8_t place = 0;
	// A party member's, for kind 10 (696; value is its species): its gender, language and game, and its name.
	std::uint8_t gender = 0, language = 0, version = 0;
	std::array<std::uint16_t, kPokemonNameSlots> name{};
	// The interviewer's answer, for group 1's entries 567 writes (script-commands/500-599.md, Command 567).
	std::uint16_t answer = 0;

	bool operator==(const Record &) const = default;
};

// 188's colours: white, and keep the last fade's colour; any other is black (script-commands/100-199.md, Command 188).
inline constexpr std::uint16_t kFadeWhite = 0x7FFF, kFadeKeepColour = 0xFFFF;
// 188's kinds: to the colour, and back from it; the Contest Hall's wedge, which closes over the picture and is played
// as a fade out (script-commands/100-199.md, Command 188).
inline constexpr std::uint16_t kFadeOut = 0, kFadeIn = 1, kFadeWedgeOut = 20;

struct Fade {
	bool in = false;  // from the colour back to the picture; else to the colour
	bool white = false;  // else black
	std::uint16_t steps = 1;
	std::uint16_t stepFrames = 1;
	std::uint32_t elapsed = 0;  // frames since 188, up to `fadeFrames`
	bool operator==(const Fade &) const = default;
};
// 571 lets the script go on this many frames after it, and this many more for each ball.
inline constexpr std::uint16_t kHealMachineFrames = 180, kHealMachineBallFrames = 34;
// 571's balls on the healing machine (script-commands/200-299.md, A Pokémon Center's commands), for whoever draws them:
// the balls and the frames since 571. Ball n shows, with kHealBallSound, at kHealBallFrom + kHealMachineBallFrames n;
// kHealGlowAfter frames after the last one the balls' and the monitor's animations start, a frame of them every
// kLeagueGlowStep. The balls stay until the script goes on.
inline constexpr std::uint16_t kHealBallFrom = 4, kHealBallSound = 0x5FE, kHealGlowAfter = 32;
inline constexpr std::uint8_t kHealBalls = 6;  // the machine's places
struct HealMachine {
	std::uint8_t balls = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const HealMachine &) const = default;
};
constexpr std::uint16_t healMachineFrames(std::uint8_t balls) {
	return static_cast<std::uint16_t>(kHealMachineFrames + kHealMachineBallFrames * balls);
}
constexpr std::uint8_t healBallsShown(const HealMachine &m) {
	if (m.elapsed < kHealBallFrom) {
		return 0;
	}
	return static_cast<std::uint8_t>(std::min<int>({m.balls, kHealBalls, (m.elapsed - kHealBallFrom) / kHealMachineBallFrames + 1}));
}
// The frames since the animations started; none before.
constexpr std::optional<std::uint16_t> healGlowFrame(const HealMachine &m) {
	const int from = kHealBallFrom + kHealMachineBallFrames * (m.balls - 1) + kHealGlowAfter;
	return m.balls == 0 || m.elapsed < from ? std::nullopt : std::optional(static_cast<std::uint16_t>(m.elapsed - from));
}
// 189 lets the script go on this many frames after the fade's last step.
inline constexpr std::uint32_t kFadeTail = 3;
// The frames from 188 until 189 lets the script go on.
inline constexpr std::uint32_t fadeFrames(const Fade &f) { return 2u * f.steps * f.stepFrames + kFadeTail; }

// The game's sound players (the archive's players 0-7) and their clock (docs/re/sound.md, Length).
inline constexpr std::size_t kSoundPlayers = 8;
inline constexpr std::uint8_t kJinglePlayer = 2, kCryPlayer = 0, kMusicOverPlayer = 7;
// A sequence's first update comes this many updates after the frame that asks for it.
inline constexpr std::uint32_t kSoundStartUpdates = 2;
// Updates left for a sequence that never ends.
inline constexpr std::uint32_t kEndless = 0xFFFFFFFF;
// 75 and 79 let the script go on this many frames after the frame the player goes quiet, or after themselves when it
// already is; 79 then 2 frames more for each count of 78's countdown.
inline constexpr std::uint32_t kSoundTail = 2, kQuietSoundFrames = 3;
inline constexpr std::uint8_t kJingleCountdown = 15;
inline constexpr std::uint32_t kJingleCountFrames = 2;
// A party's slots.
inline constexpr std::uint16_t kPartySlots = 6;

// The current music's volume fade (script-commands/000-099.md, Command 84): from and to (0-127), over `ticks` sound
// ticks, every other frame, `left` of them still to come.
struct VolumeFade {
	std::uint8_t from = 127;
	std::uint8_t to = 127;
	std::uint16_t ticks = 0;
	std::uint16_t left = 0;
	bool operator==(const VolumeFade &) const = default;
};
inline constexpr std::uint8_t fullVolume = 127;
inline constexpr std::size_t kSpecialSlotSize = 0x24;
// The Fashion Case (script-commands/400-499.md, Commands 466, 467, 469 and 470): by accessory id below `kAccessoryIds`,
// a count up to `kAccessoryMax` for ids below `kCountedAccessoryIds` and 0 or 1 (owned) for the rest; and by backdrop
// id the order it was got in, or `kBackdropNotOwned`.
inline constexpr std::size_t kCountedAccessoryIds = 61, kAccessoryIds = 100, kBackdropCount = 18;
inline constexpr std::uint8_t kAccessoryMax = 9, kOwnedAccessoryMax = 1, kBackdropNotOwned = 0x12;
// The most of accessory `id` the case holds.
constexpr std::uint8_t accessoryCap(std::size_t id) {
	return id < kCountedAccessoryIds ? kAccessoryMax : kOwnedAccessoryMax;
}
// The trainer score's cap (script-commands/600-699.md, Command 608).
inline constexpr std::uint32_t kScoreMax = 99'999'999;
// A timed run of 595 (script-commands/500-599.md, Command 595): its flag, the score event its end adds, and the seconds
// past which its bonus is 0. Seconds are whole: frames x kCyclesAFrame / kArm9Clock, as the game's tick count gives
// them.
inline constexpr std::uint16_t kTimedRunFlag = 0x979, kTimedRunEvent = 17;
inline constexpr std::uint16_t kTimedRunSeconds = 1000, kTimeBonusPerSecond = 2;
inline constexpr std::uint64_t kCyclesAFrame = 560'190, kArm9Clock = 33'513'982;
// The marks 624 writes into variables kFirstMarkVariable + V, V 0-3 (script-commands/600-699.md, Command 624; the
// ARM9's table at 0x020EFA74).
inline constexpr std::uint16_t kFirstMarkVariable = 0x4036;
inline constexpr std::array<std::uint16_t, 4> kEventMarks{520, 553, 786, 4136};
// The game record that holds the trainer score; ScriptState keeps it in `score`, and a save stores it here.
inline constexpr std::size_t kScoreRecord = 1;
// The game records (trainer-card.md, Records; script-commands/400-499.md, Command 485): ids below kWideRecords are u32,
// the rest u16, and each stops at one of two caps by a flag in the ARM9 code (`recordCaps`).
inline constexpr std::size_t kRecordCount = 0x94, kWideRecords = 0x47;
// The weather effects the field can draw, 0 to this less 1 (script-commands/700-799.md, Command 717).
inline constexpr std::uint8_t kWeatherEffects = 0x1F;
// Two saved flags the scripts read and set (script-commands/300-399.md, Commands 352, 353 and 354; Commands 358 and
// 359), by the explainer's reading (`likely`): kCompanionFlag is set while a partner trainer walks with the player, and
// kFameFlag once the player has entered the Hall of Fame (sim::field and sim::card name them the same). 355, 356 and
// 357 read, set and clear kStepMarkFlag, which by the explainer's reading (`likely`) each completed step clears and
// nothing reads.
inline constexpr std::uint16_t kCompanionFlag = 0x961, kFameFlag = 0x964, kStepMarkFlag = 0x965;
// The trainers who saw the player that ScriptState::sightings holds (script-commands/100-199.md, Commands 182-185).
inline constexpr std::size_t kSightSlots = 2;
// How the trainers who saw the player battle: one alone, the two people of one double trainer, or two trainers.
enum class SightKind : std::uint8_t { One, Double, Two };
inline constexpr std::uint8_t kLastSightKind = static_cast<std::uint8_t>(SightKind::Two);
// The Pastoria Gym's water levels, 0 to this less 1, and the level 367 sets (script-commands/300-399.md, Command 367).
inline constexpr std::uint8_t kWaterLevels = 3, kStartingWaterLevel = 1;
// The Great Marsh tram's stops (script-commands/500-599.md, Commands 526 and 528): 0 to 2, and the stop 526 sets it at.
inline constexpr std::uint8_t kTramStops = 3, kStartingTramStop = 2;
// A ride 527 asks for (script-commands/500-599.md, Command 527): the tram goes from one stop to the next, by itself or
// with the player aboard (stepTram).
struct TramRide {
	std::uint8_t from = 0, to = 0;
	bool aboard = false;
	std::uint16_t elapsed = 0;  // frames since 527, under tramRideFrames
	bool operator==(const TramRide &) const = default;
};
// A trip 573 asks the field for (script-commands/500-599.md, Command 573): its kind, 0-3, then where it leaves the
// player: a zone, a tile and a facing. Kinds 2 and 3 move a prop of the zone with the player; 0 and 1 move none.
inline constexpr std::uint8_t kSailKinds = 4;
struct Sail {
	std::uint8_t kind = 0, facing = 0;
	std::uint16_t zone = 0, x = 0, z = 0;
	bool operator==(const Sail &) const = default;
};
// Kind 3's ship, a prop of model 0x22, and where 573 finds it: on a tile 1 to 3 east of the player's and up to 2 north
// or south (Command 573; seen in zone 33 only).
inline constexpr std::uint8_t kSailShip = 3;
inline constexpr std::array<std::uint32_t, 1> kShipModels{0x22};
inline constexpr std::array<std::int32_t, 2> kShipAreaX{1, 3}, kShipAreaZ{-2, 2};
// Asked by 808 (script-commands/800-899.md, Command 808): how each Giratina in the party takes its form, by its held
// item (form 1 with item kFormItem, else 0) or form 1 whatever it holds.
enum class GiratinaForms : std::uint8_t { ByItem, Other };
inline constexpr std::uint8_t kLastGiratinaForms = static_cast<std::uint8_t>(GiratinaForms::Other);
inline constexpr std::uint16_t kGiratina = 487, kFormItem = 112;
// The species 811 looks for in the party (script-commands/800-899.md, Command 811).
inline constexpr std::uint16_t kEventSpecies = 486;
// The walkways of zones 154-156 (script-commands/300-399.md, Commands 373 and 374): the room 373 names, 0 to 2, and the
// walkways' rotation, a quarter turn a step, 0 to 3. 374 turns them by a kind of turn (a quarter on, a quarter back,
// a half) with sound kWalkwayTurnSound, and its script waits while the turn lasts: kQuarterTurnFrames, or
// kHalfTurnFrames for the half turn.
inline constexpr std::uint8_t kWalkwayRooms = 3, kRotations = 4, kWalkwayTurns = 3, kHalfTurn = 2;
inline constexpr std::uint16_t kQuarterTurnFrames = 34, kHalfTurnFrames = 66, kWalkwayTurnSound = 0x63F;
inline constexpr std::uint16_t walkwayTurnFrames(std::uint8_t kind) {
	return kind == kHalfTurn ? kHalfTurnFrames : kQuarterTurnFrames;
}
// A turn 374 started: its kind and the frames since, for whoever draws the walkways; gone once its frames are over.
struct WalkwayTurn {
	std::uint8_t kind = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const WalkwayTurn &) const = default;
};
struct Walkways {
	std::uint8_t room = 0, rotation = 0;
	std::optional<WalkwayTurn> turn = {};
	bool operator==(const Walkways &) const = default;
};
// The Pastoria Gym's switches' models, by the level each sets (script-commands/300-399.md, Command 368).
inline constexpr std::array<std::uint32_t, kWaterLevels> kWaterSwitches{0xF1, 0xF0, 0xEF};
// The moving water's sound, and the frames from 368 to its start and from its stop to the script's next command.
inline constexpr std::uint16_t kWaterSound = 1626, kWaterSoundMargin = 2;
// What a press of a switch does over the frames since it (tools/harness/field_water_move.py): the switches turn
// for kWaterSwitchFrames, then the water moves kWaterStep every kWaterStepFrames from level `from`'s height to the new
// level's, kWaterRise apart, and is there kWaterEndFrames before the end.
struct WaterMove {
	std::uint8_t from = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const WaterMove &) const = default;
};
inline constexpr std::uint16_t kWaterSwitchFrames = 30, kWaterStepFrames = 2, kWaterEndFrames = 2;
inline constexpr std::int32_t kWaterRise = 0x20000, kWaterStep = 0x1000;
// The steps of a move: at its level already, the water goes one out and back, but none at the middle level.
constexpr std::uint16_t waterSteps(std::uint8_t from, std::uint8_t to) {
	constexpr std::uint8_t kMiddleLevel = 1;
	const int apart = from < to ? to - from : from - to;
	return static_cast<std::uint16_t>(apart != 0 ? apart * (kWaterRise / kWaterStep) : to != kMiddleLevel ? 1 : 0);
}
constexpr std::uint16_t waterMoveFrames(std::uint8_t from, std::uint8_t to) {
	const std::uint16_t steps = waterSteps(from, to);
	return static_cast<std::uint16_t>(kWaterSwitchFrames + (steps != 0 ? steps * kWaterStepFrames + kWaterEndFrames : 0));
}
// The water's height, in 65536ths of a tile, at level `level` or on its way there.
constexpr std::int32_t waterHeight(std::uint8_t level, const std::optional<WaterMove> &move) {
	const std::int32_t to = level * kWaterRise;
	if (!move || move->from == level) {
		return to;
	}
	const std::int32_t from = move->from * kWaterRise;
	const std::int32_t steps = move->elapsed < kWaterSwitchFrames ? 0 : (move->elapsed - kWaterSwitchFrames) / kWaterStepFrames + 1;
	return from < to ? std::min(from + steps * kWaterStep, to) : std::max(from - steps * kWaterStep, to);
}
// The rows of the game's lift table (script-commands/600-699.md, Commands 603 and 604) and a lift's floors.
inline constexpr std::uint8_t kLiftRows = 9, kLiftFloors = 2;
// The lifts of 603 and 604 (script-commands/600-699.md, Commands 603 and 604), a row of the game's table each: the
// zone, the arrival z that puts the lift at floor 0, its height at each floor in whole units, and whether it is the
// League's, which goes up only and twice as fast.
struct LiftRow {
	std::uint16_t zone, belowZ;
	std::array<std::uint16_t, kLiftFloors> height;
	bool league;
};
inline constexpr std::array<LiftRow, kLiftRows> kLifts{{{291, 26, {16, 144}, false},
														{293, 48, {16, 144}, false},
														{294, 15, {16, 144}, false},
														{176, 15, {0, 160}, true},
														{178, 15, {0, 80}, true},
														{180, 15, {0, 80}, true},
														{182, 15, {0, 80}, true},
														{184, 23, {0, 80}, true},
														{185, 18, {0, 240}, true}}};
inline constexpr std::uint32_t kWideCap = 999'999, kWideLargerCap = 999'999'999, kNarrowCap = 9'999,
							   kNarrowLargerCap = 65'535;
// The volume now, on a straight line from `from` to `to` (O72).
[[nodiscard]] constexpr std::uint8_t volumeNow(const VolumeFade &f) {
	if (f.left == 0 || f.ticks == 0) {
		return f.to;
	}
	return static_cast<std::uint8_t>(f.to + (f.from - f.to) * f.left / f.ticks);
}

// A change a script made to the bag: 123 gives `n` of the item, 124 takes them (script-commands/100-199.md, Commands
// 123 and 124).
struct ItemChange {
	std::uint16_t item = 0;
	std::uint16_t n = 0;
	bool take = false;
	bool operator==(const ItemChange &) const = default;
};

// A change a script made to the seal case: 148 gives `n` of seal `seal` (1-80), or takes them when `n` is below 0
// (script-commands/100-199.md, Command 148). kSealKinds is how many seal ids there are.
inline constexpr std::size_t kSealKinds = 80;
struct SealChange {
	std::uint8_t seal = 0;
	std::int16_t n = 0;
	bool operator==(const SealChange &) const = default;
};

// A trainer battle asked for by 229, 239 or 672: trainer numbers, 0 for none. The game's setup takes the battle's kind
// from them (one enemy, the same enemy twice, two enemies, with a partner; game-scripts.md). How a battle ended
// (script-commands/200-299.md, Commands 236 and 237): 4 after a catch and 5 after running, by engine-core's
// tools/harness/view_battle_caught.py.
namespace battleEnd {
inline constexpr std::uint32_t kWon = 1, kLost = 2, kDraw = 3, kCaught = 4, kRan = 5;
}

// The trainer 239 battles, the first of the archive.
inline constexpr std::uint16_t kFirstTrainer = 1;

// Giratina's Origin form, which 793 gives its foe.
inline constexpr std::uint8_t kOriginForm = 1;

struct BattleRequest {
	std::uint16_t enemy1 = 0;
	std::uint16_t partner = 0;
	std::uint16_t enemy2 = 0;
	// 701's wild Pokémon (script-commands/700-799.md, Command 701), with no trainer: its species and level; 0 for a
	// trainer battle.
	std::uint16_t wildSpecies = 0;
	std::uint8_t wildLevel = 0;
	// The wild foe's form: 0, or kOriginForm for 793's Giratina (script-commands/700-799.md, Command 793).
	std::uint8_t wildForm = 0;
	bool operator==(const BattleRequest &) const = default;
};

// A message asked for by command 44: message `index` of bank `bank` (a member of pl_msg.narc).
// The bank of pl_msg.narc that holds the trainers' lines (command 230).
inline constexpr std::uint16_t kTrainerBank = 0x269;

// A message's own word set, in place of the script's buffers (script-commands/500-599.md, Command 511): word 0 a
// number, then a species's name in each word after it.
inline constexpr std::size_t kOwnSpeciesWords = 18;
struct OwnWords {
	std::uint16_t number = 0;
	std::vector<std::uint16_t> species;  // at most kOwnSpeciesWords
	bool operator==(const OwnWords &) const = default;
};

// The entry of a message with no text: a trainer without a line of the kind asked for (230).
inline constexpr std::uint16_t kNoLine = 0xFFFF;
struct Message {
	std::uint16_t bank = 0;
	std::uint16_t index = 0;  // or kNoLine
	// 621 prints it in other glyphs, read off the screen as the Unown's (script-commands/600-699.md, Command 621).
	bool otherGlyphs = false;
	// 43 prints it whole at once, and the script goes on without waiting (script-commands/000-099.md, Command 43).
	bool atOnce = false;
	// 46's: a press does not hurry its printing, though it still turns its pages (script-commands/000-099.md,
	// Command 46).
	bool unhurried = false;
	std::optional<OwnWords> ownWords = {};
	bool operator==(const Message &) const = default;
};

// What a message buffer holds, for the box to put into the message's text (commands 205-207).
enum class Text : std::uint8_t {
	None = 0,
	PlayerName = 1,  // 205
	RivalName = 2,  // 206: the save's other name (saves.md)
	ItemName = 3,  // 209: the item's name, message bank 392, entry the buffer's value
	ItemWithArticle = 4,  // 828: the item's name after "a" or "an", message bank 393, entry the buffer's value
	MachineMove = 5,  // 211: the name of the move the TM or HM item (the buffer's value) teaches, message bank 647
	PocketName = 6,  // 210: the name of bag pocket 0-7 (the buffer's value), message bank 396
	OtherName = 7,  // 207: the other character's name, message bank 553, entry the buffer's value
	SpeciesName = 8,  // 220: a species' name, message bank 412, entry the species (the buffer's value)
	Number = 9,  // 213: the buffer's value in decimal digits, the font's digit codes, with no leading zeros
	MemberName = 10,  // 214: the nickname of the party member in slot `the buffer's value`
	ClassWithArticle = 11,  // 217, 340, 836: a trainer class's name after "a" or "an", message bank 620
	AccessoryName = 12,  // 609: an accessory's name, message bank 386, entry the buffer's value
	AppName = 13,  // 215: message bank 457, entry the buffer's value (a Pokétch app's name: guess)
	FloorName = 14,  // 839: a floor's name, message bank 361, entry the buffer's value (121 or 116-120)
	AccessoryWithArticle = 15,  // 835: an accessory's name after "a" or "an", message bank 387, entry the value
	PaddedNumber = 16,  // 757: the buffer's `BufferNumber`, its digits padded to its count
	BackdropName = 17,  // 627: a dress-up backdrop's name, message bank 388, entry the buffer's value
	TrendyWord = 18,  // 637: a trendy word, message bank 444, entry the buffer's value
	BoxMemberName = 19,  // 593: a PC box slot's nickname, the buffer's value its index (box × 30 + slot)
	GroupName = 20,  // 541's mode 2: a group record's group name, the buffer's value the record
	GroupLeader = 21,  // 541's mode 3: a group record's leader's name, the buffer's value the record
	GoodsWithArticle = 22,  // 830: an Underground goods' name with its article, message bank 627, entry the value
	GoodsName = 23,  // 223: an Underground goods' name, message bank 626, entry the buffer's value
	ItemPlural = 24,  // 829: an item's name in the plural, message bank 394, entry the buffer's value
	TrapName = 25,  // 224: an Underground trap's name, message bank 630, entry the buffer's value
	TreasureName = 26,  // 225: an Underground sphere's or treasure's name, message bank 628, entry the buffer's value
	ColouredSpeciesName = 27,  // 834: a species' name in a colour, message bank 413, entry the species
	// 380, 691 and 837: an entry of message bank 202, 12 or 13, the buffer's value (what the banks name is not known).
	Bank202Entry = 28,
	Bank12Entry = 29,
	Bank13Entry = 30,
	PlaceName = 31,  // 226: the name of a zone's place, message bank 433, entry the place of the zone (the buffer's value)
	RibbonName = 32,  // 562: a ribbon's name, message bank 535, entry the ribbon table's + 8 for the ribbon (the value)
	PhraseWord = 33,  // 581: a phrase word's text (script::phraseWordEntry), nothing for kNoPhraseWord
	MoveName = 34,  // 212: a move's name, message bank 647, entry the move (the buffer's value)
	Bank624Entry = 35,  // 765: an entry of message bank 624, the buffer's value
	TrainerName = 36,  // 755: a trainer's name, message bank 618, entry the trainer (the buffer's value)
	BerryName = 37,  // 379: a berry's name, message bank 424, entry the berry (item - 149, the buffer's value)
	DayCareName = 38,  // 365, 426, 430, 444: the nickname of the Pokémon in Day Care slot `the buffer's value`
	DayCareTrainer = 39,  // 365: its original trainer's name
	ContestWord = 40,  // 258 and 259: a contest's rank or category name, message bank 204, entry the buffer's value
	ContestName = 41,  // 253 and 254: a computer entrant's or its Pokémon's name, message bank 205, entry the value
	StoneWordText = 42,  // 626: the stone's word (ScriptState::stoneWord)
	FacilityTrainerName = 43,  // a Frontier scene's: a facility's trainer's name, message bank 21, entry the trainer
	Letters = 44,  // 431: a name's letters as the command copied them (ScriptState::bufferLetters)
};
inline constexpr Text kLastText = Text::Letters;
inline constexpr std::size_t kMostLetters = 10;  // a nickname's letters, its end not counted
inline constexpr std::uint16_t kTrainerNames = 928;  // bank 618's entries
inline constexpr std::uint16_t kBank624Entries = 18;
inline constexpr std::uint16_t kNoPhraseWord = 0xFFFF;  // 581's empty word
// How 757 fills a number's place to its count of digits (script-commands/700-799.md, Command 757): with nothing, with
// the font's space or with its '0'.
enum class NumberPad : std::uint8_t { None, Spaces, Zeros };
inline constexpr NumberPad kLastNumberPad = NumberPad::Zeros;
// A number 757 put in a message buffer: the value, at most `digits` decimal digits, padded before them by `pad`.
struct BufferNumber {
	std::uint32_t value = 0;
	std::uint8_t digits = 0;
	NumberPad pad = NumberPad::None;
	bool operator==(const BufferNumber &) const = default;
};
inline constexpr std::uint16_t itemNameBank = 392, itemWithArticleBank = 393, pocketNameBank = 396, moveNameBank = 647,
							   otherNameBank = 553, speciesNameBank = 412, colouredSpeciesNameBank = 413,
							   classWithArticleBank = 620, accessoryNameBank = 386, appNameBank = 457,
							   floorNameBank = 361, accessoryWithArticleBank = 387, backdropNameBank = 388,
							   trendyWordBank = 444, goodsWithArticleBank = 627,
							   goodsNameBank = 626, itemPluralBank = 394, trapNameBank = 630, treasureNameBank = 628,
							   bank202 = 202, bank12 = 12, bank13 = 13, placeNameBank = 433, ribbonNameBank = 535,
							   bank624 = 624, trainerNameBank = 618, berryNameBank = 424,
							   contestWordBank = 204, contestNameBank = 205, facilityTrainerNameBank = 21;
// The message bank whose entry, the buffer's value, a buffer of `kind` names; none for the kinds built otherwise.
[[nodiscard]] constexpr std::optional<std::uint16_t> textBank(Text kind) {
	switch (kind) {
	case Text::ItemName: return itemNameBank;
	case Text::ItemWithArticle: return itemWithArticleBank;
	case Text::PocketName: return pocketNameBank;
	case Text::OtherName: return otherNameBank;
	case Text::SpeciesName: return speciesNameBank;
	case Text::ColouredSpeciesName: return colouredSpeciesNameBank;
	case Text::MachineMove: return moveNameBank;
	case Text::MoveName: return moveNameBank;
	case Text::ClassWithArticle: return classWithArticleBank;
	case Text::AccessoryName: return accessoryNameBank;
	case Text::AppName: return appNameBank;
	case Text::FloorName: return floorNameBank;
	case Text::AccessoryWithArticle: return accessoryWithArticleBank;
	case Text::BackdropName: return backdropNameBank;
	case Text::TrendyWord: return trendyWordBank;
	case Text::GoodsWithArticle: return goodsWithArticleBank;
	case Text::GoodsName: return goodsNameBank;
	case Text::TrapName: return trapNameBank;
	case Text::Bank202Entry: return bank202;
	case Text::Bank12Entry: return bank12;
	case Text::Bank13Entry: return bank13;
	case Text::Bank624Entry: return bank624;
	case Text::TrainerName: return trainerNameBank;
	case Text::BerryName: return berryNameBank;
	case Text::ContestWord: return contestWordBank;
	case Text::ContestName: return contestNameBank;
	case Text::FacilityTrainerName: return facilityTrainerNameBank;
	case Text::PlaceName: return placeNameBank;
	case Text::RibbonName: return ribbonNameBank;
	case Text::TreasureName: return treasureNameBank;
	case Text::ItemPlural: return itemPluralBank;
	default: return std::nullopt;
	}
}
// The scripts name buffers 0-4; the game's own count is not known.
inline constexpr std::size_t bufferCount = 8;

// One entry of a movement list (command 94): an action and how many times it repeats.
struct MoveStep {
	std::uint16_t action = 0;
	std::uint16_t count = 0;
	bool operator==(const MoveStep &) const = default;
};

// A movement list for the field to play on an object: a person by local id, or the player (255).
struct MoveRequest {
	std::uint16_t object = 0;
	std::vector<MoveStep> steps;
	bool operator==(const MoveRequest &) const = default;
};

// What a comparison left for jump-if and call-if: the first value against the second.
enum class Compare : std::uint8_t { Less = 0, Equal = 1, Greater = 2 };

struct Context {
	std::uint16_t file = 0;  // member of scr_seq.narc
	std::uint16_t messages = 0;  // member of pl_msg.narc
	std::uint16_t entry = 0;
	std::uint32_t position = 0;  // of the next command, in the file
	std::vector<std::uint32_t> stack;  // return positions, at most kCallDepth
	Compare compare = Compare::Less;
	std::uint16_t wait = 0;  // frames before this context runs again
	Until until = Until::Frames;  // and then what it waits for
	std::uint16_t answer = 0;  // the variable a Leave, Page or Choice wait writes, or a Count wait lowers

	bool operator==(const Context &) const = default;
};

}  // namespace pt::script
