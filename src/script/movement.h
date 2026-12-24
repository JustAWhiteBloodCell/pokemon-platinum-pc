#pragma once

#include <array>
#include <cstdint>
#include <optional>

// The actions of a movement list (command 94; docs/re/game-scripts.md, Movement lists): entries of a u16 action and
// a u16 count, ended by action 0xFE. A movement is done 2 frames after its 94 plus its repeats; how those 2 split
// around the actions is not known (O40).
namespace pt::script {

inline constexpr std::uint16_t kMovementEnd = 0xFE;
inline constexpr std::uint16_t kMovementActions = 0x9A;  // the game's bound on actions
inline constexpr std::uint16_t kMovementLead = 1, kMovementTail = 1;
inline constexpr std::size_t kMovementMostSteps = 64;  // the longest list in the ROM has 11 entries

enum class Act : std::uint8_t {
	Face = 0,  // turn to the direction at once
	Walk = 1,  // walk `tiles` tiles in the direction, facing it, over the repeat's frames
	Turn = 2,  // face the direction for the repeat's frames, not moving
	Wait = 3,  // no change to the object's record
	LockFacing = 4,  // later faces, walks and turns keep the facing, until FreeFacing
	FreeFacing = 5,
};

struct Action {
	Act act = Act::Wait;
	std::uint8_t direction = 0;  // 0 up, 1 down, 2 left, 3 right, as Facing
	std::uint16_t frames = 0;    // a repeat's length
	std::uint8_t tiles = 1;      // for a walk
};

// The action codes by family (game-scripts.md, Movement lists): each family's four codes face up, down, left and
// right in turn.
inline constexpr std::uint16_t kFaceLast = 3, kWalkFirst = 4, kWalkLast = 23, kSlowestTurnFirst = 24,
							   kSlowestTurnLast = 27, kSlowerTurnFirst = 28, kSlowerTurnLast = 31, kSlowTurnFirst = 32, kSlowTurnLast = 35,
							   kFastTurnFirst = 36, kFastTurnLast = 39, kFastestTurnFirst = 40, kFastestTurnLast = 43,
							   kLongWalkFirst = 117, kLongWalkLast = 119;
inline constexpr std::uint16_t kDirectionMask = 3, kFamilyCodes = 4;
// The frames each family's repeat takes: a face; a walk of the slowest family, halved by each family after it; the
// turns; the three-tile walks.
inline constexpr std::uint16_t kFaceFrames = 2, kSlowestWalkFrames = 64, kSlowestTurnFrames = 66, kSlowerTurnFrames = 34,
							   kSlowTurnFrames = 18, kFastTurnFrames = 10,
							   kFastestTurnFrames = 6, kLongWalkFrames = 48;
inline constexpr std::uint8_t kLongWalkTiles = 3;

struct CodedAction {
	std::uint16_t code = 0;
	Action action;
};
// The codes outside the families. 67 and 68 rise and fall in the drawing only; 69, 70, 73 and 74 change status bits
// the engine does not keep (O63).
inline constexpr std::array<CodedAction, 22> kOtherActions{{
	{60, {Act::Wait, 0, 4}},
	{61, {Act::Wait, 0, 6}},
	{62, {Act::Wait, 0, 10}},
	{63, {Act::Wait, 0, 18}},
	{64, {Act::Wait, 0, 32}},
	{65, {Act::Wait, 0, 34}},
	{66, {Act::Wait, 0, 66}},
	{67, {Act::Wait, 0, 40}},
	{68, {Act::Wait, 0, 40}},
	{69, {Act::Wait, 0, 2}},
	{70, {Act::Wait, 0, 2}},
	{71, {Act::LockFacing, 0, 2}},
	{72, {Act::FreeFacing, 0, 2}},
	{73, {Act::Wait, 0, 2}},
	{74, {Act::Wait, 0, 2}},
	{75, {Act::Wait, 0, 78}},
	{100, {Act::Wait, 0, 20}},
	{101, {Act::Wait, 0, 18}},
	{102, {Act::Wait, 0, 44}},
	{103, {Act::Wait, 0, 78}},
	{104, {Act::Wait, 0, 44}},
	{153, {Act::Wait, 0, 84}},
}};

// The actions with a known meaning; none for any other.
constexpr std::optional<Action> action(std::uint16_t code) {
	const auto dir = static_cast<std::uint8_t>(code & kDirectionMask);
	const auto within = [code](std::uint16_t first, std::uint16_t last) { return code >= first && code <= last; };
	if (code <= kFaceLast)
		return Action{Act::Face, dir, kFaceFrames};
	if (within(kWalkFirst, kWalkLast))
		return Action{Act::Walk, dir, static_cast<std::uint16_t>(kSlowestWalkFrames >> ((code - kWalkFirst) / kFamilyCodes))};
	if (within(kSlowestTurnFirst, kSlowestTurnLast))
		return Action{Act::Turn, dir, kSlowestTurnFrames};
	if (within(kSlowerTurnFirst, kSlowerTurnLast))
		return Action{Act::Turn, dir, kSlowerTurnFrames};
	if (within(kSlowTurnFirst, kSlowTurnLast))
		return Action{Act::Turn, dir, kSlowTurnFrames};
	if (within(kFastTurnFirst, kFastTurnLast))
		return Action{Act::Turn, dir, kFastTurnFrames};
	if (within(kFastestTurnFirst, kFastestTurnLast))
		return Action{Act::Turn, dir, kFastestTurnFrames};
	// Up, down and left (116 steps right facing left, which is not modelled).
	if (within(kLongWalkFirst, kLongWalkLast))
		return Action{Act::Walk, static_cast<std::uint8_t>(code - kLongWalkFirst), kLongWalkFrames, kLongWalkTiles};
	for (const CodedAction &c : kOtherActions) {
		if (c.code == code)
			return c.action;
	}
	return std::nullopt;
}

}  // namespace pt::script
