// The Battle Tower's Frontier command 132 (frontier-scripts.md, The Battle Tower's 132): the cases the engine plays,
// on the work block field command 475 made (script::TowerWork).

#include <algorithm>
#include <format>
#include <vector>

#include "frontier/commands.h"
#include "script/tower.h"
#include "script/tower_records.h"
#include "script/tower_team.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kTowerScene = 132;
constexpr std::uint16_t kReturnFlag = 0x966;  // as field command 477 5
constexpr std::uint8_t kSetBattles = 7, kPrintShift = 1, kPrintBits = 3, kPartnerShift = 5,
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
		**out = script::towerSetOver(w.flags, w.battle) ? 1 : 0;
		break;
	case TowerSceneCase::SetLost:
	case TowerSceneCase::SetWon: {
		if (m.input() == nullptr) {
			return fail("132's set end needs the save's records");
		}
		auto ended = script::endTowerSet(m.field(), *m.input(), w, s == TowerSceneCase::SetWon,
										 std::format("132 {:#x}", *which));
		if (!ended) {
			return std::unexpected(ended.error());
		}
		break;
	}
	case TowerSceneCase::KeepChallenge:
		script::keepTowerChallenge(m.field(), w);
		break;
	case TowerSceneCase::SetPoints: {
		if (m.input() == nullptr) {
			return fail("132 0x2e needs the save's points");
		}
		auto b = script::giveSetPoints(m.field(), *m.input(), w, "132 0x2e");
		if (!b) {
			return std::unexpected(b.error());
		}
		**out = *b;
		break;
	}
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
	case TowerSceneCase::FoeLook:
		if (m.input() == nullptr || !m.input()->classLooks || *given >= w.foes.size()) {
			return fail(std::format("132 0x29 {} needs the classes' looks and a foe 0 or 1", *given));
		}
		**out = script::classLook(*m.input()->classLooks, w.foes[*given].trainerClass);
		break;
	case TowerSceneCase::FoeTeam: {
		if (m.input() == nullptr || !m.input()->towerSets) {
			return fail("132 0x28 needs the Tower's trainers and sets");
		}
		auto built = buildTowerFoeTeam(w, *m.input()->towerSets);
		if (!built) {
			return std::unexpected(built.error());
		}
		break;
	}
	default:
		break;  // 0x3A and 0x3B change link state the engine does not keep
	}
	return Flow::Continue;
}

}  // namespace

// 132 0x28, in modes 0 and 1: the foe team of the battle's trainer (script::buildTowerTeam), the player's team not
// avoided (tools/harness/frontier_tower_team.py ran with none).
Result<void> buildTowerFoeTeam(script::TowerWork &w, const script::Input::FacilitySets &data) {
	constexpr std::uint8_t kSingle = 0, kDouble = 1;
	if (w.mode != kSingle && w.mode != kDouble) {
		return fail(std::format("132 0x28 in mode {} (two foes a battle) is not played", w.mode));
	}
	if (w.battle == 0 || w.battle > kSetBattles) {
		return fail(std::format("132 0x28 at battle {}", w.battle));
	}
	auto foe = script::buildTowerTeam(w.random, data, w.trainers[w.battle - 1u], w.partySize, {}, {}, "132 0x28");
	if (!foe) {
		return std::unexpected(foe.error());
	}
	w.foes = {*foe, script::TowerFoe{}};
	return {};
}

void addTower(Commands &c) {
	c.set(kTowerScene, onTowerScene);
}

}  // namespace pt::frontier
