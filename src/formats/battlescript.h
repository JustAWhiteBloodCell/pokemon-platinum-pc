#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// Battle scripts (docs/re/battle-scripts.md): files of 4-byte words, each command a word below 223 and a number of
// operand words. What most commands do is not known yet; a script is kept as numbers.
namespace pt::formats::battlescript {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr std::size_t commandCount = 223;

// The three script archives, by the number the code loads them with (battle-scripts.md, Files).
enum class Kind : std::uint8_t { Move = 0, Sub = 1, Effect = 30 };

namespace command {
inline constexpr std::uint32_t loadSub = 35;   // operand 1: a Sub script; the current script is replaced
inline constexpr std::uint32_t toEffect = 36;  // the move's Effect script replaces the current one
inline constexpr std::uint32_t callSub = 60;   // operand 1: a Sub script, run before going on
inline constexpr std::uint32_t end = 222;
}  // namespace command

struct Command {
	std::uint32_t id = 0;
	std::size_t at = 0;  // word index of the command word
	std::vector<std::uint32_t> operands;
};

struct Script {
	std::vector<Command> commands;
	// Word indices that jumps in this script go to; each is a command's start or the end of the file.
	std::vector<std::size_t> targets;
};

// Words of the command whose words start at `words[at]`, the command word included; an error names what is wrong.
Result<std::size_t> commandWords(const std::vector<std::uint32_t> &words, std::size_t at);
// The operands of a command that are jump offsets: words from the end of the command, signed (1-based).
std::vector<std::size_t> jumpOperands(std::uint32_t id);

// Reads one script file: every word must be part of a command, and every jump must land on a command or the end.
[[nodiscard]] Result<Script> read(Bytes file);

}  // namespace pt::formats::battlescript
