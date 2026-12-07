#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "rom/rom.h"

// The game's own scripts (docs/re/game-scripts.md): files of entry points and commands, movement lists, level
// scripts, and how a script number picks a file. Commands are kept as numbers and operand bytes; what most of them do
// is not known yet.
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

namespace command {
inline constexpr std::size_t count = 840;
// Commands whose effect on the flow of a script is confirmed by structure (game-scripts.md, Flow).
inline constexpr std::uint16_t end = 2;  // stop the script
inline constexpr std::uint16_t jump = 22;  // 4-byte relative target
inline constexpr std::uint16_t call = 26;  // 4-byte relative target; comes back at `back`
inline constexpr std::uint16_t back = 27;  // return from a call
inline constexpr std::uint16_t jumpIf = 28;  // condition byte, 4-byte relative target
inline constexpr std::uint16_t callIf = 29;  // condition byte, 4-byte relative target
inline constexpr std::uint16_t move = 94;  // object word, 4-byte relative target: a movement list
inline constexpr std::uint16_t start = 461;  // 4-byte relative target at the end of 10 bytes: more commands
}  // namespace command

// Operand bytes of the command at `at` (the command word included in `at`, not in the count), or an error naming why
// it cannot be known: past the data, a command past the table, or no mode byte.
Result<std::size_t> operandLength(Bytes data, std::size_t at);

struct Command {
	std::uint16_t id = 0;
	std::size_t offset = 0;  // of the command word
	std::size_t length = 0;  // operand bytes
};

struct MovementStep {
	std::uint16_t action = 0, count = 0;
};

struct ScriptFile {
	std::vector<std::size_t> entries;  // offsets of entry 0, 1, ...
	std::size_t headerEnd = 0;
	std::map<std::size_t, Command> commands;  // every command reached from the entries, by offset
	std::map<std::size_t, std::vector<MovementStep>> movements;  // every list a `move` names, the end step left out
};

// Reads a script file and walks it from every entry through every jump and call. Refuses a command past the file or
// the table, a jump outside the commands, a command or list overlapping another, and a list without its end.
Result<ScriptFile> readScriptFile(Bytes data);

struct LevelScriptRow {
	std::uint16_t variable = 0, value = 0, script = 0;
};

struct LevelScripts {
	struct Entry {
		std::uint8_t type = 0;  // 1-4
		std::uint32_t value = 0;  // a script number, or for type 1 where its rows are
	};
	std::vector<Entry> entries;
	std::vector<LevelScriptRow> rows;  // the type 1 entry's table, if any
};

Result<LevelScripts> readLevelScripts(Bytes data);

struct ScriptRef {
	std::uint16_t file = 0;  // member of scr_seq.narc
	std::uint16_t messages = 0;  // member of pl_msg.narc
	std::uint16_t entry = 0;
};

// Where script `number` lives, for a zone whose own scripts and messages are `zoneFile` and `zoneMessages`.
ScriptRef resolveScript(std::uint16_t number, std::uint16_t zoneFile, std::uint16_t zoneMessages);

// The entry of the trainers' message bank (pl_msg.narc member 0x269) holding trainer `trainer`'s line of kind `kind`
// (command 230; game-scripts.md): `offsets` (trtblofs.narc's member) gives, per trainer, the byte offset of their
// first (u16 trainer, u16 kind) pair in `pairs` (trtbl.narc's member); the pairs that follow for the same trainer are
// searched, and the matching pair's index is the entry. None when the trainer has no such line; an error when the
// tables do not hold the trainer or an offset is not a pair's.
Result<std::optional<std::uint16_t>> trainerLine(Bytes offsets, Bytes pairs, std::uint16_t trainer, std::uint16_t kind);

// Variables a command operand can name: below `firstVariable` an operand is a plain number.
inline constexpr std::uint16_t firstVariable = 0x4000;
inline constexpr std::uint16_t firstTemporary = 0x8000;

}  // namespace pt::formats
