#include "apps/pattern_rules.h"

#include <array>
#include <limits>

namespace pt::apps {

std::expected<PatternRules, lua::Error> PatternRules::load(const std::filesystem::path &folder) {
	auto sources = lua::Rules::read(folder);
	if (!sources) {
		return std::unexpected(sources.error());
	}
	return compile(*sources);
}

std::expected<PatternRules, lua::Error> PatternRules::compile(std::span<const lua::Source> sources) {
	auto rules = lua::Rules::compile(sources);
	if (!rules) {
		return std::unexpected(rules.error());
	}
	return PatternRules(std::move(*rules));
}

std::expected<PatternState, lua::Error> PatternRules::step(const PatternState &state, const PatternInput &input) {
	constexpr auto kMost = std::numeric_limits<std::int64_t>::max();
	std::array<lua::Field, 3> fields{{{"steps", static_cast<std::int64_t>(state.steps), 0, kMost},
									  {"x", state.x, -kReach, kReach},
									  {"y", state.y, -kReach, kReach}}};
	const std::array<lua::Field, 2> given{{{"dx", input.dx}, {"dy", input.dy}}};
	if (auto done = rules_.step(fields, given); !done) {
		return std::unexpected(done.error());
	}
	return PatternState{static_cast<std::uint64_t>(fields[0].value), static_cast<std::int32_t>(fields[1].value),
						static_cast<std::int32_t>(fields[2].value)};
}

}  // namespace pt::apps
