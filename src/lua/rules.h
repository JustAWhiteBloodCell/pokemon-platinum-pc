#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace pt::lua {

struct Error {
	std::string message;
};

// One file of rules: its path under the rules' folder, and its text.
struct Source {
	std::string name;
	std::string text;
};

// One integer of the state or of the input, as rules see it: by name, and within limits that a write is checked
// against.
struct Field {
	std::string_view name;
	std::int64_t value = 0;
	std::int64_t least = std::numeric_limits<std::int64_t>::min();
	std::int64_t most = std::numeric_limits<std::int64_t>::max();
};

// A function the C++ side offers to rules, as a global of that name: integers in, one integer out. It must give the
// same answer to the same arguments for as long as the rules run (data read from the ROM, say), so that steps stay
// functions of the state and the input. An error fails the step that called it.
struct HostFunction {
	std::string name;
	int arity = 0;  // at most 8
	std::function<std::expected<std::int64_t, Error>(std::span<const std::int64_t>)> call;
};

// Rules in Lua (docs/design/scripting.md): a function step(state, input) that changes the state's fields through an
// API, and holds no state of its own. The sandbox has no files, clock, randomness or hash-ordered iteration; globals
// are fixed once the files have run. Built against Lua 5.4 or LuaJIT, whichever this library was compiled for.
class Rules {
public:
	// Every .lua file under the folder, in order of path.
	[[nodiscard]] static std::expected<std::vector<Source>, Error> read(const std::filesystem::path &folder);
	// Runs the sources, in order, in a new sandbox that has the host's functions; one of them must define step. An
	// error names the file and line.
	[[nodiscard]] static std::expected<Rules, Error> compile(std::span<const Source> sources,
															 std::span<const HostFunction> host = {});

	Rules(Rules &&) noexcept;
	Rules &operator=(Rules &&) noexcept;
	~Rules();

	// Calls step(state, input). The state's fields are changed only if the step succeeds; a write of an unknown field,
	// of a value that is not an integer, or of one outside the field's limits fails it. The input cannot be written.
	[[nodiscard]] std::expected<void, Error> step(std::span<Field> state, std::span<const Field> input);

	// As "Lua 5.4.9" or "LuaJIT 2.1.…".
	static const char *engine();

	// Where a step's fields are while it runs, for the proxies that rules use.
	struct Fields {
		Field *data = nullptr;
		std::size_t size = 0;
		bool writable = false;
	};

private:
	struct Close {
		void operator()(lua_State *state) const;
	};
	Rules();

	std::unique_ptr<lua_State, Close> lua_;
	std::unique_ptr<Fields> state_, input_;  // where the proxies point, apart from this object so that it can move
	std::unique_ptr<std::vector<HostFunction>> host_;  // the functions' closures point at these
	std::vector<Field> scratch_, input_copy_;
	int step_ = 0, stateProxy_ = 0, inputProxy_ = 0, traceback_ = 0;  // registry references
};

}  // namespace pt::lua
