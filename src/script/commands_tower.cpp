// The Battle Tower's field command 477: what the engine does for each case it plays (docs/design/script-runner.md).
// What each case does, with its evidence, is in script-commands/400-499.md (Command 477).

#include <algorithm>
#include <format>

#include "script/command_parts.h"
#include "script/tower.h"

namespace pt::script {

namespace {

// Flag 0x966: set with the return point case 5 writes, cleared by case 6.
constexpr std::uint16_t kTowerReturnFlag = 0x966;

// 477 (raw u16 S, value V, variable R): case S of the Tower's command. The engine keeps no work block yet, so case 100
// gives 1; the cases the game leaves empty give 0 (the game's link-error check does nothing outside a link); a
// case that needs the work block fails.
Result<Flow> onTower(Machine &m) {
	auto which = m.u16();
	auto given = which ? values<1>(m) : std::unexpected(which.error());
	auto out = given ? m.u16() : std::unexpected(given.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto setOut = [&](std::uint16_t v) -> Result<Flow> {
		auto set = setVariable(m.state(), *out, v);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
	switch (static_cast<TowerCase>(*which)) {
	case TowerCase::NoBlock:
		return setOut(1);
	case TowerCase::SaveReturn: {
		if (!m.input().zone || !m.input().playerAt) {
			return fail("477 5 needs the zone and the player's tile");
		}
		m.state().returnPoint = ReturnPoint{*m.input().zone, kNoReturnWarp, (*m.input().playerAt)[0],
											(*m.input().playerAt)[1], 0};
		auto set = setFlag(m.state(), kTowerReturnFlag, true);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TowerCase::ClearReturn: {
		auto set = setFlag(m.state(), kTowerReturnFlag, false);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	default:
		break;
	}
	if (towerCaseEmpty(*which)) {
		return setOut(0);
	}
	return fail(std::format("477 case {:#x} needs the Tower's work block, which is not made", *which));
}

}  // namespace

void addTowerCommands(Commands &c) {
	c.set(Command::Tower, onTower);
}

}  // namespace pt::script
