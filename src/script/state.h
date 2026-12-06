#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

// What the game's running scripts read and change (docs/design/script-runner.md): one context per running script, the
// variables and the flags. Sizes are the bounds the game's own lookups check (docs/re/game-scripts.md, `likely`).
namespace pt::script {

struct Error {
	std::string message;
	std::uint16_t command = 0;  // the command that failed, if a command did
	bool unknown = false;  // the command has no known meaning yet
};

template <class T> using Result = std::expected<T, Error>;

inline constexpr std::uint16_t firstSaved = 0x4000;
inline constexpr std::uint16_t savedCount = 288;
inline constexpr std::uint16_t firstTemporary = 0x8000;
inline constexpr std::uint16_t temporaryCount = 14;
inline constexpr std::uint16_t savedFlagCount = 2912;  // flag 0 included, which is no flag
inline constexpr std::uint16_t firstTemporaryFlag = 0x4000;
inline constexpr std::uint16_t temporaryFlagCount = 64;
inline constexpr std::size_t callDepth = 19;

// What a comparison left for jump-if and call-if: the first value against the second.
enum class Compare : std::uint8_t { Less = 0, Equal = 1, Greater = 2 };

struct Context {
	std::uint16_t file = 0;  // member of scr_seq.narc
	std::uint16_t messages = 0;  // member of pl_msg.narc
	std::uint16_t entry = 0;
	std::uint32_t position = 0;  // of the next command, in the file
	std::vector<std::uint32_t> stack;  // return positions, at most callDepth
	Compare compare = Compare::Less;
	std::uint16_t wait = 0;  // frames before this context runs again

	bool operator==(const Context &) const = default;
};

struct ScriptState {
	std::array<std::uint16_t, savedCount> saved{};
	std::array<std::uint16_t, temporaryCount> temporary{};
	std::array<std::uint8_t, savedFlagCount / 8> flags{};
	std::array<std::uint8_t, temporaryFlagCount / 8> temporaryFlags{};
	std::vector<Context> contexts;
	// Sounds the scripts asked for (command 73), in order, until whoever plays them takes them.
	std::vector<std::uint16_t> sounds;

	bool operator==(const ScriptState &) const = default;
};

// A variable by id (0x4000-0x411F saved, 0x8000-0x800D temporary); any other id is an error.
Result<std::uint16_t> variable(const ScriptState &s, std::uint16_t id);
Result<void> setVariable(ScriptState &s, std::uint16_t id, std::uint16_t value);
// An operand that may name a variable: below 0x4000 it is the number itself.
Result<std::uint16_t> value(const ScriptState &s, std::uint16_t operand);

// A flag by id (1-2911 saved, 0x4000-0x403F temporary). Flag 0 reads clear and setting it does nothing, as in the
// game; any other id is an error.
Result<bool> flag(const ScriptState &s, std::uint16_t id);
Result<void> setFlag(ScriptState &s, std::uint16_t id, bool on);

std::vector<std::uint8_t> save(const ScriptState &s);
Result<ScriptState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::script
