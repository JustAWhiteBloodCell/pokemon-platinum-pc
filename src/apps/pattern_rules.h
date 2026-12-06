#pragma once

#include <filesystem>

#include "apps/pattern.h"
#include "lua/rules.h"

namespace pt::apps {

// The pattern's step by rules in Lua instead of apps::step: the same state, the same input, the same next state.
class PatternRules {
public:
	[[nodiscard]] static std::expected<PatternRules, lua::Error> load(const std::filesystem::path &folder);
	[[nodiscard]] static std::expected<PatternRules, lua::Error> compile(std::span<const lua::Source> sources);
	[[nodiscard]] std::expected<PatternState, lua::Error> step(const PatternState &state, const PatternInput &input);

private:
	explicit PatternRules(lua::Rules rules) : rules_(std::move(rules)) {}
	lua::Rules rules_;
};

}  // namespace pt::apps
