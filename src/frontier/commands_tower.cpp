// The Battle Tower's Frontier command 132 (frontier-scripts.md, The Battle Tower's 132): the cases the engine plays,
// on the work block field command 475 made (script::TowerWork).

#include <algorithm>
#include <format>

#include "frontier/commands.h"
#include "script/tower.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kTowerScene = 132;
constexpr std::uint16_t kReturnFlag = 0x966;  // as field command 477 5
constexpr std::uint8_t kSetBattles = 7, kOverBit = 0x01, kPrintShift = 1, kPrintBits = 3, kPartnerShift = 5,
					   kPartnerBits = 7, kPartnerMode = 2;
constexpr std::uint16_t kGirlLook = 0x61;
enum class LookOf : std::uint16_t { Player = 0, Partner = 1, PartnerRow = 2 };

// 132 (h S, x V, v R): case S of the Tower's command, on the field's work block.
Result<Flow> onTowerScene(Machine &m) {
	auto which = m.u16();
	auto given = which ? m.value() : std::unexpected(which.error());
	auto out = given ? m.variable() : std::unexpected(given.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	using script::TowerSceneCase;
	const auto s = static_cast<TowerSceneCase>(*which);
	std::optional<script::TowerWork> &tower = m.field().tower;
	if (s == TowerSceneCase::NoBlock) {
		**out = tower ? 0 : 1;
		return Flow::Continue;
	}
	if (s == TowerSceneCase::SaveReturn) {
		const script::Input *input = m.input();
		if (input == nullptr || !input->zone || !input->playerAt) {
			return fail("132 2 needs the zone and the player's tile");
		}
		m.field().returnPoint = script::ReturnPoint{*input->zone, script::kNoReturnWarp, (*input->playerAt)[0],
													(*input->playerAt)[1], 0};
		auto set = script::setFlag(m.field(), kReturnFlag, true);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	if (!script::towerSceneCaseMade(*which)) {
		return std::unexpected(Error{std::format("132 case {:#x} is not played", *which), kTowerScene, true});
	}
	if (!tower) {
		return fail(std::format("132 case {:#x} needs the Tower's work block, which field command 475 makes", *which));
	}
	script::TowerWork &w = *tower;
	switch (s) {
	case TowerSceneCase::Battle:
		**out = w.battle;
		break;
	case TowerSceneCase::Won:
		++w.won;
		w.random = script::towerRandomStep(w.random);
		++w.battle;
		**out = w.battle;
		break;
	case TowerSceneCase::SetOver:
		if ((w.flags & kOverBit) == 0 && w.battle > kSetBattles) {
			w.flags = static_cast<std::uint8_t>(w.flags | kOverBit);
		}
		**out = (w.flags & kOverBit) != 0 ? 1 : 0;
		break;
	case TowerSceneCase::Streak:
		**out = static_cast<std::uint16_t>(std::min<unsigned>(w.streak + w.won, 0xFFFF));
		break;
	case TowerSceneCase::Mode:
		**out = w.mode;
		break;
	case TowerSceneCase::SetPrint:
		w.flags = static_cast<std::uint8_t>((w.flags & ~(kPrintBits << kPrintShift)) | (*given & kPrintBits) << kPrintShift);
		break;
	case TowerSceneCase::Look: {
		const std::uint8_t partner = w.flags >> kPartnerShift & kPartnerBits;
		switch (static_cast<LookOf>(*given)) {
		case LookOf::Player:
			**out = w.gender != 0 ? kGirlLook : 0;
			break;
		case LookOf::Partner:
			if (w.mode != kPartnerMode) {
				**out = 0;  // the link friend's gender, which the engine has none of
				break;
			}
			if (m.input() == nullptr || !m.input()->towerPartnerLooks) {
				return fail("132 0x37 1 needs the Tower partners' looks");
			}
			**out = (*m.input()->towerPartnerLooks)[partner];
			break;
		case LookOf::PartnerRow:
			**out = partner;
			break;
		default:
			return fail(std::format("132 0x37: no person {}", *given));
		}
		break;
	}
	default:
		break;  // 0x3A and 0x3B change link state the engine does not keep
	}
	return Flow::Continue;
}

}  // namespace

void addTower(Commands &c) {
	c.set(kTowerScene, onTowerScene);
}

}  // namespace pt::frontier
