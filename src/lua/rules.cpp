#include "lua/rules.h"

#include <lua.hpp>
#if PT_LUAJIT
#include <luajit.h>
#endif

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace pt::lua {

namespace {

// Functions that Lua calls may end in an error, which unwinds past them without running C++ destructors: they hold
// nothing that has one.

constexpr const char *kProxy = "pt.fields";

Rules::Fields &fieldsOf(lua_State *lua) {
	return **static_cast<Rules::Fields **>(luaL_checkudata(lua, 1, kProxy));
}

Field *find(Rules::Fields &fields, const char *name) {
	for (std::size_t i = 0; i < fields.size; ++i) {
		if (fields.data[i].name == name) {
			return &fields.data[i];
		}
	}
	return nullptr;
}

int fieldGet(lua_State *lua) {
	Rules::Fields &fields = fieldsOf(lua);
	const char *name = luaL_checkstring(lua, 2);
	if (fields.data == nullptr) {
		return luaL_error(lua, "the state and input are only there during a step");
	}
	const Field *field = find(fields, name);
	if (field == nullptr) {
		return luaL_error(lua, "no field '%s'", name);
	}
	lua_pushinteger(lua, static_cast<lua_Integer>(field->value));
	return 1;
}

// An integer, from a number that is one: Lua 5.4 tells integers apart, LuaJIT has only doubles (exact to 2^53).
bool integerOf(lua_State *lua, int index, std::int64_t &out) {
#if LUA_VERSION_NUM >= 503
	int is = 0;
	const lua_Integer value = lua_tointegerx(lua, index, &is);
	out = value;
	return is != 0 && lua_type(lua, index) == LUA_TNUMBER;
#else
	if (lua_type(lua, index) != LUA_TNUMBER) {
		return false;
	}
	const double value = lua_tonumber(lua, index);
	if (value != std::floor(value) || std::abs(value) > 9007199254740992.0) {
		return false;
	}
	out = static_cast<std::int64_t>(value);
	return true;
#endif
}

int fieldSet(lua_State *lua) {
	Rules::Fields &fields = fieldsOf(lua);
	const char *name = luaL_checkstring(lua, 2);
	if (fields.data == nullptr) {
		return luaL_error(lua, "the state and input are only there during a step");
	}
	if (!fields.writable) {
		return luaL_error(lua, "the input cannot be changed ('%s')", name);
	}
	Field *field = find(fields, name);
	if (field == nullptr) {
		return luaL_error(lua, "no field '%s' in the state", name);
	}
	std::int64_t value = 0;
	if (!integerOf(lua, 3, value)) {
		return luaL_error(lua, "%s must be an integer, not %s", name, luaL_typename(lua, 3));
	}
	if (value < field->least || value > field->most) {
		return luaL_error(lua, "%s = %lld is outside %lld to %lld", name, static_cast<long long>(value),
						  static_cast<long long>(field->least), static_cast<long long>(field->most));
	}
	field->value = value;
	return 0;
}

constexpr int kMostArguments = 8;
constexpr std::size_t kMessageSize = 256;

// The host function's call, with every C++ object it makes gone before a Lua error can unwind past.
bool invoke(const HostFunction &function, std::span<const std::int64_t> arguments, std::int64_t &out,
			char (&message)[kMessageSize]) {
	auto result = function.call(arguments);
	if (result) {
		out = *result;
		return true;
	}
	const std::size_t n = std::min(result.error().message.size(), kMessageSize - 1);
	std::copy_n(result.error().message.data(), n, message);
	message[n] = '\0';
	return false;
}

int callHost(lua_State *lua) {
	const auto *function = static_cast<const HostFunction *>(lua_touserdata(lua, lua_upvalueindex(1)));
	const int count = lua_gettop(lua);
	if (count != function->arity) {
		return luaL_error(lua, "%s takes %d arguments, not %d", function->name.c_str(), function->arity, count);
	}
	std::int64_t arguments[kMostArguments] = {};
	for (int i = 0; i < count; ++i) {
		if (!integerOf(lua, i + 1, arguments[i])) {
			return luaL_error(lua, "%s: argument %d must be an integer, not %s", function->name.c_str(), i + 1,
							  luaL_typename(lua, i + 1));
		}
	}
	std::int64_t out = 0;
	char message[kMessageSize] = {};
	if (!invoke(*function, std::span<const std::int64_t>(arguments, static_cast<std::size_t>(count)), out, message)) {
		return luaL_error(lua, "%s: %s", function->name.c_str(), message);
	}
	lua_pushinteger(lua, static_cast<lua_Integer>(out));
	return 1;
}

int traceback(lua_State *lua) {
	const char *message = lua_tostring(lua, 1);
	luaL_traceback(lua, lua, message != nullptr ? message : "(an error that is not a string)", 1);
	return 1;
}

// The keys of a table, in no order: the prelude sorts them.
int keysOf(lua_State *lua) {
	luaL_checktype(lua, 1, LUA_TTABLE);
	lua_newtable(lua);  // 2: the keys
	int count = 0;
	lua_pushnil(lua);
	while (lua_next(lua, 1) != 0) {
		lua_pop(lua, 1);
		const int type = lua_type(lua, -1);
		if (type != LUA_TNUMBER && type != LUA_TSTRING) {
			return luaL_error(lua, "sorted_keys: a key that is neither a number nor a string");
		}
		lua_pushvalue(lua, -1);
		lua_rawseti(lua, 2, ++count);
	}
	lua_settop(lua, 2);
	return 1;
}

// Run first, with keysOf as its argument. Then the globals are fixed: a rule that sets or reads an unknown global fails.
constexpr const char *kPrelude = R"(
local keys_of = ...
function sorted_keys(t)
	local keys = keys_of(t)
	table.sort(keys, function(a, b)
		local ta, tb = type(a), type(b)
		if ta ~= tb then return ta == "number" end
		return a < b
	end)
	return keys
end
)";

constexpr const char *kFreeze = R"(
local G = _G
setmetatable(G, {
	__newindex = function(_, name) error("rules hold no state: no new global '" .. tostring(name) .. "'", 2) end,
	__index = function(_, name) error("no global '" .. tostring(name) .. "'", 2) end,
})
)";

