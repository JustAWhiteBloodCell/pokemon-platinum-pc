#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "rom/rom.h"
#include "script/state_types.h"
#include "sim/rng.h"

// Command 763's Spear Pillar scene as the simulation runs it: its states' times, its messages and cries, and the
// LCRNG draws of its three sprites (docs/re/script-commands/700-799.md, Command 763). What it shows is not here.
namespace pt::sim {

inline constexpr std::uint16_t kLegendBank = 234;  // of pl_msg.narc

// The ten places the sprites fly to, in pixels: signed 16-bit x and y pairs in overlay 100.
inline constexpr rom::CodeTable kLegendTargetTable{100, 0x478C};
inline constexpr std::size_t kLegendTargets = 10;
using LegendTargets = std::array<std::array<std::int16_t, 2>, kLegendTargets>;
[[nodiscard]] rom::Result<LegendTargets> readLegendTargets(const rom::Image &image);

// What a frame of the scene asks for.
struct LegendFrame {
	std::optional<std::uint16_t> prints;  // an entry of kLegendBank to print now
	bool closes = false;                  // the message's window closes (before `prints`)
	std::vector<std::uint16_t> cries;     // species
	bool ended = false;                   // the scene is over, and 763's script goes on
	bool operator==(const LegendFrame &) const = default;
};

// One frame of the scene. `taken`: the message out has printed its last page and A or B was pressed at it.
[[nodiscard]] LegendFrame stepLegend(script::LegendRun &run, const LegendTargets &targets, Lcg &rng, bool taken);

// A sequence the scene starts, at a pan of -127 (left) to 127 (right).
struct LegendSound {
	std::uint16_t sequence = 0;
	std::int8_t pan = 0;
	bool operator==(const LegendSound &) const = default;
};
// The sequences started by the step that led to `run`, in order.
[[nodiscard]] std::vector<LegendSound> legendSounds(const script::LegendRun &run);

// The music at a point of the scene: the field's, one of its own, or none, the one before fading out over `fade` frames.
struct LegendMusic {
	enum class Plays : std::uint8_t { Field, Own, None } plays = Plays::Field;
	std::uint16_t sequence = 0;
	std::uint16_t fade = 0;
	bool operator==(const LegendMusic &) const = default;
};
[[nodiscard]] LegendMusic legendMusic(const script::LegendRun &run);

// Whether a loaded run is one the scene can be in.
[[nodiscard]] bool legendValid(const script::LegendRun &run);

}  // namespace pt::sim
