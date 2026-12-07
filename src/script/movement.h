#pragma once

#include <cstdint>
#include <optional>

// The actions of a movement list (command 94; docs/re/game-scripts.md, Commands 94 and 95). The list is entries of a
// u16 action and a u16 count, ended by action 0xFE. Each repeat of an action takes a fixed number of frames, measured
// in the harness (tools/harness/script_movement.py). A movement is counted done 2 frames after the frame of its 94
// plus its repeats; the split of those 2 frames, here one before the first action and one after the last, is not
// measured.
namespace pt::script {

inline constexpr std::uint16_t movementEnd = 0xFE;
inline constexpr std::uint16_t movementActions = 0x9A;  // actions at or above this are not ones (the explainer's pointer, likely; not run)
inline constexpr std::uint16_t movementLead = 1, movementTail = 1;
inline constexpr std::size_t movementMostSteps = 64;  // the longest list in the ROM has 11 entries

enum class Act : std::uint8_t {
	Face = 0,  // turn to the direction at once
	Walk = 1,  // walk `tiles` tiles in the direction, facing it, over the repeat's frames
	Turn = 2,  // face the direction for the repeat's frames, not moving (a step in place, a guess)
	Wait = 3,  // nothing seen in the object's record (what each shows is not known)
};

struct Action {
	Act act = Act::Wait;
	std::uint8_t direction = 0;  // 0 up, 1 down, 2 left, 3 right, as Facing
	std::uint16_t frames = 0;    // a repeat's length
	std::uint8_t tiles = 1;      // for a walk
};

// The actions measured so far (confirmed: game-scripts.md); none for any other.
constexpr std::optional<Action> action(std::uint16_t code) {
	const auto dir = static_cast<std::uint8_t>(code & 3);
	if (code <= 3)
		return Action{Act::Face, dir, 2};
	if (code >= 12 && code <= 15)
		return Action{Act::Walk, dir, 16};
	if (code >= 16 && code <= 19)
		return Action{Act::Walk, dir, 8};
	if (code >= 32 && code <= 35)
		return Action{Act::Turn, dir, 18};
	if (code >= 36 && code <= 39)
		return Action{Act::Turn, dir, 10};
	// 117-119 walk three tiles up, down and left (116 steps right facing left, which is not modelled).
	if (code >= 117 && code <= 119)
		return Action{Act::Walk, static_cast<std::uint8_t>(code - 117), 48, 3};
	switch (code) {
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
	default:
		return std::nullopt;
	}
}

}  // namespace pt::script
