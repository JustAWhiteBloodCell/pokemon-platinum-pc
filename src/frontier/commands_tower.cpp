// The Battle Tower's Frontier commands 132-138 (frontier-scripts.md, The Battle Tower's 132; The Battle Tower's
// battle): 132's cases the engine plays and the battle, on the work block field command 475 made (script::TowerWork).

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
constexpr std::uint16_t kFoeLine = 133, kFreeWork = 134, kBattle = 135, kResult = 136, kLinkChoice = 137,
						kLinkWait = 138;
constexpr std::uint16_t kTrainerLines = 614, kLinesPerTrainer = 3;  // the single-play trainers' bank
constexpr std::uint32_t kTowerAi = 7;                               // frontier-scripts.md, The Battle Tower's battle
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

// 133 (b K): foe K's opening line in the box, entry 3 × its trainer of bank 614; it yields once.
Result<Flow> onFoeLine(Machine &m) {
	auto k = m.u8();
	if (!k) {
		return std::unexpected(k.error());
	}
	const std::optional<script::TowerWork> &tower = m.field().tower;
	if (!tower || *k >= tower->foes.size()) {
		return fail(std::format("133: foe {} needs the Tower's work block and a foe 0 or 1", *k));
	}
	m.state().boxOpen = true;
	m.state().text = BoxText{static_cast<std::uint16_t>(kLinesPerTrainer * tower->foes[*k].trainer),
							 Printing::AtSpeed, kTrainerLines};
	return Flow::Yield;
}

// 134: the work block is freed; with none, nothing happens.
Result<Flow> onFreeWork(Machine &m) {
	m.field().tower.reset();
	return Flow::Continue;
}

// 135: the battle, in mode 0: the party members W + 0x2A picked, W + 0xE of them in the order picked, against the
// battle's foe's team, with AI flags 7. The script waits until it is over (State::battle).
Result<Flow> onBattle(Machine &m) {
	const std::optional<script::TowerWork> &tower = m.field().tower;
	if (!tower) {
		return fail("135 needs the Tower's work block, which field command 475 makes");
	}
	const script::TowerWork &w = *tower;
	if (w.mode != 0) {
		return fail(std::format("135 in mode {} (a double or multi battle) is not played", w.mode));
	}
	if (w.partySize == 0 || w.partySize > w.slots.size()) {
		return fail(std::format("135 with a party of {}", w.partySize));
	}
	FacilityBattle battle{.members = {w.slots.begin(), w.slots.begin() + w.partySize},
						  .foes = {w.foes[0].team.begin(), w.foes[0].team.begin() + w.partySize},
						  .aiFlags = kTowerAi};
	m.state().battle = std::move(battle);
	m.state().battleResult.reset();
	m.context().until = Until::Battle;
	return Flow::Yield;
}

// 136 (v V): V is 1 for a won battle and 0 for a loss, a forfeit or a draw.
Result<Flow> onResult(Machine &m) {
	auto out = m.variable();
	if (!out) {
		return std::unexpected(out.error());
	}
	const std::optional<BattleResult> result = m.state().battleResult;
	if (!result) {
		return fail("136 with no battle over");
	}
	**out = static_cast<std::uint16_t>(*result);
	return Flow::Continue;
}

// 137 and 138: a link partner's choice; with no link play they never end.
Result<Flow> onLink(Machine &m) {
	return fail(std::format("{}: a link partner's command: link play is not made", m.command()));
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
	c.set(kFoeLine, onFoeLine);
	c.set(kFreeWork, onFreeWork);
	c.set(kBattle, onBattle);
	c.set(kResult, onResult);
	c.set(kLinkChoice, onLink);
	c.set(kLinkWait, onLink);
}

}  // namespace pt::frontier
