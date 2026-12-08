#include "sim/battle.h"

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string>

#include "fs/tree.h"

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

// Move effects the turn plays (moves.md: the record's effect word), besides statChange's. Anything else is refused.
constexpr std::uint16_t plainDamage = 0, lowerAttack = 18, lowerDefence = 19;
constexpr std::uint16_t priorityDamage = 103;  // Quick Attack's: plain damage, the priority from the move record

// A stage scales a stat by tenths, rounded down (battle.md, "Stages"): 10/40 at stage 0 up to 40/10 at 12.
constexpr std::array<std::array<std::uint8_t, 2>, 13> stageRatio{{{10, 40},
                                                                  {10, 35},
                                                                  {10, 30},
                                                                  {10, 25},
                                                                  {10, 20},
                                                                  {10, 15},
                                                                  {10, 10},
                                                                  {15, 10},
                                                                  {20, 10},
                                                                  {25, 10},
                                                                  {30, 10},
                                                                  {35, 10},
                                                                  {40, 10}}};

std::uint32_t staged(std::uint32_t stat, std::uint8_t stage) {
	return stat * stageRatio[stage][0] / stageRatio[stage][1];
}

bool usable(const Battler &b, std::size_t slot) {
	return b.moves[slot] != 0 && b.pp[slot] > 0;
}

Result<const Move *> moveOf(const Data &data, std::uint16_t id) {
	if (id == 0 || id >= data.moves.size()) {
		return fail(std::format("battle: no move {}", id));
	}
	return &data.moves[id];
}

}  // namespace

// The slot a battler in Bide's turns must use, the first holding a move of effect 26 (battle.md, Bide).
std::optional<std::uint8_t> bideSlot(const Battler &b, const Data &data) {
	if ((b.condition & bideTurns) == 0) {
		return std::nullopt;
	}
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (b.moves[s] != 0 && b.moves[s] < data.moves.size() && data.moves[b.moves[s]].effect == bide) {
			return s;
		}
	}
	return std::nullopt;
}

bool statLowering(const Move &m) {
	return m.effect == lowerAttack || m.effect == lowerDefence;
}

std::optional<StatChange> statChange(const Move &m) {
	// battle.md, Stat-stage moves: the effects with a stat-stage script; the numbers between them are other scripts.
	switch (m.effect) {
	case 10: return StatChange{Attack, 1, true};
	case 11: return StatChange{Defence, 1, true};
	case 13: return StatChange{SpAttack, 1, true};
	case 16: return StatChange{Evasion, 1, true};
	case 18: return StatChange{Attack, -1, false};
	case 19: return StatChange{Defence, -1, false};
	case 20: return StatChange{Speed, -1, false};
	case 23: return StatChange{Accuracy, -1, false};
	case 24: return StatChange{Evasion, -1, false};
	case 50: return StatChange{Attack, 2, true};
	case 51: return StatChange{Defence, 2, true};
	case 52: return StatChange{Speed, 2, true};
	case 53: return StatChange{SpAttack, 2, true};
	case 54: return StatChange{SpDefence, 2, true};
	case 58: return StatChange{Attack, -2, false};
	case 59: return StatChange{Defence, -2, false};
	case 60: return StatChange{Speed, -2, false};
	case 62: return StatChange{SpDefence, -2, false};
	case 156: return StatChange{Defence, 1, true};  // Defense Curl
	case 211: return StatChange{SpAttack, 1, true, SpDefence};  // Calm Mind
	default: return std::nullopt;
	}
}

bool damaging(const Move &m) {
	return (m.effect == plainDamage || m.effect == priorityDamage || m.effect == paralysisChance ||
	        m.effect == confusionChance || m.effect == drain || m.effect == flinchChance || m.effect == recoil || m.effect == neverMiss || m.effect == poisonChance ||
	        m.effect == burnChance || m.effect == burnAndThaw || m.effect == stomp || m.effect == trap || m.effect == twister ||
	        m.effect == iceFang ||
	        (m.effect >= lowerChanceFirst && m.effect <= lowerChanceLast)) &&
	       m.kind != 2 &&
	       m.power > 0;
}

Result<bool> keptByAbility(const Battler &target, Stage stage) {
	constexpr std::uint8_t keenEye = 51, clearBody = 29, hyperCutter = 52, whiteSmoke = 73;
	if (target.ability == clearBody || target.ability == whiteSmoke || (target.ability == hyperCutter && stage == Attack)) {
		return fail(std::format("battle: lowering a stage of a battler with ability {} is not measured", target.ability));
	}
	return target.ability == keenEye && stage == Accuracy;
}

std::uint32_t orderSpeed(const Battler &b) {
	const std::uint32_t s = staged(b.speed, b.stages[Speed]);
	return (b.status & paralysed) != 0 ? s / 4 : s;
}

bool cannotMove(Lcg &rng, const Battler &b) {
	return (b.status & paralysed) != 0 && rng.next() % 4 == 0;  // 0x0224EC8F
}

Result<bool> chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	constexpr std::uint8_t sereneGrace = 32;
	if (user.ability == sereneGrace) {
		return fail("battle: a paralysis chance with Serene Grace is not measured");
	}
	// 0x022538B3, drawn before the target's HP and status are checked (battle.md, Paralysis).
	if (rng.next() % 100 >= move.effectChance || target.status != 0 || target.hp == 0) {
		return false;
	}
	constexpr std::uint8_t limber = 7, shieldDust = 19, synchronize = 28;
	if (target.ability == limber || target.ability == shieldDust) {
		return fail(std::format("battle: paralysis of a battler with ability {} is not measured", target.ability));
	}
	target.status |= paralysed;
	if (target.ability == synchronize && user.status == 0) {  // passed back to the user (battle.md, Paralysis)
		if (user.ability == limber) {
			return fail("battle: Synchronize's paralysis on a battler with Limber is not measured");
		}
		user.status |= paralysed;
	}
	return true;
}

bool staysFrozen(Lcg &rng, Battler &b, const Move &m) {
	if ((b.status & freezeBit) == 0) {
		return false;
	}
	if (rng.next() % 5 != 0 && m.effect != burnAndThaw && m.effect != flareBlitz) {  // 0x0224E92F
		return true;
	}
	b.status &= ~freezeBit;
	return false;
}

Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	constexpr std::uint8_t sereneGrace = 32, shieldDust = 19, magmaArmor = 40, ice = 15;
	if (user.ability == sereneGrace) {
		return fail("battle: a freeze chance with Serene Grace is not measured");
	}
	// Drawn before the target's HP is checked (battle.md, Freeze).
	if (rng.next() % 100 >= move.effectChance || target.hp == 0) {
		return false;
	}
	if (target.ability == magmaArmor || target.ability == shieldDust || target.types[0] == ice ||
	    target.types[1] == ice || target.status != 0) {
		return false;
	}
	target.status |= freezeBit;
	return true;
}

bool sleeps(Battler &b) {
	if ((b.status & sleepTurns) == 0) {
		return false;
	}
	b.status -= 1;
	return (b.status & sleepTurns) != 0;
}

std::uint16_t drained(const Battler &user, std::uint16_t dealt) {
	const std::uint16_t half = std::max<std::uint16_t>(1, dealt / 2);
	return std::min<std::uint16_t>(half, user.maxHp - user.hp);
}

Result<bool> hurtsItself(Lcg &rng, Battler &b, const formats::move::TypeTable &types) {
	if ((b.condition & confusionTurns) == 0) {
		return false;
	}
	b.condition -= 1;
	if ((b.condition & confusionTurns) == 0) {
		return false;  // snapped out, without a draw
	}
	if (rng.next() % 2 != 0) {  // 0x0224EBC5
		return false;
	}
	// A typeless physical hit of power 40 on itself, with a random factor and no critical draw (battle.md, Confusion).
	const Move self{.kind = 0, .power = 40, .type = 0xFF};
	const auto random = static_cast<std::uint8_t>(100 - rng.next() % 16);
	auto d = damage(b, b, self, types, false, random);
	if (!d) {
		return std::unexpected(d.error());
	}
	if (*d >= b.hp) {
		return fail("battle: a confused battler knocking itself out is not measured");
	}
	b.hp -= *d;
	return true;
}

Result<void> confuseTarget(Lcg &rng, Battler &target) {
	constexpr std::uint8_t ownTempo = 20;
	if (target.ability == ownTempo) {
		return fail("battle: confusing a battler with Own Tempo is not measured");
	}
	target.condition |= rng.next() % 4 + 2u;  // 0x02242C91
	return {};
}