// What the sandbox takes away, as names in _G and in its libraries.
constexpr const char *kRemoved[] = {"dofile", "loadfile", "load", "loadstring", "require", "collectgarbage", "print",
									"pairs", "next", "getfenv", "setfenv", "module", "newproxy", "gcinfo", "jit",
									"coroutine"};  // a coroutine could carry state from one step to the next

std::unexpected<Error> failed(lua_State *lua, const std::string &what) {
	const char *message = lua_tostring(lua, -1);
	std::string text = what + ": " + (message != nullptr ? message : "an error that is not a string");
	lua_pop(lua, 1);
	return std::unexpected(Error{std::move(text)});
}

void open(lua_State *lua, lua_CFunction function, const char *name) {
#if LUA_VERSION_NUM >= 502
	luaL_requiref(lua, name, function, 1);
	lua_pop(lua, 1);
#else
	lua_pushcfunction(lua, function);
	lua_pushstring(lua, name);
	lua_call(lua, 1, 0);
#endif
}

void removeField(lua_State *lua, const char *table, const char *name) {
	lua_getglobal(lua, table);
	if (lua_istable(lua, -1)) {
		lua_pushnil(lua);
		lua_setfield(lua, -2, name);
	}
	lua_pop(lua, 1);
}

void pushProxy(lua_State *lua, Rules::Fields *fields) {
	*static_cast<Rules::Fields **>(lua_newuserdata(lua, sizeof(Rules::Fields *))) = fields;
	luaL_getmetatable(lua, kProxy);
	lua_setmetatable(lua, -2);
}

}  // namespace

void Rules::Close::operator()(lua_State *state) const { lua_close(state); }

Rules::Rules()
	: state_(std::make_unique<Fields>()), input_(std::make_unique<Fields>()),
	  host_(std::make_unique<std::vector<HostFunction>>()) {}
Rules::Rules(Rules &&) noexcept = default;
Rules &Rules::operator=(Rules &&) noexcept = default;
Rules::~Rules() = default;

const char *Rules::engine() {
#if PT_LUAJIT
	return LUAJIT_VERSION;
#else
	return LUA_RELEASE;
#endif
}

std::expected<std::vector<Source>, Error> Rules::read(const std::filesystem::path &folder) {
	std::error_code error;
	std::vector<std::filesystem::path> paths;
	for (std::filesystem::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
		if (it->is_regular_file() && it->path().extension() == ".lua") {
			paths.push_back(it->path());
		}
	}
	if (error) {
		return std::unexpected(Error{"rules in " + folder.string() + ": " + error.message()});
	}
	std::ranges::sort(paths);
	std::vector<Source> sources;
	for (const auto &path : paths) {
		std::ifstream file(path, std::ios::binary);
		std::ostringstream text;
		text << file.rdbuf();
		if (!file) {
			return std::unexpected(Error{"cannot read " + path.string()});
		}
		sources.push_back({path.lexically_relative(folder).generic_string(), std::move(text).str()});
	}
	if (sources.empty()) {
		return std::unexpected(Error{"no .lua files in " + folder.string()});
	}
	return sources;
}

