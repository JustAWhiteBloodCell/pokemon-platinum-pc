// The party reads of the move tutors and of the places that look for a kind of member, commands 531 and 584: what the
// engine does for each (docs/design/script-runner.md). What each command does, with its evidence, is in
// docs/re/game-scripts.md.

#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// What 531 gives when no member has the nature (script-commands/500-599.md, Commands 531 and 584).
constexpr std::uint16_t kNoNatureFound = 0xFF;

// 531 (script-commands/500-599.md, Commands 531 and 584): a variable, then a nature (a value); the variable gets the
// first party slot, eggs passed over, whose nature is that one, else kNoNatureFound.
Result<Flow> onFindNature(Machine &m) {
	auto out = m.u16();
	auto nature = out.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!nature) {
		return std::unexpected(nature.error());
	}
	const auto &natures = m.input().partyNatures;
	const auto &species = m.input().partySpecies;
	if (!natures || !species || natures->size() != species->size()) {
		return fail("531 asks for the party, and no party is given here");
	}
	std::uint16_t found = kNoNatureFound;
	for (std::size_t slot = 0; slot < natures->size(); ++slot) {
		if ((*species)[slot] != 0 && (*natures)[slot] == (*nature)[0]) {
			found = static_cast<std::uint16_t>(slot);
			break;
		}
	}
	auto set = setVariable(m.state(), *out, found);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 584 (script-commands/500-599.md, Commands 531 and 584): two variables, then a party slot (a value); the variables get
// the member's first and second types.
Result<Flow> onMemberTypes(Machine &m) {
	auto first = m.u16();
	auto second = first.and_then([&](std::uint16_t) { return m.u16(); });
	auto slot = second.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &types = m.input().partyTypes;
	if (!types) {
		return fail("584 asks for the party, and no party is given here");
	}
	if ((*slot)[0] >= types->size()) {
		return fail(std::format("584 asks for party slot {}, past the {} in the party", (*slot)[0], types->size()));
	}
	const std::array<std::uint8_t, 2> &pair = (*types)[(*slot)[0]];
	if (pair[0] == kTypesNotRead) {
		return fail(std::format("584 asks for the types of party slot {}, an Arceus whose plate is not read (O225)",
								(*slot)[0]));
	}
	auto set = setVariable(m.state(), *first, pair[0]).and_then([&] { return setVariable(m.state(), *second, pair[1]); });
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

}  // namespace

void addTutorCommands(Commands &c) {
	c.set(Command::FindNature, onFindNature);
	c.set(Command::MemberTypes, onMemberTypes);
}

}  // namespace pt::script