Result<bool> chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target, const Move &move) {
	constexpr std::uint8_t sereneGrace = 32, shieldDust = 19, innerFocus = 39;
	if (user.ability == sereneGrace || target.ability == shieldDust || target.ability == innerFocus) {
		return fail(std::format("battle: a flinch chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance, 0x022538B3 (battle.md, Flinching).
	return rng.next() % 100 < move.effectChance && target.hp > 0;
}

Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	constexpr std::uint8_t sereneGrace = 32, shieldDust = 19;
	if (user.ability == sereneGrace || target.ability == shieldDust) {
		return fail(std::format("battle: a stat-drop chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	constexpr std::array<Stage, 6> stages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy};
	const Stage stage = stages[static_cast<std::size_t>(move.effect - lowerChanceFirst)];
	// The draw of a paralysis chance, 0x022538B3, before the target's HP is checked (battle.md, Stat drops by chance).
	if (rng.next() % 100 >= move.effectChance || target.hp == 0) {
		return false;
	}
	auto kept = keptByAbility(target, stage);
	if (!kept) {
		return std::unexpected(kept.error());
	}
	if (*kept || target.stages[stage] == 0) {
		return false;
	}
	--target.stages[stage];
	return true;
}

Result<bool> chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	constexpr std::uint8_t sereneGrace = 32;
	if (user.ability == sereneGrace) {
		return fail("battle: a burn or poison chance with Serene Grace is not measured");
	}
	const bool burn = move.effect != poisonChance;
	// The draw of a paralysis chance, 0x022538B3, before the target's HP is checked (battle.md, Burn and poison).
	if (rng.next() % 100 >= move.effectChance || target.hp == 0) {
		return false;
	}
	constexpr std::uint8_t immunity = 17, shieldDust = 19, synchronize = 28, waterVeil = 41, leafGuard = 102;
	const std::uint8_t keeps = burn ? waterVeil : immunity;
	if (target.ability == keeps || target.ability == leafGuard || target.ability == shieldDust) {
		return fail(std::format("battle: a burn or poison chance on a battler with ability {} is not measured",
		                        target.ability));
	}
	constexpr std::uint8_t poisonType = 3, steel = 8, fire = 10;
	const auto kept = [&](const Battler &b) {
		const auto is = [&](std::uint8_t type) { return b.types[0] == type || b.types[1] == type; };
		return burn ? is(fire) : is(poisonType) || is(steel);
	};
	if (target.status != 0 || kept(target)) {
		return false;
	}
	const std::uint32_t bit = burn ? burned : poisoned;
	target.status |= bit;
	if (target.ability == synchronize && user.status == 0) {  // passed back to the user, as paralysis (battle.md)
		if (kept(user) || user.ability == keeps || user.ability == leafGuard) {
			return fail("battle: Synchronize's burn or poison on a battler it cannot reach is not measured");
		}
		user.status |= bit;
	}
	return true;
}

Result<std::uint16_t> squeeze(Battler &b) {
	if ((b.condition & trapTurns) == 0 || b.hp == 0) {
		return std::uint16_t{0};
	}
	constexpr std::uint8_t magicGuard = 98;
	if (b.ability == magicGuard) {
		return fail("battle: a trap on a battler with Magic Guard is not measured");
	}
	b.condition -= 0x2000;
	if ((b.condition & trapTurns) == 0) {
		return std::uint16_t{0};  // let go, with no loss
	}
	return static_cast<std::uint16_t>(std::max(1, b.maxHp / 16));
}

void hold(Lcg &rng, Battler &target) {
	if (target.hp == 0 || (target.condition & trapTurns) != 0) {
		return;
	}
	const std::uint32_t turns = rng.next() % 4 + 3;  // 0x02242C91, the confusion and sleep length's draw
	target.condition |= turns << 13;
}

std::uint16_t residual(const Battler &b) {
	if (b.hp == 0 || (b.status & (poisoned | burned)) == 0) {
		return 0;
	}
	return static_cast<std::uint16_t>(std::max(1, b.maxHp / 8));  // battle.md, Burn and poison
}

Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	constexpr std::uint8_t sereneGrace = 32, shieldDust = 19;
	if (user.ability == sereneGrace || target.ability == shieldDust) {
		return fail(std::format("battle: a confusion chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance, 0x022538B3 (battle.md, Confusion).
	if (rng.next() % 100 >= move.effectChance || (target.condition & confusionTurns) != 0 || target.hp == 0) {
		return false;
	}
	auto r = confuseTarget(rng, target);
	if (!r) {
		return std::unexpected(r.error());
	}
	return true;
}

Result<bool> hits(const Battler &attacker, const Battler &defender, const Move &move, std::uint16_t draw) {
	if (move.accuracy == 0) {
		return fail("battle: a move without an accuracy (never misses?) is not measured");
	}
	const int stage = attacker.stages[Accuracy] - defender.stages[Evasion] + neutralStage;
	// The ratio by combined stage, in hundredths (battle.md, "Accuracy and evasion").
	constexpr std::array<std::uint16_t, 13> ratio{33, 36, 43, 50, 60, 75, 100, 133, 166, 200, 233, 266, 300};
	if (stage < 0 || stage > 12) {
		return fail(std::format("battle: combined accuracy stage {}", stage));
	}
	const std::uint32_t chance = move.accuracy * std::uint32_t{ratio[static_cast<std::size_t>(stage)]} / 100;
	return draw % 100 < std::min<std::uint32_t>(chance, 100);
}

namespace {

// The trainer AI's damage estimate for flags 1 and 7: no critical hit, the highest random factor (battle.md, flags).
Result<std::uint16_t> estimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data) {
	return damage(attacker, defender, m, data.types, false, 100);
}

// The trainer AI's damaging moves: a multi-hit move counts as one strike, and level damage as the level (battle.md,
// The enemy's choice: multi-hit and level damage).
bool aiDamaging(const Move &m) {
	return damaging(m) || (m.effect == multiHit && m.kind != 2 && m.power > 1) || m.effect == levelDamage ||
	       m.effect == sonicBoom;
}

Result<std::uint16_t> aiEstimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data) {
	if (m.effect == levelDamage) {
		return attacker.level;
	}
	if (m.effect == sonicBoom) {
		return 20;
	}
	return estimate(attacker, defender, m, data);
}

// The game's effectiveness flags for a move of type `attack` against `defender` (battle.md, The trainer's switch-out
// test): 2 super effective, 4 not very effective, 8 no effect, built row by row in the chart's order.
enum : std::uint8_t { superFlag = 2, weakFlag = 4, noneFlag = 8 };
std::uint8_t effectFlags(std::uint8_t attack, const std::array<std::uint8_t, 2> &defender, const TypeTable &types) {
	std::uint8_t flags = 0;
	for (const auto &row : types.rows) {
		if (row.attacker != attack || (row.defender != defender[0] && row.defender != defender[1])) {
			continue;
		}
		if (row.factor == 0) {
			flags = static_cast<std::uint8_t>((flags | noneFlag) & ~(superFlag | weakFlag));
		} else if (row.factor < 10) {
			flags = (flags & superFlag) != 0 ? static_cast<std::uint8_t>(flags & ~superFlag) : flags | weakFlag;
		} else if (row.factor > 10) {
			flags = (flags & weakFlag) != 0 ? static_cast<std::uint8_t>(flags & ~weakFlag) : flags | superFlag;
		}
	}
	return flags;
}

}  // namespace

bool untouched(const Move &move, const Battler &target, const TypeTable &types) {
	return (effectFlags(move.type, target.types, types) & noneFlag) != 0;
}

namespace {

bool superEffective(const Move &move, const Battler &defender, const TypeTable &types) {
	return (effectFlags(move.type, defender.types, types) & superFlag) != 0;
}

// The trainer AI's test whether to switch out, before its move choice (battle.md, The trainer's switch-out test): its
// tests in the game's order, with their draws. The reserve it switches to, if it does.
Result<std::optional<std::size_t>> switchTest(BattleState &state, const Data &data) {
	using Decision = std::optional<std::size_t>;
	if (state.reserves == 0) {
		return Decision{};
	}
	const Battler &self = state.battlers[1], &target = state.battlers[0];
	if ((self.condition & trapTurns) != 0) {
		return Decision{};  // held: no switch, and the test's first step (battle.md, Wrap and Bind)
	}
	const std::span<const Battler> reserves(state.reserve.data(), state.reserves);
	constexpr std::uint8_t shadowTag = 23, arenaTrap = 71, magnetPull = 42, wonderGuard = 25, levitate = 26,
	                       normalize = 96, steel = 8;
	if (target.ability == shadowTag || target.ability == arenaTrap || target.ability == wonderGuard ||
	    target.ability == levitate || target.ability == normalize ||
	    (target.ability == magnetPull && (self.types[0] == steel || self.types[1] == steel))) {
		return std::unexpected(Error{std::format(
			"battle: the trainer's switch-out test against ability {} is not measured", target.ability)});
	}
	for (const Battler &r : reserves) {
		if (r.item != 0 || r.ability == wonderGuard || r.ability == levitate || r.ability == normalize) {
			return std::unexpected(Error{"battle: the trainer's switch-out test with a reserve holding an item, or with "
			                             "Wonder Guard, Levitate or Normalize, is not measured"});
		}
	}
	auto moveAt = [&](std::uint16_t id) { return moveOf(data, id); };
	// Test c: every damaging move has no effect, and there are two or more.
	std::size_t useless = 0, touching = 0;
	std::array<bool, 4> effective{};
	bool any = false;
	for (std::size_t s = 0; s < 4; ++s) {
		if (self.moves[s] == 0) {
			continue;
		}
		auto m = moveAt(self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		const std::uint8_t flags = effectFlags((*m)->type, target.types, data.types);
		if ((*m)->power != 0) {
			((flags & noneFlag) != 0 ? useless : touching) += 1;
		}
		effective[s] = (flags & superFlag) != 0;
		any = any || effective[s];
	}
	if (touching == 0 && useless >= 2) {
		return std::unexpected(Error{"battle: the trainer's test of moves that cannot touch the opponent is not played"});
	}
	// The last move used on the battler, for the absorbing-ability test and test h.
	const Move *last = nullptr;
	if (state.lastMove != 0) {
		auto m = moveAt(state.lastMove);
		if (!m) {
			return std::unexpected(m.error());
		}
		last = (*m)->power != 0 ? *m : nullptr;
	}
	const auto unknown = [] {
		return std::unexpected(Error{"battle: the trainer's switch-out test after the player's switch is not measured"});
	};
	// The absorbing-ability test: with a super-effective move, 1 in 3 goes on.
	constexpr std::array<std::uint8_t, 3> absorbing{10, 11, 18};  // Volt Absorb, Water Absorb, Flash Fire
	const bool absorber = std::ranges::any_of(reserves, [&](const Battler &r) {
		return std::ranges::find(absorbing, r.ability) != absorbing.end();
	});
	if ((!any || state.rng.next() % 3 == 0) && absorber) {
		if (state.lastMoveUnknown) {
			return unknown();
		}
		constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 3> absorbs{{{10, 18}, {11, 11}, {13, 10}}};
		const auto ability = last == nullptr ? absorbs.end() : std::ranges::find(absorbs, last->type, &std::pair<std::uint8_t, std::uint8_t>::first);
		if (ability != absorbs.end() && self.ability != ability->second) {
			for (std::size_t r = 0; r < reserves.size(); ++r) {
				if (reserves[r].ability == ability->second && (state.rng.next() & 1) == 1) {
					return Decision{r};
				}
			}
		}
	}
	// Test e needs a sleeping Pokémon, which no battle here has. The stay-in test: each super-effective move keeps
	// the battler in 9 times in 10.
	for (std::size_t s = 0; s < 4; ++s) {
		if (effective[s] && state.rng.next() % 10 != 0) {
			return Decision{};
		}
	}
	// Test g: stages raised by 4 or more in all keep it in.
	int raised = 0;
	for (const std::uint8_t stage : self.stages) {
		raised += stage > neutralStage ? stage - neutralStage : 0;
	}
	if (raised >= 4) {
		return Decision{};
	}
	// Test h: a reserve that takes the last move with no effect (1 in 2), then one that resists it (1 in 3), and has a
	// move super effective against the opponent.
	std::vector<std::array<bool, 4>> hits;
	bool hitter = false;
	for (const Battler &r : reserves) {
		std::array<bool, 4> h{};
		for (std::size_t k = 0; k < 4; ++k) {
			if (r.moves[k] == 0) {
				continue;
			}
			auto m = moveAt(r.moves[k]);
			if (!m) {
				return std::unexpected(m.error());
			}
			h[k] = superEffective(**m, target, data.types);
			hitter = hitter || h[k];
		}
		hits.push_back(h);
	}
	if (hitter && state.lastMoveUnknown) {
		return unknown();
	}
	if (!hitter || last == nullptr) {
		return Decision{};
	}
	for (const auto &[flag, divisor] : {std::pair<std::uint8_t, std::uint32_t>{noneFlag, 2}, {weakFlag, 3}}) {
		for (std::size_t r = 0; r < reserves.size(); ++r) {
			if ((effectFlags(last->type, reserves[r].types, data.types) & flag) == 0) {
				continue;
			}
			for (const bool h : hits[r]) {
				if (h && state.rng.next() % divisor == 0) {
					return Decision{r};
				}
			}
		}
	}
	return Decision{};
}

// Every flag's rule is what battle_ai.py showed for moves of effects 0, 18 and 19; other effects are refused. When the
// switch-out test decides a switch, the reserve goes to `switchTo` and no move is chosen; without `switchTo` it is
// refused.
Result<std::uint8_t> chooseTrainer(BattleState &state, const Data &data, std::optional<std::size_t> *switchTo) {
	auto tested = switchTest(state, data);
	if (!tested) {
		return std::unexpected(tested.error());
	}
	if (*tested) {
		if (switchTo == nullptr) {
			return fail("battle: the trainer switches its Pokémon out, which step plays");
		}
		*switchTo = *tested;
		return 0;
	}
	for (int i = 0; i < 4; ++i) {
		state.rng.next();  // one per slot; nothing seen depended on them (battle.md, the trainer's draw 1)
	}
	auto scored = scoreMoves(state.rng, state.battlers[1], state.battlers[0], state.aiFlags, state.turns, data, nullptr,
	                         nullptr, state.chant[1] != 0, state.locked[0] != 0);
	if (!scored) {
		return std::unexpected(scored.error());
	}
	const std::array<int, 4> &score = *scored;
	const Battler &self = state.battlers[1];
	const int top = *std::max_element(score.begin(), score.end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (score[s] == top && self.moves[s] != 0) {
			tied[count++] = s;
		}
	}
	if (count == 0) {
		return fail("battle: the trainer has no move");
	}
	return tied[static_cast<std::size_t>(state.rng.next() % count)];
}

}  // namespace

Result<bool> inflict(Lcg &rng, Battler &target, const Move &move, const formats::move::TypeTable &types) {
	constexpr std::uint8_t insomnia = 15, vitalSpirit = 72, limber = 7, synchronize = 28, voltAbsorb = 10,
	                       motorDrive = 78;
	if (move.effect == putToSleep && (target.ability == insomnia || target.ability == vitalSpirit)) {
		return fail(std::format("battle: sleep on a battler with ability {} is not measured", target.ability));
	}
	if (move.effect == paralyse) {
		if (target.ability == limber || target.ability == synchronize || target.ability == voltAbsorb ||
		    target.ability == motorDrive) {
			return fail(std::format("battle: Thunder Wave on a battler with ability {} is not measured", target.ability));
		}
		if ((effectFlags(move.type, target.types, types) & noneFlag) != 0) {
			return fail("battle: Thunder Wave on a battler its type cannot touch is not measured");
		}
	}
	if (target.status != 0) {
		return false;
	}
	if (move.effect == putToSleep) {
		target.status = rng.next() % 4 + 2u;  // 0x02242C91, as confusion's length
	} else {
		target.status = paralysed;
	}
	return true;
}

namespace {


// The accuracy draw at the other battler; under the user's Lock-On a miss still hits (battle.md, Lock-On).
Result<bool> aimHits(BattleState &state, std::uint8_t who, const Move &m) {
	auto hit = hits(state.battlers[who], state.battlers[1 - who], m, state.rng.next());
	if (hit && state.locked[1 - who] != 0) {
		return true;
	}
	return hit;
}
Result<void> play(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn) {
	Battler &self = state.battlers[who];
	Battler &target = state.battlers[1 - who];
	auto found = moveOf(data, self.moves[slot]);
	if (!found) {
		return std::unexpected(found.error());
	}
	const Move &m = **found;
	if ((self.condition & confusionTurns) != 0 && self.status != 0) {
		return fail("battle: a battler both confused and with a status is not measured");
	}
	if ((self.condition & bideTurns) != 0 && ((self.condition & confusionTurns) != 0 || (self.status & sleepTurns) != 0)) {
		return fail("battle: Bide's turns of a battler confused or asleep are not measured");
	}
	if (turn.flinched[who] && self.status == freezeBit && (self.condition & confusionTurns) == 0) {
		if (staysFrozen(state.rng, self, m)) {
			turn.frozen[who] = true;
		}
	}
	if (turn.flinched[who]) {  // no PP used, no draw; one pair, as after a miss
		if ((self.status & ~freezeBit) != 0 || (self.condition & confusionTurns) != 0) {
			return fail("battle: a flinch of a battler with a status or confusion is not measured");
		}
		self.condition &= ~(bideLock | bideTurns);  // a flinch ends Bide (battle.md, Bide)
		state.rng.next();
		state.rng.next();
		return {};
	}
	if (sleeps(self)) {  // no PP used
		turn.slept[who] = true;
		state.rng.next();  // one pair after, as after a miss
		state.rng.next();
		return {};
	}
	if (staysFrozen(state.rng, self, m)) {  // no PP used
		turn.frozen[who] = true;
		state.rng.next();  // one pair after, as after a miss
		state.rng.next();
		return {};
	}
	auto hurt = hurtsItself(state.rng, self, data.types);
	if (!hurt) {
		return std::unexpected(hurt.error());
	}
	turn.hurtItself[who] = *hurt;
	if (*hurt || cannotMove(state.rng, self)) {  // no PP used
		turn.fullyParalysed[who] = !*hurt;
		self.condition &= ~(bideLock | bideTurns);  // full paralysis ends Bide (battle.md, Bide)
		state.rng.next();  // one pair after, as after a miss
		state.rng.next();
		return {};
	}
	Action a{.battler = who, .slot = slot, .move = self.moves[slot]};
	bool failed = false;  // landed without an effect: the draws after are a miss's
	// The PP comes off the first slot holding the move (battle.md, Double battles).
	const auto spent = static_cast<std::size_t>(std::find(self.moves.begin(), self.moves.end(), self.moves[slot]) -
	                                            self.moves.begin());
	const bool biding = m.effect == bide && (self.condition & bideTurns) != 0;  // no PP on its later turns
	if (self.pp[spent] == 0 && !biding) {
		return fail(std::format("battle: move {} chosen from slot {} while slot {} holds it without PP is not measured",
		                        a.move, slot, spent));
	}
	if (!biding) {
		self.pp[spent] -= 1;
	}
	const std::uint16_t hpBefore = target.hp;
	if (m.effect == multiHit) {
		if ((effectFlags(m.type, target.types, data.types) & noneFlag) != 0) {
			return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
		}
		// The count: 2 or 3 from one draw, else 2-5 from a second (battle.md, Multi-hit moves).
		const std::uint16_t first = state.rng.next() % 4;  // 0x022422D9
		const int count = first < 2 ? first + 2 : state.rng.next() % 4 + 2;  // 0x022422EB
		for (int i = 0; i < count && target.hp > 0; ++i) {
			// Lucky Chant on the target's side: the draw is still taken (battle.md, Lucky Chant).
			const bool critical = state.criticals && state.rng.next() % 16 == 0 && state.chant[1 - who] == 0;
			const auto random = static_cast<std::uint8_t>(100 - state.rng.next() % 16);
			if (i == 0) {  // accuracy once, at the first strike
				auto hit = aimHits(state, who, m);
				if (!hit) {
					return std::unexpected(hit.error());
				}
				a.hit = *hit;
				if (!a.hit) {
					break;
				}
			}
			auto d = damage(self, target, m, data.types, critical, random);
			if (!d) {
				return std::unexpected(d.error());
			}
			const std::uint16_t dealt = std::min(*d, target.hp);
			target.hp -= dealt;
			a.damage = static_cast<std::uint16_t>(a.damage + dealt);
			a.critical = a.critical || critical;
			a.strikes += 1;
			if (target.hp > 0) {
				state.rng.next();  // a pair after each strike
				state.rng.next();
			}
		}
	} else if (damaging(m)) {
		if (state.criticals) {
			// At stage 0 (battle.md, "Critical hits"); Lucky Chant ignores the draw (battle.md, Lucky Chant).
			a.critical = state.rng.next() % 16 == 0 && state.chant[1 - who] == 0;
		}
		const auto random = static_cast<std::uint8_t>(100 - state.rng.next() % 16);
		if (m.effect == neverMiss) {
			a.hit = true;  // no accuracy draw (battle.md, Swift)
		} else {
			auto hit = aimHits(state, who, m);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
		}
		if (a.hit) {
			auto d = damage(self, target, m, data.types, a.critical, random);
			if (!d) {
				return std::unexpected(d.error());
			}
			a.damage = std::min(*d, target.hp);
			target.hp -= a.damage;
			if (m.effect == drain && a.damage > 0) {
				constexpr std::uint8_t liquidOoze = 64;
				if (target.ability == liquidOoze) {
					return fail("battle: a drain move on a battler with Liquid Ooze is not measured");
				}
				a.drained = drained(self, a.damage);
				self.hp += a.drained;
			}
			if (m.effect == recoil && a.damage > 0) {
				constexpr std::uint8_t rockHead = 69, magicGuard = 98;
				a.recoiled = std::max<std::uint16_t>(1, a.damage / 4);  // battle.md, Recoil
				if (self.ability == rockHead || self.ability == magicGuard || a.recoiled >= self.hp) {
					return fail("battle: recoil with Rock Head or Magic Guard, or that knocks the user out, is not measured");
				}
				self.hp -= a.recoiled;
			}
		}
		const bool immune = (effectFlags(m.type, target.types, data.types) & noneFlag) != 0;
		if (m.effect == paralysisChance && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto paralysedNow = chanceToParalyse(state.rng, self, target, m);
			if (!paralysedNow) {
				return std::unexpected(paralysedNow.error());
			}
			a.paralysedTarget = *paralysedNow;
		}
		if (m.effect == confusionChance && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto confusedNow = chanceToConfuse(state.rng, self, target, m);
			if (!confusedNow) {
				return std::unexpected(confusedNow.error());
			}
			a.confusedTarget = *confusedNow;
		}
		if ((m.effect == poisonChance || m.effect == burnChance || m.effect == burnAndThaw) && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			Lcg peek = state.rng;
			if ((target.status & freezeBit) != 0 && peek.next() % 100 < m.effectChance) {
				return fail("battle: a burn chance passed on a frozen target is not measured: which comes first, the "
				            "burn or the thaw");
			}
			auto statusNow = chanceToBurnOrPoison(state.rng, self, target, m);
			if (!statusNow) {
				return std::unexpected(statusNow.error());
			}
			a.statusTarget = *statusNow;
		}
		if (m.effect >= lowerChanceFirst && m.effect <= lowerChanceLast && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto loweredNow = chanceToLower(state.rng, self, target, m);
			if (!loweredNow) {
				return std::unexpected(loweredNow.error());
			}
			a.lowered = *loweredNow;
		}
		if (m.effect == trap && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			hold(state.rng, target);
		}
		if (m.effect == iceFang && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto frozenNow = chanceToFreeze(state.rng, self, target, m);
			if (!frozenNow) {
				return std::unexpected(frozenNow.error());
			}
			a.statusTarget = *frozenNow;
		}
		if ((m.effect == flinchChance || m.effect == stomp || m.effect == twister || m.effect == iceFang) && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto flinchedNow = chanceToFlinch(state.rng, self, target, m);
			if (!flinchedNow) {
				return std::unexpected(flinchedNow.error());
			}
			turn.flinched[1 - who] = turn.flinched[1 - who] || *flinchedNow;
		}
		constexpr std::uint8_t fire = 10, normalize = 96;
		if (m.type == fire && a.damage > 0 && target.hp > 0 && (target.status & freezeBit) != 0) {
			if (self.ability == normalize) {
				return fail("battle: a Fire move with Normalize on a frozen target is not measured");
			}
			target.status &= ~freezeBit;  // a Fire hit thaws the target (battle.md, Freeze)
		}
	} else if (m.effect == levelDamage || m.effect == sonicBoom) {
		// One accuracy draw, no critical or random factor (battle.md, Fixed damage).
		auto hit = aimHits(state, who, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
		if ((effectFlags(m.type, target.types, data.types) & noneFlag) != 0) {
			return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
		}
		if (a.hit) {
			a.damage = std::min<std::uint16_t>(m.effect == sonicBoom ? 20 : self.level, target.hp);
			target.hp -= a.damage;
		}
	} else if (m.effect == putToSleep || m.effect == paralyse) {
		auto hit = aimHits(state, who, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
		if (a.hit) {
			auto landed = inflict(state.rng, target, m, data.types);
			if (!landed) {
				return std::unexpected(landed.error());
			}
			failed = !*landed;
			a.statusTarget = *landed;
		}
	} else if (m.effect == confuse) {
		auto hit = aimHits(state, who, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
		failed = (target.condition & confusionTurns) != 0;
		if (a.hit && !failed) {
			auto r = confuseTarget(state.rng, target);
			if (!r) {
				return std::unexpected(r.error());
			}
			a.confusedTarget = true;
		}
	} else if (const auto change = statChange(m)) {
		Battler &whose = change->self ? self : target;
		if (change->self) {
			a.hit = true;
		} else {
			auto hit = aimHits(state, who, m);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
		}
		bool kept = false;  // by the target's ability: the move still lands, with the same draws after
		if (!change->self && a.hit) {
			auto blocked = keptByAbility(target, change->stage);
			if (!blocked) {
				return std::unexpected(blocked.error());
			}
			kept = *blocked;
		}
		if (m.effect == 156) {
			self.condition |= curled;  // battle.md, Battlers
		}
		if (change->also != Hp && whose.stages[change->stage] == 12 && whose.stages[change->also] == 12) {
			failed = true;  // both at the limit: a miss's draws after, unlike one stage at its limit (battle.md, Stat stages)
		}
		if (a.hit && !kept) {
			// Each stage on its own: one at the limit does not stop the other (battle.md, Stat stages).
			for (const Stage st : {change->stage, change->also}) {
				if (st != Hp) {
					std::uint8_t &stage = whose.stages[st];
					stage = static_cast<std::uint8_t>(std::clamp(stage + change->amount, 0, 12));  // at the limit, no change
				}
			}
		}
	} else if (m.effect == teleport) {
		if (state.kind != Kind::Trainer) {
			return fail("battle: Teleport outside a trainer battle is not measured");
		}
		failed = true;  // no draw; it fails in a trainer battle (battle.md, Teleport)
		a.hit = true;
	} else if (m.effect == lockOn) {
		// No draw: its accuracy is 0 (battle.md, Lock-On).
		a.hit = true;
		state.locked[1 - who] = 2;
	} else if (m.effect == luckyChant) {
		// No draw; it fails while the side has it (battle.md, Lucky Chant).
		a.hit = true;
		failed = state.chant[who] != 0;
		if (!failed) {
			state.chant[who] = 5;
		}
	} else if (m.effect == bide) {
		// No draw on any of its turns (battle.md, Bide).
		a.hit = true;
		if (!biding) {
			self.condition |= bideLock | 0x200;
			state.stored[who] = 0;
		} else if (((self.condition -= 0x100) & bideTurns) == 0) {
			self.condition &= ~bideLock;
			if (state.stored[who] == 0) {
				failed = true;
			} else {
				constexpr std::uint8_t ghost = 7;
				if (target.types[0] == ghost || target.types[1] == ghost) {
					return fail("battle: Bide's release at a Ghost type is not measured");
				}
				a.damage = static_cast<std::uint16_t>(std::min<std::uint32_t>(2u * state.stored[who], target.hp));
				target.hp -= a.damage;
			}
		}
	} else {
		return fail(std::format("battle: move {} has effect {}, not measured", a.move, m.effect));
	}
	if ((target.condition & bideTurns) != 0) {
		state.stored[1 - who] = static_cast<std::uint16_t>(state.stored[1 - who] + (hpBefore - target.hp));
	}
	// After a move, two pairs from 0x0225B88F when it hit, one when it missed or had no effect, one draw when it
	// fainted the target (battle.md, Fainting); what they decide is not known.
	const bool none = damaging(m) && (effectFlags(m.type, target.types, data.types) & noneFlag) != 0;
	const int after = target.hp == 0 ? 1 : m.effect == multiHit || !a.hit || none || failed ? 2 : 4;
	for (int i = 0; i < after; ++i) {
		state.rng.next();
	}
	turn.actions.push_back(a);
	if (target.hp == 0) {
		state.over = true;
	}
	return {};
}

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'B', 'S'};
constexpr std::uint32_t kVersion = 16;

void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

std::uint64_t get(std::span<const std::uint8_t> in, std::size_t &at, int bytes) {
	std::uint64_t v = 0;
	for (int i = 0; i < bytes; ++i) {
		v |= std::uint64_t{in[at++]} << (8 * i);
	}
	return v;
}

// FNV-1a: catches damage, not tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t h = 2166136261u;
	for (std::uint8_t b : bytes) {
		h = (h ^ b) * 16777619u;
	}
	return h;
}

constexpr std::size_t kSize = 4 + 4 + 1 + 2 * battlerBytes + 4 + 4 + 1 + 4 + 1 + 1 + 1 + 1 + 5 * (battlerBytes + 1) + 1 + 2 + 1 + 1 + 2 * 2 + 2 + 2 + 4;

}  // namespace

Result<std::uint16_t> damage(const Battler &attacker, const Battler &defender, const Move &move,
                             const TypeTable &types, bool critical, std::uint8_t random, bool spread) {
	if (move.kind > 1 || move.power == 0) {
		return fail("battle: damage of a status move");
	}
	if (random < 85 || random > 100) {
		return fail(std::format("battle: a random factor of {}", random));
	}
	const bool physical = move.kind == 0;
	const Stage as = physical ? Attack : SpAttack, ds = physical ? Defence : SpDefence;
	std::uint8_t a = attacker.stages[as], d = defender.stages[ds];
	if (a > 12 || d > 12) {
		return fail("battle: a stage above 12");
	}
	// A critical hit ignores the attacker's lowered stage and the defender's raised one (battle.md, "Stages").
	if (critical) {
		a = std::max(a, neutralStage);
		d = std::min(d, neutralStage);
	}
	const std::uint64_t attack = staged(physical ? attacker.attack : attacker.spAttack, a);
	const std::uint64_t defence = staged(physical ? defender.defence : defender.spDefence, d);
	if (defence == 0) {
		return fail("battle: a defence of 0");
	}
	// Overgrow, Blaze, Torrent and Swarm raise their type's power by half at a third of the HP or less (battle.md,
	// Pinch abilities).
	constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 4> pinch{{{65, 12}, {66, 10}, {67, 11}, {68, 6}}};
	std::uint64_t power = move.power;
	for (const auto &[ability, type] : pinch) {
		if (attacker.ability == ability && move.type == type && attacker.hp <= attacker.maxHp / 3) {
			power = power * 15 / 10;
		}
	}
	std::uint64_t x = (attacker.level * 2u / 5 + 2) * power * attack / defence / 50;
	constexpr std::uint8_t guts = 62;
	if (attacker.ability == guts && attacker.status != 0) {
		return fail("battle: Guts with a status is not measured");
	}
	if (physical && (attacker.status & burned) != 0) {
		x /= 2;  // battle.md, Burn and poison
	}
	if (spread) {
		x = x * 3 / 4;
	}
	x += 2;
	if (critical) {
		x *= 2;
	}
	x = x * random / 100;
	if (move.type == attacker.types[0] || move.type == attacker.types[1]) {
		x = x * 15 / 10;
	}
	bool immune = false;
	for (const auto &row : types.rows) {
		if (row.attacker != move.type) {
			continue;
		}
		if (row.defender == defender.types[0] || row.defender == defender.types[1]) {
			x = x * row.factor / 10;
			immune = immune || row.factor == 0;
		}
	}
	if (x == 0 && !immune) {
		x = 1;
	}
	return static_cast<std::uint16_t>(std::min<std::uint64_t>(x, 0xFFFF));
}


namespace {

// The product of the chart's factors for `attack` against the defender's types, each row once, in tenths ×
// `start` / 10 at each step, as the game's helper multiplies (battle.md, The trainer's next Pokémon).
std::uint32_t typeScore(std::uint8_t attack, const std::array<std::uint8_t, 2> &defender, const TypeTable &types,
                        std::uint32_t start) {
	std::uint32_t score = start;
	for (const auto &row : types.rows) {
		if (row.attacker == attack && (row.defender == defender[0] || row.defender == defender[1])) {
			score = score * row.factor / 10;
		}
	}
	return score;
}

// The damage the trainer's AI expects a move to deal (battle.md, The trainer's next Pokémon): the fainted battler's
// level, stats, stages and types, the opponent's, no random factor and no critical hit.
std::uint32_t estimate(const Battler &attacker, const Battler &defender, const Move &move, const TypeTable &types) {
	const bool physical = move.kind == 0;
	const std::uint64_t attack =
		staged(physical ? attacker.attack : attacker.spAttack, attacker.stages[physical ? Attack : SpAttack]);
	const std::uint64_t defence =
		staged(physical ? defender.defence : defender.spDefence, defender.stages[physical ? Defence : SpDefence]);
	std::uint64_t x = attack * move.power * (attacker.level * 2u / 5 + 2);
	x = (defence == 0 ? 0 : x / defence) / 50 + 2;
	if (move.type == attacker.types[0] || move.type == attacker.types[1]) {
		x = x * 15 / 10;
	}
	for (const auto &row : types.rows) {
		if (row.attacker == move.type && (row.defender == defender.types[0] || row.defender == defender.types[1])) {
			x = x * row.factor / 10;
		}
	}
	return static_cast<std::uint32_t>(std::min<std::uint64_t>(x, 0xFFFFFFFF));
}

}  // namespace

Result<std::size_t> nextMember(std::span<const Battler> party, const Battler &fainted, const Battler &opponent,
                               const Data &data) {
	std::vector<std::size_t> left;
	for (std::size_t i = 0; i < party.size(); ++i) {
		if (party[i].hp > 0) {
			left.push_back(i);
		}
	}
	if (left.empty()) {
		return fail("battle: no member of the trainer's party can fight");
	}
	constexpr std::uint8_t levitate = 26, adaptability = 91, normalize = 96;
	if (fainted.item != 0 || opponent.item != 0 || fainted.ability == adaptability || fainted.ability == normalize ||
	    opponent.ability == levitate || fainted.stages[Attack] > 12 || fainted.stages[SpAttack] > 12 ||
	    opponent.stages[Defence] > 12 || opponent.stages[SpDefence] > 12) {
		return fail("battle: the trainer's estimate with a held item, Adaptability, Normalize, Levitate or a stage above "
		            "12 is not played");
	}
	for (const Battler &b : party) {
		for (const std::uint16_t m : b.moves) {
			if (m >= data.moves.size()) {
				return fail(std::format("battle: move {} is not in the data", m));
			}
		}
	}
	// Phase 1: the best type matchup, if it has a move that is super effective against the opponent.
	std::vector<std::size_t> standing = left;
	while (!standing.empty()) {
		std::size_t best = 0;
		std::uint32_t bestScore = 0;
		for (std::size_t k = 0; k < standing.size(); ++k) {
			const Battler &b = party[standing[k]];
			const std::uint32_t score =
				typeScore(b.types[0], opponent.types, data.types, 40) + typeScore(b.types[1], opponent.types, data.types, 40);
			if (k == 0 || score > bestScore) {
				best = k;
				bestScore = score;
			}
		}
		const Battler &b = party[standing[best]];
		for (const std::uint16_t m : b.moves) {
			if (m != 0 && superEffective(data.moves[m], opponent, data.types)) {
				return standing[best];
			}
		}
		standing.erase(standing.begin() + static_cast<std::ptrdiff_t>(best));
	}
	// Phase 2: the most damage from any one move; all 0 gives the first in order.
	std::size_t chosen = left.front();
	std::uint32_t most = 0;
	for (const std::size_t i : left) {
		for (const std::uint16_t m : party[i].moves) {
			const Move &move = data.moves[m];
			// Power 1 marks damage the formula does not give; status moves score nothing.
			if (m == 0 || move.kind > 1 || move.power <= 1) {
				continue;
			}
			const std::uint32_t hit = estimate(fainted, opponent, move, data.types);
			if (hit > most) {
				most = hit;
				chosen = i;
			}
		}
	}
	return chosen;
}

Result<Data> readData(const rom::Image &image) {
	const fs::Tree tree(image);
	auto archive = tree.archive("poketool/waza/pl_waza_tbl.narc");
	if (!archive) {
		return std::unexpected(archive.error());
	}
	Data data;
	data.moves.resize(archive->size());
	for (std::size_t i = 1; i < archive->size(); ++i) {  // member 0 is no move
		auto bytes = archive->member(i);
		auto m = bytes ? formats::move::readMove(*bytes) : Result<Move>(std::unexpected(bytes.error()));
		if (!m) {
			return fail(std::format("move {}: {}", i, m.error().message));
		}
		data.moves[i] = *m;
	}
	const auto &overlays = image.overlays();
	const auto ov = std::find_if(overlays.begin(), overlays.end(), [](const rom::Overlay &o) {
		return o.id == formats::move::typeTableOverlay;
	});
	if (ov == overlays.end() || ov->compressed) {
		return fail("battle: the type table's overlay is missing or compressed");
	}
	auto code = image.file(ov->fileId);
	if (!code) {
		return std::unexpected(code.error());
	}
	auto types = formats::move::readTypeTable(*code, formats::move::typeTableAddress - ov->ramAddress);
	if (!types) {
		return std::unexpected(types.error());
	}
	data.types = std::move(*types);
	if (lossRatesAddress < ov->ramAddress || !rom::fits(*code, lossRatesAddress - ov->ramAddress, data.lossRates.size())) {
		return fail("battle: the loss rates lie outside the type table's overlay");
	}
	std::copy_n(code->begin() + (lossRatesAddress - ov->ramAddress), data.lossRates.size(), data.lossRates.begin());
	auto personal = tree.archive("poketool/personal/pl_personal.narc");
	auto learnsets = tree.archive("poketool/personal/wotbl.narc");
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	if (!personal || !learnsets || !items) {
		return std::unexpected(!personal ? personal.error() : !learnsets ? learnsets.error() : items.error());
	}
	constexpr std::size_t speciesCount = 494;  // 0 and 1-493 (species.md)
	if (personal->size() < speciesCount || learnsets->size() < speciesCount) {
		return fail("battle: fewer species records or learnsets than species");
	}
	data.species.resize(speciesCount);
	data.learnsets.resize(speciesCount);
	for (std::size_t i = 1; i < speciesCount; ++i) {
		auto p = personal->member(i);
		auto record = p ? formats::readSpecies(*p, items->size()) : Result<formats::SpeciesRecord>(std::unexpected(p.error()));
		auto l = learnsets->member(i);
		auto learned = l ? formats::readLearnset(*l, data.moves.size())
		                 : Result<std::vector<formats::LearnedMove>>(std::unexpected(l.error()));
		if (!record || !learned) {
			return fail(std::format("species {}: {}", i, (!record ? record.error() : learned.error()).message));
		}
		data.species[i] = *record;
		data.learnsets[i] = std::move(*learned);
	}
	auto growth = tree.archive("poketool/personal/pl_growtbl.narc");
	if (!growth) {
		return std::unexpected(growth.error());
	}
	for (std::size_t i = 0; i < growth->size(); ++i) {
		auto m = growth->member(i);
		auto table = m ? formats::readExperienceTable(*m) : Result<formats::ExperienceTable>(std::unexpected(m.error()));
		if (!table) {
			return fail(std::format("growth table {}: {}", i, table.error().message));
		}
		data.growth.push_back(*table);
	}
	auto records = tree.archive("poketool/trainer/trdata.narc");
	auto parties = tree.archive("poketool/trainer/trpoke.narc");
	if (!records || !parties) {
		return std::unexpected(!records ? records.error() : parties.error());
	}
	if (records->size() != parties->size()) {
		return fail("battle: the trainer and party archives differ in size");
	}
	std::uint8_t classes = 0;
	for (std::size_t i = 0; i < records->size(); ++i) {
		auto r = records->member(i);
		auto t = r ? formats::trainer::readTrainer(*r) : Result<formats::trainer::Trainer>(std::unexpected(r.error()));
		auto p = parties->member(i);
		auto party = t && p ? formats::trainer::readParty(*p, *t)
		                    : Result<std::vector<formats::trainer::Member>>(std::unexpected(Error{"unread"}));
		if (!t || !party) {
			return fail(std::format("trainer {}: {}", i, (!t ? t.error() : party.error()).message));
		}
		classes = std::max<std::uint8_t>(classes, static_cast<std::uint8_t>(t->trainerClass + 1));
		data.trainers.push_back(*t);
		data.parties.push_back(std::move(*party));
	}
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size() || classGendersAddress < arm9.ramAddress ||
	    !rom::fits(image.bytes().subspan(arm9.romOffset, arm9.size), classGendersAddress - arm9.ramAddress, classes)) {
		return fail("battle: the trainer class table lies outside the ARM9 code");
	}
	const auto table = image.bytes().subspan(arm9.romOffset + (classGendersAddress - arm9.ramAddress), classes);
	data.classGenders.assign(table.begin(), table.end());
	if (prizeRatesAddress < ov->ramAddress || !rom::fits(*code, prizeRatesAddress - ov->ramAddress, classes)) {
		return fail("battle: the prize rates lie outside the type table's overlay");
	}
	const auto rates = code->subspan(prizeRatesAddress - ov->ramAddress, classes);
	data.prizeRates.assign(rates.begin(), rates.end());
	return data;
}

namespace {

// Stats from base stats, IVs, effort values, level and nature (personality mod 25) (battle.md, The wild Pokémon and
// Experience). The base stats are kept in the order HP, attack, defence, speed, special attack, special defence, as
// the IVs.
void setStats(Battler &b, const formats::SpeciesRecord &record) {
	auto part = [&](std::size_t i) { return 2u * record.baseStats[i] + (b.ivs >> (5 * i) & 31u) + b.effort[i] / 4u; };
	b.maxHp = static_cast<std::uint16_t>(part(0) * b.level / 100 + b.level + 10);
	std::array<std::uint16_t *, 5> stats{&b.attack, &b.defence, &b.speed, &b.spAttack, &b.spDefence};
	const std::uint32_t nature = b.personality % 25, raised = nature / 5, lowered = nature % 5;
	for (std::uint32_t i = 0; i < 5; ++i) {
		std::uint32_t v = part(i + 1) * b.level / 100 + 5;
		if (raised != lowered) {
			v = i == raised ? v * 11 / 10 : i == lowered ? v * 9 / 10 : v;
		}
		*stats[i] = static_cast<std::uint16_t>(v);
	}
}

// A Pokémon's battle fields from its species, level, personality and IVs (battle.md, "The wild Pokémon"): stats with
// no effort values and the nature personality mod 25, full HP, and `moves` or else the last four learnt by the level.
Result<Battler> built(std::uint16_t species, std::uint8_t level, std::uint32_t personality, std::uint32_t ivs,
                      const std::optional<std::array<std::uint16_t, 4>> &moves, const Data &data) {
	const formats::SpeciesRecord &record = data.species[species];
	Battler b;
	b.species = species;
	b.level = level;
	b.types = record.types;
	b.personality = personality;
	b.ivs = ivs;
	b.ability = abilityOf(record, personality);
	setStats(b, record);
	b.hp = b.maxHp;
	std::vector<std::uint16_t> known;
	if (moves) {
		for (const std::uint16_t m : *moves) {
			if (m != 0) {
				known.push_back(m);
			}
		}
	} else {
		for (const formats::LearnedMove &m : data.learnsets[species]) {
			if (m.level <= level && std::find(known.begin(), known.end(), m.move) == known.end()) {
				known.push_back(m.move);
			}
		}
	}
	const std::size_t from = known.size() > 4 ? known.size() - 4 : 0;
	for (std::size_t i = from; i < known.size(); ++i) {
		const std::uint16_t id = known[i];
		if (id >= data.moves.size()) {
			return fail(std::format("battle: no move {}", id));
		}
		b.moves[i - from] = id;
		b.pp[i - from] = data.moves[id].pp;
	}
	return b;
}

}  // namespace

Result<Battler> wildPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data) {
	if (species == 0 || species >= data.species.size() || species >= data.learnsets.size() || level == 0 ||
	    level > 100) {
		return fail(std::format("battle: no wild species {} at level {}", species, level));
	}
	const std::uint32_t nature = field.next() / 0xA3Eu;
	std::uint32_t personality = 0;
	for (int tries = 0;; ++tries) {
		if (tries == 1 << 20) {
			return fail("battle: no personality value with the drawn nature");
		}
		const std::uint32_t low = field.next();
		personality = low | std::uint32_t{field.next()} << 16;
		if (personality % 25 == nature) {
			break;
		}
	}
	const std::uint32_t ivs = (field.next() & 0x7FFFu) | (field.next() & 0x7FFFu) << 15;
	field.next();  // always one more (returns to 0x02077F1F); what it decides is not known
	return built(species, level, personality, ivs, std::nullopt, data);
}

Result<Battler> givenPokemon(Lcg &field, std::uint16_t species, std::uint8_t level, const Data &data) {
	if (species == 0 || species >= data.species.size() || species >= data.learnsets.size() || level == 0 ||
	    level > 100) {
		return fail(std::format("battle: no given species {} at level {}", species, level));
	}
	const std::uint32_t low = field.next();
	const std::uint32_t personality = low | std::uint32_t{field.next()} << 16;
	const std::uint32_t ivs = (field.next() & 0x7FFFu) | (field.next() & 0x7FFFu) << 15;
	return built(species, level, personality, ivs, std::nullopt, data);
}

Result<std::vector<Battler>> trainerParty(std::uint16_t trainer, const Data &data) {
	if (trainer >= data.trainers.size() || trainer >= data.parties.size()) {
		return fail(std::format("battle: no trainer {}", trainer));
	}
	const formats::trainer::Trainer &t = data.trainers[trainer];
	if (t.trainerClass >= data.classGenders.size()) {
		return fail(std::format("battle: trainer {}'s class {} is past the class table", trainer, t.trainerClass));
	}
	std::vector<Battler> party;
	for (const formats::trainer::Member &m : data.parties[trainer]) {
		const std::string which = std::format("battle: trainer {}'s species {}", trainer, m.species);
		if (m.form != 0 || m.byte1 != 0) {
			return fail(which + ": a form or byte 1, which are not measured");
		}
		if (m.species == 0 || m.species >= data.species.size() || m.species >= data.learnsets.size() || m.level == 0 ||
		    m.level > 100) {
			return fail(which + std::format(" at level {} is not one of the ROM's", m.level));
		}
		Lcg seeded{static_cast<std::uint32_t>(m.difficulty + m.level + m.species + trainer)};
		std::uint16_t drawn = 0;
		for (std::uint8_t i = 0; i < t.trainerClass; ++i) {
			drawn = seeded.next();
		}
		const std::uint32_t personality =
			std::uint32_t{drawn} << 8 | (data.classGenders[t.trainerClass] == 1 ? 0x78u : 0x88u);
		const std::uint32_t iv = m.difficulty * 31u / 255u;
		std::uint32_t ivs = 0;
		for (int i = 0; i < 6; ++i) {
			ivs |= iv << (5 * i);
		}
		auto b = built(m.species, static_cast<std::uint8_t>(m.level), personality, ivs, m.moves, data);
		if (!b) {
			return std::unexpected(b.error());
		}
		b->item = m.item;
		party.push_back(*b);
	}
	if (party.empty()) {
		return fail(std::format("battle: trainer {} has no Pokémon", trainer));
	}
	return party;
}

std::uint8_t abilityOf(const formats::SpeciesRecord &species, std::uint32_t personality) {
	return species.abilities[1] != 0 && personality % 2 == 1 ? species.abilities[1] : species.abilities[0];
}

namespace {

// The player's run, after the enemy's choice (battle.md, Running).
Result<Turn> run(BattleState &state, std::uint8_t enemySlot, const Data &data, Turn turn) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.stages[Speed] != neutralStage || foe.stages[Speed] != neutralStage) {
		return fail("battle: running with a speed stage is not measured");
	}
	if (self.speed == foe.speed) {
		return fail("battle: running at equal speeds is not measured");
	}
	BattleState next = state;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws (0x0224C6D5)
	}
	bool away = self.ability == runAway || self.speed > foe.speed;
	if (!away) {
		const std::uint32_t odds = (self.speed * 128u / foe.speed + 30u * next.escapes) & 0xFF;
		away = next.rng.next() % 256 < odds;
		next.escapes += 1;
	}
	if (away) {
		next.over = next.ran = true;
		state = std::move(next);
		return turn;
	}
	next.rng.next();  // a pair after the failed run (0x0225B88F)
	next.rng.next();
	auto r = play(next, 1, enemySlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	state = std::move(next);
	return turn;
}

// After an action that is not a move (a failed ball, an item): one pair, the enemy's move, the closing pair, as after a
// failed run.
Result<Turn> enemyAlone(BattleState &state, BattleState next, std::uint8_t enemySlot, const Data &data, Turn turn) {
	next.rng.next();  // 0x0225B88F
	next.rng.next();
	auto r = play(next, 1, enemySlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	state = std::move(next);
	return turn;
}

// A ball's catch value, or why it cannot be thrown; checked before the enemy's choice draws.
Result<std::uint32_t> throwable(const BattleState &state, std::uint16_t ball, const Data &data) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.speed == foe.speed || self.stages[Speed] != neutralStage || foe.stages[Speed] != neutralStage) {
		return fail("battle: a ball at equal speeds or with a speed stage is not measured");
	}
	if (foe.species >= data.species.size()) {
		return fail(std::format("battle: no species {}", foe.species));
	}
	return catchValue(foe, ball, data.species[foe.species].catchRate, 0);
}

// The player's ball, after the enemy's choice (battle.md, Catching): the turn's opening draws, a draw a shake until
// one fails or four pass, then as a failed run.
Result<Turn> thrown(BattleState &state, std::uint16_t ball, std::uint32_t value, std::uint8_t enemySlot,
                    const Data &data, Turn turn) {
	BattleState next = state;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws (0x0224C6D5)
	}
	Turn::Throw t{.ball = ball};
	if (ball != masterBall && value >= 255) {
		t.shakes = 4;
	} else {
		const std::uint16_t below = ball == masterBall ? 0x4103 : shakeThreshold(value);
		while (t.shakes < 4 && next.rng.next() < below) {  // 0x0224A939
			++t.shakes;
		}
	}
	t.caught = ball == masterBall || t.shakes == 4;
	turn.thrown = t;
	if (t.caught) {
		next.over = next.caught = true;
		next.turns += 1;
		state = std::move(next);
		return turn;
	}
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

// An item on the fighter (battle.md, Healing items): healed as it is chosen, then the turn's opening draws and the
// enemy's move alone.
Result<Turn> healed(BattleState &state, std::uint16_t hp, std::uint8_t enemySlot, const Data &data, Turn turn) {
	BattleState next = state;
	Battler &self = next.battlers[0];
	const std::uint16_t given = std::min<std::uint16_t>(hp, static_cast<std::uint16_t>(self.maxHp - self.hp));
	self.hp = static_cast<std::uint16_t>(self.hp + given);
	turn.healed = given;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws (0x0224C6D5)
	}
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

// The player's switch, after the enemy's choice (battle.md, Switching): the newcomer in, one pair, the enemy's move.
Result<Turn> switched(BattleState &state, const Battler &newcomer, std::uint8_t enemySlot, const Data &data, Turn turn) {
	state.lastMoveUnknown = true;
	BattleState next = state;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws (0x0224C6D5)
	}
	next.battlers[0] = newcomer;
	next.battlers[0].stages.fill(neutralStage);
	next.locked = {};  // a lock on or by the one leaving ends (battle.md, Lock-On)
	next.battlers[0].condition = 0;
	next.battlers[1].condition &= ~trapTurns;  // its trapper gone (battle.md, Wrap and Bind)
	next.rng.next();  // the newcomer's ability pass (0x0225B88F)
	next.rng.next();
	auto r = play(next, 1, enemySlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	state = std::move(next);
	return turn;
}

// The player's move after the reserve `index` comes in, as the player's own switch the other way round (battle.md,
// The trainer's switch out): the turn's opening draws, the newcomer's ability pass, the player's move, the closing pair.
Result<Turn> enemySwitched(BattleState &state, std::size_t index, std::uint8_t playerSlot, const Data &data, Turn turn) {
	BattleState next = state;
	const Battler newcomer = next.reserve[index];
	if (next.battlers[0].speed == next.battlers[1].speed || next.battlers[0].speed == newcomer.speed) {
		return fail("battle: the trainer's switch out at equal speeds is not measured");
	}
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws (0x0224C6D5)
	}
	const std::uint8_t member = next.reserveMember[index];
	// The one going out keeps its HP and PP and takes its place again among the reserves, in party order.
	next.reserve[index] = next.battlers[1];
	next.reserve[index].stages.fill(neutralStage);
	next.reserve[index].condition = 0;
	next.reserveMember[index] = next.enemyMember;
	for (std::size_t i = index; i + 1 < next.reserves && next.reserveMember[i] > next.reserveMember[i + 1]; ++i) {
		std::swap(next.reserve[i], next.reserve[i + 1]);
		std::swap(next.reserveMember[i], next.reserveMember[i + 1]);
	}
	for (std::size_t i = index; i > 0 && next.reserveMember[i - 1] > next.reserveMember[i]; --i) {
		std::swap(next.reserve[i], next.reserve[i - 1]);
		std::swap(next.reserveMember[i], next.reserveMember[i - 1]);
	}
	next.battlers[1] = newcomer;
	next.battlers[1].stages.fill(neutralStage);
	next.locked = {};  // a lock on or by the one leaving ends (battle.md, Lock-On)
	next.battlers[1].condition = 0;
	next.battlers[0].condition &= ~trapTurns;  // its trapper gone (battle.md, Wrap and Bind)
	next.enemyMember = member;
	next.lastMove = 0;
	next.lastMoveUnknown = false;
	next.rng.next();  // the newcomer's ability pass (0x0225B88F)
	next.rng.next();
	auto r = play(next, 0, playerSlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	if (!turn.actions.empty() && turn.actions.back().battler == 0) {
		next.lastMove = turn.actions.back().move;
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	turn.enemySwitched = member;
	state = std::move(next);
	return turn;
}

}  // namespace

Result<std::uint32_t> prize(std::uint16_t trainer, const Data &data) {
	if (trainer == 0 || trainer >= data.trainers.size() || trainer >= data.parties.size() || data.parties[trainer].empty()) {
		return fail(std::format("battle: trainer {} has no party to pay a prize by", trainer));
	}
	const std::uint8_t cls = data.trainers[trainer].trainerClass;
	if (cls >= data.prizeRates.size()) {
		return fail(std::format("battle: trainer class {} has no prize rate", cls));
	}
	return std::uint32_t{data.prizeRates[cls]} * 4 * data.parties[trainer].back().level;
}

std::uint32_t moneyLost(std::span<const Battler> party, std::uint8_t badges, std::uint32_t money, const Data &data) {
	std::uint32_t level = 1;
	for (const Battler &b : party) {
		if (b.species != 0) {
			level = std::max<std::uint32_t>(level, b.level);
		}
	}
	const std::uint32_t loss = std::uint32_t{data.lossRates[static_cast<std::size_t>(std::popcount(badges))]} * 4 * level;
	return std::min(loss, money);
}

Result<Gain> gain(Battler &winner, const Battler &foe, Kind kind, const Data &data, bool traded, std::uint8_t share) {
	if (winner.species == 0 || winner.species >= data.species.size() || foe.species == 0 ||
	    foe.species >= data.species.size() || winner.species >= data.learnsets.size()) {
		return fail(std::format("battle: no species record for {} or {}", winner.species, foe.species));
	}
	const formats::SpeciesRecord &record = data.species[winner.species], &foes = data.species[foe.species];
	if (record.growthRate >= data.growth.size()) {
		return fail(std::format("battle: no growth table {}", record.growthRate));
	}
	const formats::ExperienceTable &table = data.growth[record.growthRate];
	Battler next = winner;
	Gain g;
	g.experience = std::uint32_t{foes.experienceYield} * foe.level / 7 / std::max<std::uint32_t>(share, 1);
	if (kind == Kind::Trainer) {
		g.experience = g.experience * 3 / 2;
	}
	if (traded) {
		g.experience = g.experience * 3 / 2;
	}
	next.experience = std::min(next.experience + g.experience, table[100]);
	unsigned total = 0;
	for (std::uint8_t e : next.effort) {
		total += e;
	}
	for (std::size_t i = 0; i < 6 && total < 510; ++i) {
		const unsigned add = std::min({unsigned(foes.effortYield >> (2 * i) & 3u), 510u - total, 255u - next.effort[i]});
		next.effort[i] = static_cast<std::uint8_t>(next.effort[i] + add);
		total += add;
	}
	while (next.level < 100 && next.experience >= table[next.level + 1u]) {
		next.level += 1;
		g.levels += 1;
		const std::uint16_t oldMax = next.maxHp;
		setStats(next, record);
		if (next.hp > 0) {
			next.hp = static_cast<std::uint16_t>(std::min<unsigned>(next.hp + unsigned(next.maxHp) - oldMax, next.maxHp));
		}
		for (const formats::LearnedMove &m : data.learnsets[next.species]) {
			if (m.level != next.level || std::find(next.moves.begin(), next.moves.end(), m.move) != next.moves.end()) {
				continue;
			}
			if (m.move >= data.moves.size()) {
				return fail(std::format("battle: no move {}", m.move));
			}
			const auto empty = std::find(next.moves.begin(), next.moves.end(), std::uint16_t{0});
			if (empty == next.moves.end()) {
				continue;  // the game asks which move to forget: not played (O44)
			}
			*empty = m.move;
			next.pp[static_cast<std::size_t>(empty - next.moves.begin())] = data.moves[m.move].pp;
			g.learnt.push_back(m.move);
		}
	}
	winner = std::move(next);
	return g;
}

Result<std::uint32_t> catchValue(const Battler &foe, std::uint16_t ball, std::uint8_t rate, std::uint32_t status) {
	std::uint32_t tenths = 0;
	switch (ball) {
	case masterBall:
	case pokeBall: tenths = 10; break;
	case greatBall: tenths = 15; break;
	case ultraBall: tenths = 20; break;
	default: return fail(std::format("battle: the catch rate of ball {} is not measured", ball));
	}
	if (foe.maxHp == 0 || foe.hp > foe.maxHp) {
		return fail("battle: a catch needs an HP within a maximum above 0");
	}
	std::uint32_t a = rate * tenths / 10 * (3u * foe.maxHp - 2u * foe.hp) / (3u * foe.maxHp);
	if ((status & (sleepBits | freezeBit)) != 0) {
		a *= 2;
	} else if ((status & otherStatusBits) != 0) {
		a = a * 3 / 2;
	}
	return a;
}

std::uint16_t shakeThreshold(std::uint32_t value) {
	const auto root = [](std::uint32_t n) {
		std::uint32_t r = 0;
		while ((r + 1) * (r + 1) <= n) {
			++r;
		}
		return r;
	};
	const std::uint32_t q = root(root(16711680u / std::max<std::uint32_t>(value, 1)));
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(1048560u / q, 0xFFFF));
}

Result<void> sendIn(BattleState &state, const Battler &newcomer, std::uint8_t side) {
	if (side > 1 || (side == 1 && state.kind != Kind::Trainer) || !state.over || state.ran ||
	    state.battlers[side].hp != 0 || state.battlers[1 - side].hp == 0 || newcomer.hp == 0) {
		return fail("battle: a Pokémon is sent in only after its side's fainted, to one able to fight");
	}
	state.battlers[side] = newcomer;
	state.battlers[side].stages.fill(neutralStage);
	state.locked = {};  // a lock on or by the one leaving ends (battle.md, Lock-On)
	state.battlers[side].condition = 0;
	state.battlers[1 - side].condition &= ~trapTurns;  // its trapper gone (battle.md, Wrap and Bind)
	if (side == 1) {
		state.lastMove = 0;
		state.lastMoveUnknown = false;
	}
	state.over = false;
	state.rng.next();  // its ability pass (0x0225B88F)
	state.rng.next();
	return {};
}

Result<std::uint8_t> sendInNext(BattleState &state, const Data &data) {
	if (state.reserves == 0) {
		return fail("battle: the trainer has no Pokémon left to send in");
	}
	auto picked = state.reserves == 1 ? Result<std::size_t>{0} :
	              nextMember(std::span<const Battler>(state.reserve.data(), state.reserves), state.battlers[1],
	                         state.battlers[0], data);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	const std::size_t at = *picked;
	const std::uint8_t member = state.reserveMember[at];
	BattleState next = state;
	if (auto r = sendIn(next, state.reserve[at], 1); !r) {
		return std::unexpected(r.error());
	}
	for (std::size_t i = at; i + 1 < next.reserves; ++i) {
		next.reserve[i] = next.reserve[i + 1];
		next.reserveMember[i] = next.reserveMember[i + 1];
	}
	next.reserves -= 1;
	next.reserve[next.reserves] = {};
	next.reserveMember[next.reserves] = 0;
	next.enemyMember = member;
	state = std::move(next);
	return member;
}

Result<std::uint8_t> chooseEnemy(BattleState &state, const Data &data) {
	if (state.kind == Kind::Trainer) {
		return chooseTrainer(state, data, nullptr);
	}
	const Battler &self = state.battlers[1];
	std::array<std::uint8_t, 4> slots{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (usable(self, s)) {
			slots[count++] = s;
		}
	}
	if (count == 0) {
		return fail("battle: the wild Pokémon has no move with PP");
	}
	return slots[static_cast<std::size_t>(state.rng.next() % count)];
}

Result<Turn> step(BattleState &state, const TurnInput &input, const Data &data) {
	if (state.over) {
		return fail("battle: the battle is over");
	}
	if (input.run && state.kind == Kind::Trainer) {
		return fail("battle: running from a trainer battle is not played");
	}
	if (input.ball && (input.run || input.switchTo || state.kind == Kind::Trainer)) {
		return fail("battle: a ball is thrown only alone, in a wild battle");
	}
	const int actions = (input.run ? 1 : 0) + (input.switchTo ? 1 : 0) + (input.ball ? 1 : 0) + (input.heal ? 1 : 0);
	if (actions > 1) {
		return fail("battle: a run, a switch, a ball and an item are each a turn's whole action");
	}
	if (input.heal) {
		const Battler &self = state.battlers[0], &foe = state.battlers[1];
		if (self.speed == foe.speed || self.stages[Speed] != neutralStage || foe.stages[Speed] != neutralStage) {
			return fail("battle: an item at equal speeds or with a speed stage is not measured");
		}
		if (*input.heal > 0 && (self.hp == 0 || self.hp >= self.maxHp)) {
			return fail("battle: an item heals only a fighter that is hurt and standing");
		}
	}
	std::uint32_t value = 0;
	if (input.ball) {
		auto v = throwable(state, *input.ball, data);
		if (!v) {
			return std::unexpected(v.error());
		}
		value = *v;
	}
	if (input.switchTo && (input.run || state.kind == Kind::Trainer || input.switchTo->hp == 0)) {
		return fail("battle: a switch is played only alone, in a wild battle, to a Pokémon able to fight");
	}
	if (!input.run && !input.switchTo && !input.ball && !input.heal && (input.playerSlot > 3 || !usable(state.battlers[0], input.playerSlot))) {
		return fail(std::format("battle: the player's slot {} has no move with PP", input.playerSlot));
	}
	for (const Battler &b : state.battlers) {
		if (b.item != 0) {
			return fail(std::format("battle: held items are not played (species {} holds item {})", b.species, b.item));
		}
		constexpr std::uint8_t quickFeet = 95, magicGuard = 98;
		if ((b.status & ~(paralysed | sleepTurns | poisoned | burned | freezeBit)) != 0 ||
		    (b.status != 0 && (b.ability == quickFeet || b.ability == magicGuard))) {
			return fail(std::format("battle: status {:#x} of species {} with ability {} is not played", b.status,
			                        b.species, b.ability));
		}
		if ((b.condition & ~(confusionTurns | curled | trapTurns | bideLock | bideTurns)) != 0) {
			return fail(std::format("battle: condition {:#x} of species {} is not played", b.condition, b.species));
		}
		if ((b.status != 0 || b.condition != 0) && actions > 0) {
			return fail("battle: a run, a switch, a ball or an item with a status condition is not measured");
		}
	}
	Turn turn;
	std::optional<std::size_t> enemySwitch;
	// A battler in Bide's turns is not asked: its AI makes no draw (battle.md, Bide).
	const auto enemyLocked = bideSlot(state.battlers[1], data);
	auto chosen = enemyLocked ? Result<std::uint8_t>(*enemyLocked)
	              : state.kind == Kind::Trainer ? chooseTrainer(state, data, &enemySwitch)
	                                            : chooseEnemy(state, data);
	if (!chosen) {
		return std::unexpected(chosen.error());
	}
	if (enemySwitch) {
		if (input.enemySlot || input.run || input.switchTo || input.ball || input.heal) {
			return fail("battle: the trainer's switch out with a forced move or the player's run, switch, ball or item "
			            "is not measured");
		}
		return enemySwitched(state, *enemySwitch, input.playerSlot, data, std::move(turn));
	}
	turn.enemyChoice = *chosen;
	std::uint8_t enemySlot = *chosen;
	if (input.enemySlot) {
		if (*input.enemySlot > 3 || !usable(state.battlers[1], *input.enemySlot)) {
			return fail(std::format("battle: the enemy has no move with PP in slot {}", *input.enemySlot));
		}
		enemySlot = *input.enemySlot;
	}
	if (input.run) {
		return run(state, enemySlot, data, std::move(turn));
	}
	if (input.heal) {
		return healed(state, *input.heal, enemySlot, data, std::move(turn));
	}
	if (input.ball) {
		return thrown(state, *input.ball, value, enemySlot, data, std::move(turn));
	}
	if (input.switchTo) {
		return switched(state, *input.switchTo, enemySlot, data, std::move(turn));
	}
	std::array<std::uint8_t, 2> slot{bideSlot(state.battlers[0], data).value_or(input.playerSlot), enemySlot};
	std::array<int, 2> priority{};
	for (std::size_t who = 0; who < 2; ++who) {
		auto m = moveOf(data, state.battlers[who].moves[slot[who]]);
		if (!m) {
			return std::unexpected(m.error());
		}
		priority[who] = (*m)->priority;
	}
	// Equal speeds draw at every sort of the battlers by speed (battle.md, Turn order).
	// The order compares speeds with their stages (battle.md, Turn order).
	const std::uint32_t speed0 = orderSpeed(state.battlers[0]);
	const std::uint32_t speed1 = orderSpeed(state.battlers[1]);
	const bool tie = speed0 == speed1;
	std::uint8_t first = 0;
	if (priority[0] != priority[1]) {
		// No tie draw in this sort; the later sorts by speed still draw (battle.md, Turn order).
		first = priority[0] > priority[1] ? 0 : 1;
	} else if (!tie) {
		first = speed0 > speed1 ? 0 : 1;
	} else {
		first = state.rng.next() % 2 == 0 ? 0 : 1;  // 0x022535C7: even, the player first
	}
	for (int i = 0; i < 4; ++i) {
		state.rng.next();  // the turn's opening draws (0x0224C6D5); what they decide is not known
	}
	for (std::uint8_t who : {first, static_cast<std::uint8_t>(1 - first)}) {
		if (tie) {
			state.rng.next();  // the sort before each action
		}
		auto r = play(state, who, slot[who], data, turn);
		if (!r) {
			return std::unexpected(r.error());
		}
		if (who == 0 && !turn.actions.empty() && turn.actions.back().battler == 0) {
			state.lastMove = turn.actions.back().move;  // missed or not
			state.lastMoveUnknown = false;
		}
		if (state.over) {
			if (who == first) {
				state.rng.next();  // the fainted side's action, not made
			}
			state.rng.next();  // the turn's end, one draw
			state.turns += 1;
			return turn;
		}
	}
	// Poison and burn, then a trap, at the turn's end, battler by battler in the turn's order, with no draw (battle.md,
	// Burn and poison; Wrap and Bind).
	for (std::uint8_t who : {first, static_cast<std::uint8_t>(1 - first)}) {
		Battler &b = state.battlers[who];
		const std::uint16_t lost = residual(b);
		if (lost >= b.hp && lost > 0) {
			return fail("battle: a faint from poison or a burn is not measured");
		}
		b.hp = static_cast<std::uint16_t>(b.hp - lost);
		turn.residual[who] = lost;
		auto squeezed = squeeze(b);
		if (!squeezed) {
			return std::unexpected(squeezed.error());
		}
		if (*squeezed >= b.hp && *squeezed > 0) {
			return fail("battle: a faint from a trap is not measured");
		}
		b.hp = static_cast<std::uint16_t>(b.hp - *squeezed);
		turn.squeezed[who] = *squeezed;
	}
	for (std::uint8_t &left : state.chant) {
		if (left != 0) {
			--left;  // battle.md, Lucky Chant
		}
	}
	for (std::uint8_t &left : state.locked) {
		if (left != 0) {
			--left;  // battle.md, Lock-On
		}
	}
	if (tie) {
		state.rng.next();  // two sorts at the turn's end, before its closing pair, and one after
		state.rng.next();
	}
	state.rng.next();  // the turn's closing pair (0x0225B88F)
	state.rng.next();
	if (tie) {
		state.rng.next();
	}
	state.turns += 1;
	return turn;
}

void saveBattler(std::vector<std::uint8_t> &out, const Battler &b) {
	put(out, b.species, 2);
	put(out, b.types[0], 1);
	put(out, b.types[1], 1);
	put(out, b.level, 1);
	for (std::uint16_t v : {b.attack, b.defence, b.speed, b.spAttack, b.spDefence}) {
		put(out, v, 2);
	}
	put(out, b.hp, 2);
	put(out, b.maxHp, 2);
	for (std::uint16_t m : b.moves) {
		put(out, m, 2);
	}
	out.insert(out.end(), b.pp.begin(), b.pp.end());
	out.insert(out.end(), b.stages.begin(), b.stages.end());
	put(out, b.personality, 4);
	put(out, b.ivs, 4);
	put(out, b.item, 2);
	put(out, b.ability, 1);
	put(out, b.status, 4);
	put(out, b.condition, 4);
	put(out, b.experience, 4);
	out.insert(out.end(), b.effort.begin(), b.effort.end());
	put(out, b.trainerId, 4);
	for (std::uint16_t ch : b.nickname) {
		put(out, ch, 2);
	}
}

Result<Battler> loadBattler(std::span<const std::uint8_t> bytes, std::size_t &at) {
	if (at > bytes.size() || bytes.size() - at < battlerBytes) {
		return fail("a battler is cut off");
	}
	Battler b;
	b.species = static_cast<std::uint16_t>(get(bytes, at, 2));
	b.types[0] = static_cast<std::uint8_t>(get(bytes, at, 1));
	b.types[1] = static_cast<std::uint8_t>(get(bytes, at, 1));
	b.level = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::uint16_t *v : {&b.attack, &b.defence, &b.speed, &b.spAttack, &b.spDefence}) {
		*v = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	b.hp = static_cast<std::uint16_t>(get(bytes, at, 2));
	b.maxHp = static_cast<std::uint16_t>(get(bytes, at, 2));
	for (std::uint16_t &m : b.moves) {
		m = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint8_t &p : b.pp) {
		p = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	for (std::uint8_t &st : b.stages) {
		st = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (st > 12) {
			return fail("a battler has a stage above 12");
		}
	}
	b.personality = static_cast<std::uint32_t>(get(bytes, at, 4));
	b.ivs = static_cast<std::uint32_t>(get(bytes, at, 4));
	b.item = static_cast<std::uint16_t>(get(bytes, at, 2));
	b.ability = static_cast<std::uint8_t>(get(bytes, at, 1));
	b.status = static_cast<std::uint32_t>(get(bytes, at, 4));
	b.condition = static_cast<std::uint32_t>(get(bytes, at, 4));
	b.experience = static_cast<std::uint32_t>(get(bytes, at, 4));
	for (std::uint8_t &e : b.effort) {
		e = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	b.trainerId = static_cast<std::uint32_t>(get(bytes, at, 4));
	for (std::uint16_t &ch : b.nickname) {
		ch = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	if (b.hp > b.maxHp) {
		return fail("a battler has more HP than its maximum");
	}
	return b;
}

BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed, bool criticals) {
	BattleState s{.kind = kind, .battlers = {player, enemy}, .rng = {seed}, .criticals = criticals};
	const int sorts = player.speed == enemy.speed ? 1 : 0;  // a speed sort before the ability pass and after it
	for (int i = 0; i < 4 + sorts + 2 + sorts; ++i) {  // four as the battle opens (0x022542D7), the pass's two (0x0225B88F)
		s.rng.next();
	}
	return s;
}

std::vector<std::uint8_t> save(const BattleState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	out.reserve(kSize);
	put(out, kVersion, 4);
	put(out, static_cast<std::uint8_t>(s.kind), 1);
	for (const Battler &b : s.battlers) {
		saveBattler(out, b);
	}
	put(out, s.rng.state, 4);
	put(out, s.aiFlags, 4);
	put(out, s.criticals ? 1 : 0, 1);
	put(out, s.turns, 4);
	put(out, s.over ? 1 : 0, 1);
	put(out, s.escapes, 1);
	put(out, s.ran ? 1 : 0, 1);
	put(out, s.reserves, 1);
	for (std::size_t i = 0; i < s.reserve.size(); ++i) {
		saveBattler(out, s.reserve[i]);
		put(out, s.reserveMember[i], 1);
	}
	put(out, s.enemyMember, 1);
	put(out, s.lastMove, 2);
	put(out, s.lastMoveUnknown ? 1 : 0, 1);
	put(out, s.caught ? 1 : 0, 1);
	for (std::uint16_t v : s.stored) {
		put(out, v, 2);
	}
	for (std::uint8_t v : s.chant) {
		put(out, v, 1);
	}
	for (std::uint8_t v : s.locked) {
		put(out, v, 1);
	}
	put(out, checksum(out), 4);
	return out;
}

Result<BattleState> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() != kSize || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a battle state");
	}
	std::size_t at = bytes.size() - 4;
	if (get(bytes, at, 4) != checksum(bytes.first(bytes.size() - 4))) {
		return fail("the battle state is damaged");
	}
	at = 4;
	if (get(bytes, at, 4) != kVersion) {
		return fail("a battle state of another version");
	}
	BattleState s;
	const auto kind = get(bytes, at, 1);
	if (kind > 1) {
		return fail("the battle state has an unknown kind");
	}
	s.kind = static_cast<Kind>(kind);
	for (Battler &b : s.battlers) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		b = *read;
	}
	s.rng.state = static_cast<std::uint32_t>(get(bytes, at, 4));
	s.aiFlags = static_cast<std::uint32_t>(get(bytes, at, 4));
	const auto criticals = get(bytes, at, 1);
	s.turns = static_cast<std::uint32_t>(get(bytes, at, 4));
	const auto over = get(bytes, at, 1);
	s.escapes = static_cast<std::uint8_t>(get(bytes, at, 1));
	const auto ran = get(bytes, at, 1);
	s.reserves = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::size_t i = 0; i < s.reserve.size(); ++i) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		s.reserve[i] = *read;
		s.reserveMember[i] = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	s.enemyMember = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.lastMove = static_cast<std::uint16_t>(get(bytes, at, 2));
	const auto unknown = get(bytes, at, 1);
	const auto caught = get(bytes, at, 1);
	for (std::uint16_t &v : s.stored) {
		v = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint8_t &v : s.chant) {
		v = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (v > 5) {
			return fail("the battle state has a Lucky Chant past 5 turns");
		}
	}
	for (std::uint8_t &v : s.locked) {
		v = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (v > 2) {
			return fail("the battle state has a Lock-On past 2 turns");
		}
	}
	if (unknown > 1 || caught > 1 || (caught == 1 && (over == 0 || ran == 1))) {
		return fail("the battle state has a damaged flag");
	}
	s.lastMoveUnknown = unknown == 1;
	if (s.reserves > s.reserve.size()) {
		return fail("the battle state has more reserves than a party holds");
	}
	if (criticals > 1 || over > 1 || ran > 1 || (ran == 1 && over == 0)) {
		return fail("the battle state has a damaged flag");
	}
	s.criticals = criticals == 1;
	s.over = over == 1;
	s.ran = ran == 1;
	s.caught = caught == 1;
	return s;
}