std::expected<Rules, Error> Rules::compile(std::span<const Source> sources, std::span<const HostFunction> host) {
	Rules rules;
	for (const HostFunction &function : host) {
		if (function.arity < 0 || function.arity > kMostArguments || !function.call) {
			return std::unexpected(Error{"host function " + function.name + ": up to 8 arguments, and a body"});
		}
	}
	rules.host_->assign(host.begin(), host.end());
	rules.lua_.reset(luaL_newstate());
	lua_State *lua = rules.lua_.get();
	if (lua == nullptr) {
		return std::unexpected(Error{"no memory for Lua"});
	}
	open(lua, luaopen_base, "_G");
	open(lua, luaopen_table, LUA_TABLIBNAME);
	open(lua, luaopen_string, LUA_STRLIBNAME);
	open(lua, luaopen_math, LUA_MATHLIBNAME);
#if PT_LUAJIT
	// 32-bit operations, as the DS has them; and the compiler, which is off until its library opens it.
	open(lua, luaopen_bit, LUA_BITLIBNAME);
	open(lua, luaopen_jit, LUA_JITLIBNAME);
#endif
	for (const char *name : kRemoved) {
		lua_pushnil(lua);
		lua_setglobal(lua, name);
	}
	removeField(lua, LUA_MATHLIBNAME, "random");
	removeField(lua, LUA_MATHLIBNAME, "randomseed");
	removeField(lua, LUA_STRLIBNAME, "dump");
	// Lua 5.1's, in LuaJIT: they walk tables in the hash's order.
	removeField(lua, LUA_TABLIBNAME, "foreach");
	removeField(lua, LUA_TABLIBNAME, "foreachi");

	luaL_newmetatable(lua, kProxy);
	lua_pushcfunction(lua, fieldGet);
	lua_setfield(lua, -2, "__index");
	lua_pushcfunction(lua, fieldSet);
	lua_setfield(lua, -2, "__newindex");
	lua_pushboolean(lua, 0);
	lua_setfield(lua, -2, "__metatable");  // rules cannot change it
	lua_pop(lua, 1);
	pushProxy(lua, rules.state_.get());
	rules.stateProxy_ = luaL_ref(lua, LUA_REGISTRYINDEX);
	pushProxy(lua, rules.input_.get());
	rules.inputProxy_ = luaL_ref(lua, LUA_REGISTRYINDEX);
	lua_pushcfunction(lua, traceback);
	rules.traceback_ = luaL_ref(lua, LUA_REGISTRYINDEX);
	for (HostFunction &function : *rules.host_) {
		lua_pushlightuserdata(lua, &function);
		lua_pushcclosure(lua, callHost, 1);
		lua_setglobal(lua, function.name.c_str());
	}

	if (luaL_loadbuffer(lua, kPrelude, std::char_traits<char>::length(kPrelude), "=prelude") != 0) {
		return failed(lua, "prelude");
	}
	lua_pushcfunction(lua, keysOf);
	if (lua_pcall(lua, 1, 0, 0) != 0) {
		return failed(lua, "prelude");
	}
	for (const Source &source : sources) {
		const std::string chunk = "@" + source.name;
		// Text only: compiled chunks could do what the sandbox does not allow.
		if (luaL_loadbufferx(lua, source.text.data(), source.text.size(), chunk.c_str(), "t") != 0) {
			return failed(lua, source.name);
		}
		lua_rawgeti(lua, LUA_REGISTRYINDEX, rules.traceback_);
		lua_insert(lua, -2);
		if (lua_pcall(lua, 0, 0, -2) != 0) {
			return failed(lua, source.name);
		}
		lua_pop(lua, 1);
	}
	lua_getglobal(lua, "step");
	if (!lua_isfunction(lua, -1)) {
		lua_pop(lua, 1);
		return std::unexpected(Error{"the rules define no function step(state, input)"});
	}
	rules.step_ = luaL_ref(lua, LUA_REGISTRYINDEX);
	if (luaL_loadbuffer(lua, kFreeze, std::char_traits<char>::length(kFreeze), "=freeze") != 0 ||
		lua_pcall(lua, 0, 0, 0) != 0) {
		return failed(lua, "freezing the globals");
	}
	return rules;
}

std::expected<void, Error> Rules::step(std::span<Field> state, std::span<const Field> input) {
	lua_State *lua = lua_.get();
	// Into a copy, so that a step that fails changes nothing.
	scratch_.assign(state.begin(), state.end());
	input_copy_.assign(input.begin(), input.end());
	*state_ = {scratch_.data(), scratch_.size(), true};
	*input_ = {input_copy_.data(), input_copy_.size(), false};
	lua_rawgeti(lua, LUA_REGISTRYINDEX, traceback_);
	lua_rawgeti(lua, LUA_REGISTRYINDEX, step_);
	lua_rawgeti(lua, LUA_REGISTRYINDEX, stateProxy_);
	lua_rawgeti(lua, LUA_REGISTRYINDEX, inputProxy_);
	const int result = lua_pcall(lua, 2, 0, -4);
	*state_ = {};
	*input_ = {};
	if (result != 0) {
		auto error = failed(lua, "step");
		lua_pop(lua, 1);
		return error;
	}
	lua_pop(lua, 1);
	std::ranges::copy(scratch_, state.begin());
	return {};
}

}  // namespace pt::lua
