// The Battle Tower's Frontier command 132 (frontier-scripts.md, The Battle Tower's 132): the cases the engine plays,
// on the work block field command 475 made (script::TowerWork).

#include <algorithm>
#include <bit>
#include <format>
#include <vector>

#include "frontier/commands.h"
#include "script/tower.h"
#include "script/tower_records.h"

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

// 132 0x28, in modes 0 and 1: the foe team of the battle's trainer (tools/harness/frontier_tower_team.py). Sets are
// drawn from the trainer's list until the party size is reached: a species already taken draws again, and so does a
// held item already taken until 50 such; past that every member holds the slot's replacement item. Then two draws
// give the team's trainer id, and two a try each member's personality, until its nature is the set's and it is not
// shiny. IVs go by the trainer, effort values split 510 over the set's flagged stats (at most 255 each), and a
// member knowing Frustration has friendship 0.
Result<void> buildTowerFoeTeam(script::TowerWork &w, const script::Input::FacilitySets &data) {
	struct IvStep {
		std::uint16_t below;
		std::uint8_t ivs;
	};
	constexpr std::array<IvStep, 7> kIvs{{{100, 3}, {120, 6}, {140, 9}, {160, 12}, {180, 15}, {200, 18}, {220, 21}}};
	constexpr std::uint8_t kTopIvs = 31, kFullFriendship = 255;
	constexpr std::array<std::uint16_t, script::kTowerTeam> kReplacedItems{213, 157, 234, 217};
	constexpr unsigned kItemTries = 50, kEffortTotal = 510, kEffortMost = 255, kNatures = 25, kShinyBelow = 8,
					   kHalf = 16;
	constexpr std::uint16_t kFrustration = 218;
	constexpr std::uint8_t kSingle = 0, kDouble = 1;
	if (w.mode != kSingle && w.mode != kDouble) {
		return fail(std::format("132 0x28 in mode {} (two foes a battle) is not played", w.mode));
	}
	if (w.battle == 0 || w.battle > kSetBattles || w.partySize > script::kTowerTeam) {
		return fail(std::format("132 0x28 at battle {} with {} members", w.battle, w.partySize));
	}
	const std::uint16_t id = w.trainers[w.battle - 1u];
	if (id >= data.trainers.size() || data.trainers[id].sets.empty()) {
		return fail(std::format("132 0x28: trainer {} has no sets", id));
	}
	const formats::frontier::FacilityTrainer &trainer = data.trainers[id];
	std::vector<const formats::frontier::FacilitySet *> picked;
	unsigned itemTries = 0;
	while (picked.size() < w.partySize) {
		const std::uint16_t s = trainer.sets[script::towerDraw(w.random) % trainer.sets.size()];
		if (s >= data.sets.size()) {
			return fail(std::format("132 0x28: trainer {} names set {}, past the sets", id, s));
		}
		const formats::frontier::FacilitySet &set = data.sets[s];
		const auto has = [&](auto field) {
			return std::ranges::any_of(picked, [&](const auto *p) { return field(*p) == field(set); });
		};
		if (has([](const auto &p) { return p.species; })) {
			continue;
		}
		if (itemTries < kItemTries && set.item != 0 && has([](const auto &p) { return p.item; })) {
			++itemTries;
			continue;
		}
		picked.push_back(&set);
	}
	script::TowerFoe foe{id, trainer.trainerClass, {}};
	const std::uint32_t low = script::towerDraw(w.random);
	const std::uint32_t trainerId = low | std::uint32_t{script::towerDraw(w.random)} << kHalf;
	const auto ivStep = std::ranges::find_if(kIvs, [&](const IvStep &v) { return id < v.below; });
	const std::uint8_t ivs = ivStep == kIvs.end() ? kTopIvs : ivStep->ivs;
	for (std::size_t k = 0; k < picked.size(); ++k) {
		const formats::frontier::FacilitySet &set = *picked[k];
		script::TowerFoeMon &p = foe.team[k];
		p.species = set.species;
		p.form = set.form;
		p.item = itemTries >= kItemTries ? kReplacedItems[k] : set.item;
		p.moves = set.moves;
		p.trainerId = trainerId;
		const auto shiny = [&](std::uint32_t pid) {
			return ((trainerId >> kHalf ^ (trainerId & 0xFFFF) ^ pid >> kHalf ^ (pid & 0xFFFF)) & 0xFFFF) < kShinyBelow;
		};
		do {
			const std::uint32_t lo = script::towerDraw(w.random);
			p.personality = lo | std::uint32_t{script::towerDraw(w.random)} << kHalf;
		} while (p.personality % kNatures != set.nature || shiny(p.personality));
		p.ivs = ivs;
		const unsigned flagged = static_cast<unsigned>(std::popcount(set.effortStats));
		for (std::size_t stat = 0; stat < script::kTowerStats; ++stat) {
			p.effort[stat] = static_cast<std::uint8_t>(
				(set.effortStats >> stat & 1) != 0 ? std::min(kEffortTotal / flagged, kEffortMost) : 0);
		}
		p.friendship = std::ranges::contains(set.moves, kFrustration) ? 0 : kFullFriendship;
	}
	w.foes = {foe, script::TowerFoe{}};
	return {};
}

void addTower(Commands &c) {
	c.set(kTowerScene, onTowerScene);
}

}  // namespace pt::frontier