Result<std::array<int, 4>> scoreMoves(Lcg &rng, const Battler &self, const Battler &target, std::uint32_t flags,
                                      std::uint32_t turn,
                                      const Data &data, const Battler *partner, const Battler *targetPartner,
                                      bool chanting, bool targetLocked) {
	std::array<int, 4> score{};
	std::array<const Move *, 4> moves{};
	for (std::size_t s = 0; s < 4; ++s) {
		if (self.moves[s] == 0) {
			score[s] = -1;
			continue;
		}
		if (self.pp[s] == 0) {
			return fail("battle: a trainer's move without PP is not measured");
		}
		auto m = moveOf(data, self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		const std::uint16_t e = (*m)->effect;
		if (!aiDamaging(**m) && !statChange(**m) && e != confuse && e != putToSleep && e != paralyse && e != bide &&
		    e != luckyChant && e != lockOn && e != teleport) {
			return fail(std::format("battle: the trainer AI with a move of effect {} is not measured", (*m)->effect));
		}
		if (e == recoil) {
			return fail("battle: the trainer AI with a recoil move is not measured");
		}
		if ((e == luckyChant || e == lockOn || e == teleport) && (flags & ~0xA3u) != 0) {
			return fail("battle: the trainer AI with Lucky Chant, Lock-On or Teleport under flags past 0, 1, 5 and 7 "
			            "is not measured");
		}
		constexpr std::uint16_t seismicToss = 69, nightShade = 101;
		if (e == levelDamage && self.moves[s] != seismicToss && self.moves[s] != nightShade) {
			return fail(std::format("battle: the trainer AI with move {} of effect 87 is not measured", self.moves[s]));
		}
		if (e == sonicBoom && self.moves[s] != 49) {
			return fail(std::format("battle: the trainer AI with move {} of effect 130 is not measured", self.moves[s]));
		}
		if ((e == multiHit || e == levelDamage || e == sonicBoom) &&
		    (untouched(**m, target, data.types) || target.ability == 25)) {
			return fail("battle: the trainer AI with a multi-hit or level-damage move at a target it cannot touch, or "
			            "at Wonder Guard, is not measured");
		}
		if (e == neverMiss && (flags & ~0xA3u) != 0) {
			return fail("battle: the trainer AI with a move of effect 17 under flags past 0, 1, 5 and 7 is not measured");
		}
		constexpr std::uint8_t ghost = 7, wonderGuard = 25;
		if (e == bide && ((flags & ~0x87u) != 0 || target.types[0] == ghost || target.types[1] == ghost ||
		                  target.ability == wonderGuard)) {
			return fail("battle: the trainer AI with Bide under flags past 0, 1, 2 and 7, or at a Ghost type or Wonder "
			            "Guard, is not measured");
		}
		if (e == lowerChanceFirst + 2 && (flags >> 2 & 1) != 0) {
			return fail("battle: trainer AI flag 2 with a speed-drop chance (effect 70) is not measured");
		}
		if ((*m)->effect == drain && (flags >> 2 & 1) != 0 && typeScore((*m)->type, target.types, data.types, 40) <= 20) {
			return fail("battle: trainer AI flag 2 with a resisted drain move is not measured");
		}
		constexpr std::array<std::uint8_t, 6> blocks{15, 72, 7, 10, 78, 98};  // abilities flag 0 reads (battle.md, Sleep)
		if ((e == putToSleep || e == paralyse) &&
		    (std::ranges::contains(blocks, target.ability) ||
		     (e == paralyse && (effectFlags((*m)->type, target.types, data.types) & noneFlag) != 0))) {
			return fail(std::format("battle: the trainer AI with effect {} on ability {} or an immune type is not "
			                        "measured", e, target.ability));
		}
		constexpr std::uint8_t ownTempo = 20;
		if ((*m)->effect == confuse && ((flags & (1u << 2 | 1u << 8 | 1u << 10)) != 0 || target.ability == ownTempo)) {
			return fail("battle: the trainer AI with a confusing move under flag 2, 8 or 10, or on Own Tempo, is not "
			            "measured");
		}
		const auto change = statChange(**m);
		if (change && change->also != Hp && (flags >> 3 & 1) != 0) {
			return fail("battle: trainer AI flag 3 with Calm Mind is not measured");
		}
		if (change && change->self && (flags >> 2 & 1) != 0) {
			// Flag 2's blocks for a raise are not measured (O90).
			return fail(std::format("battle: trainer AI flag 2 with a move of effect {} is not measured", (*m)->effect));
		}
		if (change && !change->self && (flags >> 2 & 1) != 0) {
			// Flag 2 reads the class of the target's main move, which is not measured: only a target whose damaging
			// moves are all physical (battle.md, Flag 2).
			for (const std::uint16_t id : target.moves) {
				if (id != 0 && id < data.moves.size() && data.moves[id].kind == 1 && data.moves[id].power > 0) {
					return fail("battle: trainer AI flag 2 with a stat drop at a target with a special move is not "
					            "measured");
				}
			}
			if (change->stage == SpAttack ||
			    (change->stage == Speed && orderSpeed(self) == orderSpeed(target))) {
				return fail("battle: trainer AI flag 2 with a special attack drop, or a speed drop at equal speeds, is "
				            "not measured");
			}
		}
		if (change && !statLowering(**m)) {
			constexpr std::uint8_t simple = 86, noGuard = 99;
			const bool aim = change->stage == Accuracy || change->stage == Evasion;
			if (self.ability == simple || (aim && (self.ability == noGuard || target.ability == noGuard))) {
				return fail(std::format("battle: the trainer AI with ability {} or {} and a stat move is not measured",
				                        self.ability, target.ability));
			}
		}
		moves[s] = *m;
		score[s] = 100;
	}
	std::array<std::uint16_t, 4> estimated{};
	std::uint16_t best = 0;
	for (std::size_t s = 0; s < 4; ++s) {
		if (moves[s] != nullptr && aiDamaging(*moves[s])) {
			auto d = aiEstimate(self, target, *moves[s], data);
			if (!d) {
				return std::unexpected(d.error());
			}
			estimated[s] = *d;
			best = std::max(best, *d);
		}
	}
	// Flag 7's strongest move is at least as strong as the partner's moves too (battle.md, Flag 7 and Quick Attack).
	std::uint16_t strongest = best;
	for (std::size_t s = 0; partner != nullptr && s < 4; ++s) {
		auto m = partner->moves[s] == 0 ? Result<const Move *>(nullptr) : moveOf(data, partner->moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		if (*m != nullptr && (*m)->effect == levelDamage && partner->moves[s] != 69 && partner->moves[s] != 101) {
			return fail(std::format("battle: the trainer AI beside move {} of effect 87 is not measured",
			                        partner->moves[s]));
		}
		if (*m != nullptr && ((*m)->effect == levelDamage || ((*m)->power > 0 && (*m)->kind != 2))) {
			if ((*m)->effect == levelDamage && untouched(**m, target, data.types)) {
				return fail("battle: the trainer AI beside a level-damage move its target's type blocks is not "
				            "measured");
			}
			auto d = aiEstimate(*partner, target, **m, data);
			if (!d) {
				return std::unexpected(d.error());
			}
			strongest = std::max(strongest, *d);
		}
	}
	if ((flags >> 7 & 1) != 0 && best == 0) {
		for (const Move *m : moves) {
			if (m != nullptr && statChange(*m) && !statLowering(*m)) {
				// Flag 7 is measured with a stat move beside a damaging one only (O90).
				return fail("battle: trainer AI flag 7 with only status moves is not measured");
			}
		}
	}
	auto chance = [&](std::size_t s, std::uint8_t threshold, int change) {
		const bool passed = (rng.next() & 0xFF) >= threshold;
		if (passed) {
			score[s] += change;
		}
		return passed;
	};
	for (std::uint32_t flag = 0; flag < 32; ++flag) {
		if ((flags >> flag & 1) == 0) {
			continue;
		}
		switch (flag) {
		case 2:
		case 4:
		case 6:
		case 8: break;  // nothing, for these effects
		case 0:
		case 1:
		case 3:
		case 5:
		case 7:
		case 9:
		case 10: break;
		default: return fail(std::format("battle: trainer AI flag {} is not measured", flag));
		}
		for (std::size_t s = 0; s < 4; ++s) {
			const Move *m = moves[s];
			if (m == nullptr) {
				continue;
			}
			const bool lowers = statLowering(*m), status = !aiDamaging(*m);
			switch (flag) {
			case 0:
				if (m->effect == confuse && (target.condition & confusionTurns) != 0) {
					score[s] -= 5;  // battle.md, Confusion
				}
				if ((m->effect == putToSleep || m->effect == paralyse) && target.status != 0) {
					score[s] -= 10;  // battle.md, Sleep
				}
				if (m->effect == teleport) {
					score[s] -= 10;  // battle.md, Teleport
				}
				if (m->effect == luckyChant && chanting) {
					score[s] -= 10;  // battle.md, Lucky Chant
				}
				if (m->effect == lockOn && (targetLocked || self.ability == 99 || target.ability == 99)) {  // No Guard
					score[s] -= 10;  // battle.md, Lock-On
				}
				// A stat move that cannot change anything (battle.md, The enemy's choice: stat-stage moves).
				if (const auto change = statChange(*m)) {
					if (change->also != Hp && self.stages[change->also] == 12 && self.stages[change->stage] != 12) {
						score[s] -= 8;  // battle.md, Calm Mind
					} else if (change->self ? self.stages[change->stage] == 12 : target.stages[change->stage] == 0) {
						score[s] -= 10;
					} else if (!change->self) {
						auto blocked = keptByAbility(target, change->stage);
						if (!blocked) {
							return std::unexpected(blocked.error());
						}
						score[s] -= *blocked ? 10 : 0;
					}
				}
				break;
			case 2: {
				if (m->effect == bide && self.hp * 100u / self.maxHp <= 90) {
					score[s] -= 2;  // battle.md, Bide
				}
				const auto change = statChange(*m);
				if (!change || change->self) {
					break;
				}
				// The stat-drop blocks (battle.md, Flag 2).
				const std::uint32_t own = self.hp * 100u / self.maxHp, theirs = target.hp * 100u / target.maxHp;
				switch (change->stage) {
				case Attack:
					if (target.stages[Attack] != neutralStage) {
						score[s] -= own > 90 ? 1 : 2;
						if (target.stages[Attack] <= 3) {
							chance(s, 50, -2);
						}
					}
					score[s] -= theirs <= 70 ? 2 : 0;
					break;
				case Defence:
				case SpDefence:
				case Evasion:
					if (own < 70 || target.stages[change->stage] <= 3) {
						chance(s, 50, -2);
					}
					score[s] -= theirs <= 70 ? 2 : 0;
					break;
				case Speed:
					if (orderSpeed(target) > orderSpeed(self)) {
						chance(s, 70, 2);
					} else {
						score[s] -= 3;
					}
					break;
				case Accuracy:
					if (own < 70 || theirs <= 70) {
						chance(s, 100, -1);
					}
					if (self.stages[Accuracy] <= 4) {
						chance(s, 80, -2);
					}
					if (own <= 70 && target.stages[Accuracy] != neutralStage) {
						if (own < 40 || theirs < 40) {
							score[s] -= 2;
						} else {
							chance(s, 70, -2);
						}
					}
					break;
				default: break;
				}
				break;
			}
			case 1:
				if (!status) {
					// A knock-out, or else a weaker move's −1 (battle.md, Flag 1).
					if (estimated[s] >= target.hp) {
						score[s] += m->effect == priorityDamage ? 6 : 4;  // a knock-out first: +2 more
					} else if (estimated[s] < best) {
						score[s] -= 1;
					} else if (typeScore(m->type, target.types, data.types, 40) == 160) {
						return fail("battle: trainer AI flag 1 with a four-times effective move short of a knock-out is "
						            "not measured");
					}
				}
				break;
			case 3:
				// The first turn only, the set-up effects of its list (battle.md, Flag 3).
				if (turn == 0 && (statChange(*m) || m->effect == confuse || m->effect == paralyse)) {
					chance(s, 80, 2);
				}
				break;
			case 5:
				if (status) {
					chance(s, 100, 2);
				}
				break;
			case 7: {
				if (lowers || status || estimated[s] == 0) {
					break;
				}
				// Effectiveness as 40 × the chart's factors: 20 a half, 10 a quarter, 80 double, 160 four times
				// (battle.md, Flag 7).
				const std::uint32_t effect = typeScore(m->type, target.types, data.types, 40);
				const bool chart = m->effect != levelDamage && m->effect != sonicBoom;  // (battle.md, Flag 7)
				if (effect == 10 && chart) {
					return fail(std::format("battle: trainer AI flag 7 with a move of effectiveness {}/40 is not measured",
					                        effect));
				}
				if (chart && effect == 20) {
					if (targetPartner == nullptr) {
						return fail("battle: trainer AI flag 7 with a resisted move outside a double battle is not measured");
					}
					// No draw for a knock-out, or with the target's ally at 0% of its HP (battle.md, Flag 7).
					const bool allyGone = targetPartner->maxHp == 0 || targetPartner->hp * 100u / targetPartner->maxHp == 0;
					if (estimated[s] < target.hp && !allyGone) {
						chance(s, 64, -1);
					}
				}
				// The strongest move's bonus; without it, the super-effective one (battle.md, Flag 7).
				const bool bonus = estimated[s] == strongest && chance(s, m->effect == priorityDamage ? 50 : 128, 1);
				if (!bonus && chart && (effect == 80 || effect == 160)) {
					chance(s, effect == 80 ? 100 : 64, 1);
				}
				break;
			}
			case 9: score[s] += 5; break;
			case 10: {
				// The effects of its list (battle.md, Flag 10).
				constexpr std::array<std::uint16_t, 12> listed{1, 18, 19, 23, 24, 49, 58, 59, 60, 62, 66, 67};
				if (std::ranges::contains(listed, m->effect)) {
					chance(s, 128, 2);
				}
				break;
			}
			default: break;
			}
		}
	}
	return score;
}

}  // namespace pt::sim::battle
