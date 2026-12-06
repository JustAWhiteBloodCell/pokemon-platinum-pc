// Rules in Lua: the sandbox, the state API, and the keep criterion that a reload gives the same state as a fresh start.
// Built once against Lua 5.4 and once against LuaJIT.
#include <cstdio>
#include <string>
#include <vector>

#include "apps/pattern_rules.h"

using namespace pt;
using lua::Field;
using lua::Rules;
using lua::Source;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

std::expected<Rules, lua::Error> rules(const std::string &text) {
	const std::vector<Source> sources{{"test.lua", text}};
	return Rules::compile(sources);
}

void testSandbox() {
	auto sandbox = rules(R"(
		for _, name in ipairs({"io", "os", "debug", "package", "require", "dofile", "loadfile", "load", "loadstring",
		                       "pairs", "next", "collectgarbage", "print", "coroutine", "jit", "getfenv", "setfenv"}) do
			assert(rawget(_G, name) == nil, name .. " is in the sandbox")
		end
		assert(math.random == nil and math.randomseed == nil, "math.random is in the sandbox")
		assert(string.dump == nil, "string.dump is in the sandbox")
		assert(table.foreach == nil, "table.foreach is in the sandbox")
		local keys = sorted_keys({b = 1, a = 2, [3] = 0, [1] = 0, c = 0})
		assert(#keys == 5 and keys[1] == 1 and keys[2] == 3 and keys[3] == "a" and keys[5] == "c", "sorted_keys")
		function step(state, input) end
	)");
	check(sandbox.has_value(), "the sandbox: " + (sandbox ? std::string() : sandbox.error().message));

	auto global = rules("function step(state, input) counter = 1 end");
	std::vector<Field> state{{"x", 0}};
	check(global && !global->step(state, {}), "a step cannot make a global");
	auto unknown = rules("function step(state, input) state.x = missing end");
	check(unknown && !unknown->step(state, {}), "a step cannot read a global that is not there");
}

void testFields() {
	auto writer = rules(R"(
		function step(state, input)
			if input.what == 1 then state.x = 5 end
			if input.what == 2 then state.nothing = 1 end
			if input.what == 3 then state.x = 1.5 end
			if input.what == 4 then state.x = "7" end
			if input.what == 5 then state.x = 11 end
			if input.what == 6 then input.what = 0 end
			if input.what == 7 then state.x = 7; error("late") end
			if input.what == 8 then state.x = 3.0 end
		end
	)");
	check(writer.has_value(), "rules that write");
	if (!writer) {
		return;
	}
	for (int what = 1; what <= 8; ++what) {
		std::vector<Field> state{{"x", 2, -10, 10}};
		const std::vector<Field> input{{"what", what}};
		const auto done = writer->step(state, input);
		const bool good = what == 1 || what == 8;
		check(done.has_value() == good, "write " + std::to_string(what) + (done ? "" : ": " + done.error().message));
		check(state[0].value == (what == 1 ? 5 : what == 8 ? 3 : 2), "write " + std::to_string(what) + " leaves x right");
	}
	std::vector<Field> state{{"x", 0, -10, 10}};
	const std::vector<Field> late{{"what", 7}};
	auto failing = writer->step(state, late);
	check(!failing && failing.error().message.contains("late") && failing.error().message.contains("test.lua"),
		  "an error names the file: " + (failing ? std::string() : failing.error().message));
}

void testCompileErrors() {
	auto syntax = rules("function step(state, input) state.x = end");
	check(!syntax && syntax.error().message.contains("test.lua"), "a syntax error names the file");
	check(!rules("local x = 1"), "rules without step");
	check(!rules("\x1bLua binary"), "compiled chunks are refused");
	check(!Rules::read("/nonexistent/rules"), "a folder that is not there");
}

using Inputs = std::vector<apps::PatternInput>;

Inputs inputs(std::size_t count) {
	Inputs out;
	for (std::size_t i = 0; i < count; ++i) {
		out.push_back({static_cast<std::int32_t>(i / 40 % 3) - 1, static_cast<std::int32_t>(i / 70 % 3) - 1});
	}
	return out;
}

// The rules of a folder give the C++ step's states, and a reload gives the same state as a fresh start.
void testPattern(const std::string &folder) {
	const std::string where = std::string(PT_SOURCE_DIR) + "/scripts/" + folder;
	auto lua = apps::PatternRules::load(where);
	check(lua.has_value(), folder + ": rules load" + (lua ? "" : ": " + lua.error().message));
	if (!lua) {
		return;
	}
	const Inputs all = inputs(1000);
	apps::PatternState native, scripted;
	std::vector<std::uint8_t> midway;
	bool same = true;
	for (std::size_t i = 0; i < all.size(); ++i) {
		if (i == 500) {
			midway = apps::save(scripted);
		}
		native = apps::step(native, all[i]);
		auto next = lua->step(scripted, all[i]);
		same = same && next && *next == native;
		if (next) {
			scripted = *next;
		}
	}
	check(same, folder + ": Lua gives the C++ step's state, step after step");

	// Reloaded: new rules from the files, the state saved midway loaded, the rest of the inputs again.
	auto reloaded = apps::PatternRules::load(where);
	auto loaded = apps::load(midway);
	check(reloaded && loaded, folder + ": reload and load");
	if (reloaded && loaded) {
		apps::PatternState state = *loaded;
		for (std::size_t i = 500; i < all.size(); ++i) {
			state = reloaded->step(state, all[i]).value_or(apps::PatternState{});
		}
		check(state == scripted, folder + ": after a reload, the same state as without one");
	}
}

// What the reload test is for: rules that keep state of their own, out of reach of the frozen globals, in an upvalue.
void testHiddenState() {
	const std::vector<Source> sources{{"hidden.lua", "local count = 0\nfunction step(state, input)\n"
												   "count = count + 1\nstate.steps = count\nend"}};
	auto first = apps::PatternRules::compile(sources);
	apps::PatternState state;
	for (int i = 0; i < 10 && first; ++i) {
		state = first->step(state, {}).value_or(state);
	}
	auto second = apps::PatternRules::compile(sources);
	const auto after = second ? second->step(state, {}) : std::unexpected(lua::Error{"no rules"});
	check(after && after->steps != state.steps + 1, "hidden state shows as a reload that differs");
}

}  // namespace

int main() {
	std::printf("engine: %s\n", Rules::engine());
	testSandbox();
	testFields();
	testCompileErrors();
	testPattern("pattern");
	testPattern("busy");
	testHiddenState();
	return failures == 0 ? 0 : 1;
}
