#include "script/command_parts.h"

namespace pt::script {

// The event's number within its range: trainers count from 1 in each.
std::uint16_t eventIndex(std::uint16_t n) {
	return static_cast<std::uint16_t>(n - (n < kSecondTrainerScript ? kFirstTrainerScript - 1 : kSecondTrainerScript - 1));
}

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

// Two 2-byte operands, in order.
Result<std::pair<std::uint16_t, std::uint16_t>> pair(Machine &m) {
	auto a = m.u16();
	auto b = m.u16();
	if (!a || !b) {
		return std::unexpected(a ? b.error() : a.error());
	}
	return std::pair{*a, *b};
}

// One draw from the field generator (docs/re/rng.md, G1): the new state's high half. It goes on from an earlier draw of
// the step, and leaves the state in `fieldSeed` for whoever keeps the generator.
Result<std::uint16_t> fieldDraw(Machine &m, std::string_view command) {
	const auto from = m.state().fieldSeed ? m.state().fieldSeed : m.input().fieldSeed;
	if (!from) {
		return fail(std::format("{} needs the field's generator", command));
	}
	const std::uint32_t seed = *from * 0x41C64E6Du + 0x6073u;
	m.state().fieldSeed = seed;
	return static_cast<std::uint16_t>(seed >> 16);
}

// Asks for sound effect `n` as the game's sound routine does (73, 812), starting it on its player when its length is
// known.
// Whether section 12's store has a byte at 0 after the bytes 131 put there this step.
Result<bool> storeHasRoom(Machine &m, Command command) {
	if (!m.input().storeFree) {
		return fail(std::format("{} asks for save section 12, and no save is given here", static_cast<int>(command)));
	}
	return *m.input().storeFree > m.state().storeAdds.size();
}

Result<void> askSound(Machine &m, std::uint16_t n) {
	m.state().sounds.push_back(n);
	if (!m.input().soundOf) {
		return {};
	}
	auto length = m.input().soundOf(n);
	if (!length) {
		return fail(length.error().message);
	}
	if (*length) {
		return startSound(m.state(), **length);
	}
	return {};
}

}  // namespace pt::script
