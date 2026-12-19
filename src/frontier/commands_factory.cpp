// The Battle Factory's Frontier commands (docs/re/frontier-factory.md): the ones the engine plays, on the scene's
// work block (State::factory).

#include <format>

#include "frontier/commands.h"
#include "frontier/factory.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kSetUp = 92, kNewSet = 93;

// 92 (x resume, x mode, x level): the work block, for the mode and level given (frontier-factory.md, The work
// block). A resumed challenge, rebuilt from the save, is not made.
Result<Flow> onSetUp(Machine &m) {
	std::array<std::uint16_t, 3> o{};
	for (std::uint16_t &v : o) {
		auto read = m.value();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	const auto [resume, mode, level] = o;
	if (resume != 0) {
		return fail("92: a resumed Factory challenge is not made");
	}
	constexpr std::uint16_t kModes = 4, kLevels = 2;
	if (mode >= kModes || level >= kLevels) {
		return fail(std::format("92: mode {} and level {}", mode, level));
	}
	m.state().factory = FactoryWork{.mode = static_cast<std::uint8_t>(mode), .level = static_cast<std::uint8_t>(level)};
	return Flow::Continue;
}

// 93 (x B): with 0, a new set on the work block, drawn with the field generator (frontier-factory.md, A new set).
Result<Flow> onNewSet(Machine &m) {
	auto b = m.value();
	if (!b) {
		return std::unexpected(b.error());
	}
	if (*b != 0) {
		return fail("93: a Factory set rebuilt from the save is not made");
	}
	if (!m.state().factory) {
		return fail("93: there is no Factory work block (92 makes it)");
	}
	if (!m.input() || !m.input()->towerSets) {
		return fail("93 needs the Frontier's sets");
	}
	std::optional<std::uint32_t> &kept = m.field().fieldSeed;
	if (!kept && m.input()->fieldSeed) {
		kept = m.input()->fieldSeed;
	}
	if (!kept) {
		return fail("93 needs the field generator's state");
	}
	if (auto made = newFactorySet(*m.state().factory, *kept, *m.input()->towerSets); !made) {
		return std::unexpected(made.error());
	}
	return Flow::Continue;
}

}  // namespace

void addFactory(Commands &c) {
	c.set(kSetUp, onSetUp);
	c.set(kNewSet, onNewSet);
}

}  // namespace pt::frontier
