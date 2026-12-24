#pragma once

#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// The move animations' scripts (docs/re/move-animations.md): what one asks to be heard, and when.
namespace pt::formats::move_animation {

using rom::Bytes;
using rom::Error;
using rom::Result;

// The archive of the scripts, one member a move.
inline constexpr const char *kArchive = "wazaeffect/we.arc";

enum class SoundKind : std::uint8_t {
	Sequence,  // a sequence starts (commands 5, 22 and 24; 25, again and again; 26, later)
	Stop,      // a sequence stops (44)
	Cry,       // the attacker's cry starts (65)
	CryWait,   // the script waits until the cry has ended (66); the frames after it count from that end
};

// How a sound's pan moves while it plays (24): by `step` toward `to` every `every` frames; `every` 0 for none.
struct Sweep {
	std::int16_t to = 0;
	std::uint16_t step = 0, every = 0;
	bool operator==(const Sweep &) const = default;
};

struct Sound {
	std::uint32_t frame = 0;  // after the script's start, counting waits of command 0 only
	SoundKind kind = SoundKind::Sequence;
	std::uint16_t number = 0;  // Sequence and Stop: the sequence
	std::uint8_t mode = 0;     // Cry: its mode
	std::int32_t pan = 0;      // Sequence and Cry: -127 (left) to 127, as the attacker's side turns it
	std::uint8_t volume = 0;   // Cry
	Sweep sweep{};             // Sequence
	bool operator==(const Sound &) const = default;
};

// Which of a two-turn move's two forms its script plays (13): the user going away or charging, or its strike.
enum class Form : std::uint8_t { First, Second };

// The sounds of a script played for an attacker on the foe's side (`foe`) or the player's, in the order they
// come. Where the script branches on the battle, the first way is taken (move-animations.md, Flow). An error for
// a command outside the table, operands or a jump outside the script, or a script that runs 65,536 commands.
[[nodiscard]] Result<std::vector<Sound>> soundsOf(Bytes script, bool foe, Form form = Form::First);

}  // namespace pt::formats::move_animation
