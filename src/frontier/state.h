#pragma once

#include <array>
#include <cstdint>
#include <vector>

// The Battle Frontier engine's state (docs/re/frontier-scripts.md, The engine): the scene 708 started, its running
// scripts, and the variables they share. Plain data, saved with the script state (ScriptState::frontier).
namespace pt::frontier {

inline constexpr std::size_t kContextCount = 8;   // scripts running at once
inline constexpr std::size_t kSceneCount = 17;    // rows of the scene table (formats::frontier::kSceneCount)
inline constexpr std::size_t kCallDepth = 20;     // calls one script may nest
inline constexpr std::size_t kLocalCount = 8;     // variables 0x8000-0x8007, a script's own
inline constexpr std::size_t kSharedCount = 8;    // variables 0x8008-0x800F, shared by the scene's scripts
inline constexpr std::size_t kExtraCount = 4;     // variables 0x8010-0x8013, a script's own
inline constexpr std::uint16_t kFirstLocal = 0x8000, kFirstShared = 0x8008, kFirstExtra = 0x8010;
inline constexpr std::uint16_t kLastVariable = 0x8013;

// The last comparison's result (commands 32 and 33), which 11 and 14 test.
enum class Compared : std::uint8_t { Less = 0, Equal = 1, Greater = 2 };

// What a waiting script waits for before it runs again; a script that yielded with nothing to wait for runs again
// the next frame.
enum class Until : std::uint8_t {
	Nothing = 0,
};

struct Context {
	std::uint32_t pc = 0;
	std::vector<std::uint32_t> calls;  // return positions, at most kCallDepth
	std::array<std::uint16_t, kLocalCount> locals{};
	std::array<std::uint16_t, kExtraCount> extras{};
	Compared compared = Compared::Equal;
	Until until = Until::Nothing;
	bool ended = false;

	bool operator==(const Context &) const = default;
};

struct State {
	std::uint8_t scene = 0;      // K, the row of the scene table
	std::uint16_t file = 0;      // its member of fr_script.narc
	std::uint16_t messages = 0;  // its message bank
	std::vector<Context> contexts;  // at most kContextCount
	std::array<std::uint16_t, kSharedCount> shared{};
	bool started = false;  // its first script is running: command 708 asks, whoever runs the engine starts it
	bool closed = false;   // command 2 closed the Frontier screen

	bool operator==(const State &) const = default;
};

}  // namespace pt::frontier
