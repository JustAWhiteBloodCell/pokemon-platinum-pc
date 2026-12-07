#pragma once

#include <cstdint>
#include <optional>

// The actions of a movement list (command 94; docs/re/game-scripts.md, Movement lists): entries of a u16 action and
// a u16 count, ended by action 0xFE. A movement is done 2 frames after its 94 plus its repeats; how those 2 split
// around the actions is not known (O40).
namespace pt::script {

inline constexpr std::uint16_t movementEnd = 0xFE;
inline constexpr std::uint16_t movementActions = 0x9A;  // the game's bound on actions
inline constexpr std::uint16_t movementLead = 1, movementTail = 1;
inline constexpr std::size_t movementMostSteps = 64;  // the longest list in the ROM has 11 entries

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

// The actions with a known meaning; none for any other.
constexpr std::optional<Action> action(std::uint16_t code) {
	const auto dir = static_cast<std::uint8_t>(code & 3);
	if (code <= 3)
		return Action{Act::Face, dir, 2};
	// Walks of one tile, from the slowest family to the fastest.
	if (code >= 4 && code <= 23)
		return Action{Act::Walk, dir, static_cast<std::uint16_t>(64 >> ((code - 4) / 4))};
	if (code >= 32 && code <= 35)
		return Action{Act::Turn, dir, 18};
	if (code >= 36 && code <= 39)
		return Action{Act::Turn, dir, 10};
	// 117-119 walk three tiles up, down and left (116 steps right facing left, which is not modelled).
	if (code >= 117 && code <= 119)
		return Action{Act::Walk, static_cast<std::uint8_t>(code - 117), 48, 3};
	// 67 and 68 rise and fall in the drawing only; 69, 70, 73 and 74 change status bits the engine does not keep (O63).
	switch (code) {
	case 60:
		return Action{Act::Wait, 0, 4};
	case 64:
		return Action{Act::Wait, 0, 32};
	case 67:
	case 68:
		return Action{Act::Wait, 0, 40};
	case 71:
		return Action{Act::LockFacing, 0, 2};
	case 72:
		return Action{Act::FreeFacing, 0, 2};
	case 70:
	case 74:
		return Action{Act::Wait, 0, 2};
	case 61:
		return Action{Act::Wait, 0, 6};
	case 66:
		return Action{Act::Wait, 0, 66};
	case 73:
		return Action{Act::Wait, 0, 2};
	case 153:
		return Action{Act::Wait, 0, 84};
	case 62:
		return Action{Act::Wait, 0, 10};
	case 63:
		return Action{Act::Wait, 0, 18};
	case 65:
		return Action{Act::Wait, 0, 34};
	case 69:
		return Action{Act::Wait, 0, 2};
	case 75:
		return Action{Act::Wait, 0, 78};
	case 100:
		return Action{Act::Wait, 0, 20};
	case 101:
		return Action{Act::Wait, 0, 18};
	case 102:
		return Action{Act::Wait, 0, 44};
	case 103:
		return Action{Act::Wait, 0, 78};
	case 104:
		return Action{Act::Wait, 0, 44};
	default:
		return std::nullopt;
	}
}

}  // namespace pt::script
