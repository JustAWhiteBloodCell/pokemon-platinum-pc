#pragma once

#include <array>
#include <functional>

#include "formats/frontier_script.h"
#include "frontier/state.h"
#include "script/runner.h"
#include "script/state.h"

// The Battle Frontier's script engine (docs/re/frontier-scripts.md, The engine): scene K's file runs in up to eight
// scripts at once, each a command at a time with its own table of 204 commands. A script runs each frame until a
// command yields; the field's event variables are the field scripts' own.
namespace pt::frontier {

using script::Error;
using script::Result;

enum class Flow : std::uint8_t {
	Continue,  // the next command runs at once
	Yield,     // the script waits for what its `until` says, then goes on
	End,       // the script is over
};

// One command being run: its operands, read in order, and the state it may change.
class Machine {
public:
	Machine(State &state, script::ScriptState &field, rom::Bytes file, std::size_t context, std::uint16_t command,
			const script::Input *input = nullptr)
		: state_(state), field_(field), file_(file), context_(context), command_(command), input_(input) {}

	State &state() { return state_; }
	// The field scripts' state: the event variables and flags commands 61 and 62 read and write.
	script::ScriptState &field() { return field_; }
	Context &context() { return state_.contexts[context_]; }
	std::uint16_t command() const { return command_; }
	// The file being run, for the commands that read a list in it.
	rom::Bytes file() const { return file_; }
	// What the field gives the scene (the field generator's state, the sounds' lengths); none in a bare run.
	const script::Input *input() const { return input_; }

	Result<std::uint8_t> u8();
	Result<std::uint16_t> u16();
	Result<std::int32_t> s32();
	// An x operand: a number below 0x8000, the three marks 0xFD13, 0xEEEE and 0xEEEF as themselves, else a variable's
	// content (frontier-scripts.md, Variables).
	Result<std::uint16_t> value();
	// A v operand: the variable it names, refused if it names none.
	Result<std::uint16_t *> variable();

	// Moves to `relative` bytes from the current position, which must stay inside the file.
	Result<void> jump(std::int32_t relative);
	// As jump, keeping the current position to come back to; at most kCallDepth deep.
	Result<void> call(std::int32_t relative);
	Result<void> back();

private:
	State &state_;
	script::ScriptState &field_;
	rom::Bytes file_;
	std::size_t context_;
	std::uint16_t command_;
	const script::Input *input_;
};

// What each command does.
class Commands {
public:
	using Meaning = std::function<Result<Flow>(Machine &)>;

	// The meanings this module knows (commands_*.cpp).
	static Commands engine();

	void set(std::uint16_t id, Meaning meaning);
	const Meaning *find(std::uint16_t id) const;

private:
	std::array<Meaning, formats::frontier::kCommandCount> table_;
};

// Variable `id`'s place in context `c` of `state`: the script's own eight and four, or the eight the scene shares.
// None for an id that names no variable.
std::uint16_t *variableAt(State &state, Context &c, std::uint16_t id);

// Scene `scene`, whose row is `row`: its first script, entry 0 of `file`, ready to run.
Result<State> begin(std::uint8_t scene, const formats::frontier::Scene &row, rom::Bytes file);

// Starts entry `entry` of the scene's file in a new script, after the others; at most kContextCount.
Result<void> start(State &state, rom::Bytes file, std::size_t entry);

// More commands than this in one script in one frame is a script that never yields: an error, not a hang.
inline constexpr std::size_t kCommandsPerFrame = 4096;

// One frame: every script in order waits or runs until it yields or ends; ended ones are removed. The first failure
// stops the frame and is returned; its script stays, at the command that failed.
Result<void> step(State &state, script::ScriptState &field, const Commands &commands, rom::Bytes file,
				  std::size_t limit = kCommandsPerFrame, const script::Input *input = nullptr);

// Whether the scene is over: closed by command 2, or no script left.
[[nodiscard]] bool over(const State &state);

// One frame of the scene 708 asked for in `field.frontier`, whose file is `file`: its first script, entry 0, starts on
// the first frame; when the scene is over, `field.frontier` is cleared and 708's script goes on. Nothing without a
// scene.
Result<void> stepScene(script::ScriptState &field, const Commands &commands, rom::Bytes file,
					   std::size_t limit = kCommandsPerFrame, const script::Input *input = nullptr);

}  // namespace pt::frontier
