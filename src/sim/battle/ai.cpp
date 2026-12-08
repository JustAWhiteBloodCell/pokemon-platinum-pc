#include "sim/battle/ai.h"

#include <algorithm>
#include <format>
#include <vector>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

}  // namespace

namespace {

// The trainer AI's damage estimate for flags 1 and 7: no critical hit, the highest random factor (battle.md, flags).
Result<std::uint16_t> estimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data) {
	return damage(attacker, defender, m, data.types, false, randomTop);
}

}  // namespace

namespace {

// The trainer AI's damaging moves: a multi-hit move counts as one strike, and level damage as the level (battle.md,
// The enemy's choice: multi-hit and level damage).
bool aiDamaging(const Move &m) {
	return damaging(m) || (m.effect == effect::multiHit && m.kind != kind::status && m.power > 1) || m.effect == effect::levelDamage ||
	       m.effect == effect::sonicBoom;
}

}  // namespace

namespace {

Result<std::uint16_t> aiEstimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data) {
	if (m.effect == effect::levelDamage) {
		return attacker.level;
	}
	if (m.effect == effect::sonicBoom) {
		return sonicBoomDamage;
	}
	return estimate(attacker, defender, m, data);
}

}  // namespace

namespace {

// The switch-out test's numbers (battle.md, The trainer's switch-out test): moves that cannot touch, 1 in 3 going on
// to the absorbing-ability test, 9 in 10 staying in for each super-effective move, and the stages raised that keep it
// in.
constexpr int uselessMoves = 2;
constexpr std::uint32_t absorbOdds = 3, stayOdds = 10;
constexpr int raisedStages = 4;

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
	if (target.ability == ability::shadowTag || target.ability == ability::arenaTrap || target.ability == ability::wonderGuard ||
	    target.ability == ability::levitate || target.ability == ability::normalize ||
	    (target.ability == ability::magnetPull && (self.types[0] == type::steel || self.types[1] == type::steel))) {
		return std::unexpected(Error{std::format(
			"battle: the trainer's switch-out test against ability {} is not measured", target.ability)});
	}
	for (const Battler &r : reserves) {
		if (r.item != 0 || r.ability == ability::wonderGuard || r.ability == ability::levitate || r.ability == ability::normalize) {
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
	if (touching == 0 && useless >= uselessMoves) {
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
	constexpr std::array<std::uint8_t, 3> absorbing{ability::voltAbsorb, ability::waterAbsorb, ability::flashFire};
	const bool absorber = std::ranges::any_of(reserves, [&](const Battler &r) {
		return std::ranges::find(absorbing, r.ability) != absorbing.end();
	});
	if ((!any || state.rng.next() % absorbOdds == 0) && absorber) {
		if (state.lastMoveUnknown) {
			return unknown();
		}
		constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 3> absorbs{
		    {{type::fire, ability::flashFire}, {type::water, ability::waterAbsorb}, {type::electric, ability::voltAbsorb}}};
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
		if (effective[s] && state.rng.next() % stayOdds != 0) {
			return Decision{};
		}
	}
	// Test g: stages raised by 4 or more in all keep it in.
	int raised = 0;
	for (const std::uint8_t stage : self.stages) {
		raised += stage > neutralStage ? stage - neutralStage : 0;
	}
	if (raised >= raisedStages) {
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

}  // namespace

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

namespace {

// The damage the trainer's AI expects a move to deal (battle.md, The trainer's next Pokémon): the fainted battler's
// level, stats, stages and types, the opponent's, no random factor and no critical hit.
std::uint32_t matchupEstimate(const Battler &attacker, const Battler &defender, const Move &move, const TypeTable &types) {
	const bool physical = move.kind == kind::physical;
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
	if (fainted.item != 0 || opponent.item != 0 || fainted.ability == ability::adaptability || fainted.ability == ability::normalize ||
	    opponent.ability == ability::levitate || fainted.stages[Attack] > maxStage || fainted.stages[SpAttack] > maxStage ||
	    opponent.stages[Defence] > maxStage || opponent.stages[SpDefence] > maxStage) {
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
				typeScore(b.types[0], opponent.types, data.types, neutralScore) +
				typeScore(b.types[1], opponent.types, data.types, neutralScore);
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
			const std::uint32_t hit = matchupEstimate(fainted, opponent, move, data.types);
			if (hit > most) {
				most = hit;
				chosen = i;
			}
		}
	}
	return chosen;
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

namespace {

// The HP shares, in percent of the maximum, the flag 2 blocks compare (battle.md, Flag 2).
constexpr std::uint32_t hpHealthy = 90, hpHurt = 70, hpLow = 40;
// A target stage the flag 2 blocks call low (battle.md, Flag 2).
constexpr std::uint8_t lowStage = 3, lowAccuracy = 4;
// The score steps of flags 2, 3, 5 and 10 (battle.md, Flag 2; Flag 3; Flag 5; Flag 10).
constexpr int favour = 2, disfavour = -2, slowerDrop = -3;
// Bide's own HP threshold under flag 2 (battle.md, Bide).
constexpr std::uint32_t bideHealthy = 90;

// The chance steps' thresholds (battle.md, Flag 2; Flag 3; Flag 5; Flag 7; Flag 10): a step passes when the draw's low
// byte is at least it.
constexpr std::uint8_t halfOdds = 128, flag2Odds = 50, speedOdds = 70, accuracyHurtOdds = 70, accuracyOdds = 100, ownAccuracyOdds = 80,
                       setupOdds = 80, statusOdds = 100, resistedOdds = 64, quickOdds = 50, superOdds = 100,
                       fourTimesOdds = 64;

// The effects flag 10 favours (battle.md, Flag 10).
constexpr std::array<std::uint16_t, 12> setupListed{
	effect::putToSleep,          effect::lowerAttack,         effect::lowerDefence,      effect::lowerAccuracy,
	effect::lowerEvasion,        effect::confuse,             effect::harshlyLowerAttack, effect::harshlyLowerDefence,
	effect::harshlyLowerSpeed,   effect::harshlyLowerSpDefence, effect::poison,         effect::paralyse};

// The abilities flag 0 reads against sleep and Thunder Wave, which the engine refuses (battle.md, Sleep).
constexpr std::array<std::uint8_t, 6> statusBlocks{ability::insomnia,   ability::vitalSpirit, ability::limber,
                                                   ability::voltAbsorb, ability::motorDrive,  ability::magicGuard};

// What a flag's unit reads and writes: the battlers, the moves and their estimates, and the scores.
struct Scoring {
	Lcg &rng;
	const Battler &self, &target;
	const Battler *targetPartner;
	std::uint32_t turn;
	const Data &data;
	bool chanting, targetLocked;
	std::array<const Move *, 4> moves{};
	std::array<std::uint16_t, 4> estimated{};
	std::uint16_t best = 0, strongest = 0;
	std::array<int, 4> score{};

	// A chance step on slot `s`: one draw, and `change` when it passes.
	bool chance(std::size_t s, std::uint8_t threshold, int change) {
		const bool passed = (rng.next() & chanceMask) >= threshold;
		if (passed) {
			score[s] += change;
		}
		return passed;
	}
};

using FlagUnit = Result<void> (*)(Scoring &, std::size_t slot, const Move &m);

std::uint32_t hpPercent(const Battler &b) {
	return b.hp * percent / b.maxHp;
}

// Whether the AI's scoring of move `m` at `target` is measured (battle.md, The enemy's choice); refused by name if
// not.
Result<void> measured(const Battler &self, const Battler &target, std::uint16_t id, const Move &m, std::uint32_t flags,
                      const Data &data) {
	const std::uint16_t e = m.effect;
	if (!aiDamaging(m) && !statChange(m) && e != effect::confuse && e != effect::putToSleep && e != effect::paralyse &&
	    e != effect::bide && e != effect::luckyChant && e != effect::lockOn && e != effect::teleport) {
		return fail(std::format("battle: the trainer AI with a move of effect {} is not measured", e));
	}
	if (e == effect::recoil) {
		return fail("battle: the trainer AI with a recoil move is not measured");
	}
	if ((e == effect::luckyChant || e == effect::lockOn || e == effect::teleport) && (flags & ~aiFlag::chantFlags) != 0) {
		return fail("battle: the trainer AI with Lucky Chant, Lock-On or Teleport under flags past 0, 1, 5 and 7 is not "
		            "measured");
	}
	if (e == effect::levelDamage && id != move::seismicToss && id != move::nightShade) {
		return fail(std::format("battle: the trainer AI with move {} of effect 87 is not measured", id));
	}
	if (e == effect::sonicBoom && id != move::sonicBoom) {
		return fail(std::format("battle: the trainer AI with move {} of effect 130 is not measured", id));
	}
	if ((e == effect::multiHit || e == effect::levelDamage || e == effect::sonicBoom) &&
	    (untouched(m, target, data.types) || target.ability == ability::wonderGuard)) {
		return fail("battle: the trainer AI with a multi-hit or level-damage move at a target it cannot touch, or at "
		            "Wonder Guard, is not measured");
	}
	if (e == effect::neverMiss && (flags & ~aiFlag::chantFlags) != 0) {
		return fail("battle: the trainer AI with a move of effect 17 under flags past 0, 1, 5 and 7 is not measured");
	}
	if (e == effect::bide && ((flags & ~aiFlag::bideFlags) != 0 || target.types[0] == type::ghost ||
	                          target.types[1] == type::ghost || target.ability == ability::wonderGuard)) {
		return fail("battle: the trainer AI with Bide under flags past 0, 1, 2 and 7, or at a Ghost type or Wonder "
		            "Guard, is not measured");
	}
	const bool expert = aiFlag::has(flags, aiFlag::expert);
	if (e == effect::lowerSpeedChance && expert) {
		return fail("battle: trainer AI flag 2 with a speed-drop chance (effect 70) is not measured");
	}
	if (e == effect::drain && expert && typeScore(m.type, target.types, data.types, neutralScore) <= halfScore) {
		return fail("battle: trainer AI flag 2 with a resisted drain move is not measured");
	}
	if ((e == effect::putToSleep || e == effect::paralyse) &&
	    (std::ranges::contains(statusBlocks, target.ability) ||
	     (e == effect::paralyse && (effectFlags(m.type, target.types, data.types) & noneFlag) != 0))) {
		return fail(std::format("battle: the trainer AI with effect {} on ability {} or an immune type is not measured",
		                        e, target.ability));
	}
	if (e == effect::confuse && (expert || aiFlag::has(flags, aiFlag::flag8) || aiFlag::has(flags, aiFlag::setupList) ||
	                             target.ability == ability::ownTempo)) {
		return fail("battle: the trainer AI with a confusing move under flag 2, 8 or 10, or on Own Tempo, is not "
		            "measured");
	}
	const auto change = statChange(m);
	if (!change) {
		return {};
	}
	if (change->also != Hp && aiFlag::has(flags, aiFlag::setup)) {
		return fail("battle: trainer AI flag 3 with Calm Mind is not measured");
	}
	if (change->self && expert) {
		return fail(std::format("battle: trainer AI flag 2 with a move of effect {} is not measured", e));  // O90
	}
	if (!change->self && expert) {
		// Flag 2 reads the class of the target's main move: only a target whose damaging moves are all physical is
		// measured (battle.md, Flag 2).
		for (const std::uint16_t known : target.moves) {
			if (known != 0 && known < data.moves.size() && data.moves[known].kind == kind::special &&
			    data.moves[known].power > 0) {
				return fail("battle: trainer AI flag 2 with a stat drop at a target with a special move is not measured");
			}
		}
		if (change->stage == SpAttack || (change->stage == Speed && orderSpeed(self) == orderSpeed(target))) {
			return fail("battle: trainer AI flag 2 with a special attack drop, or a speed drop at equal speeds, is not "
			            "measured");
		}
	}
	const bool aim = change->stage == Accuracy || change->stage == Evasion;
	if (!statLowering(m) &&
	    (self.ability == ability::simple ||
	     (aim && (self.ability == ability::noGuard || target.ability == ability::noGuard)))) {
		return fail(std::format("battle: the trainer AI with ability {} or {} and a stat move is not measured",
		                        self.ability, target.ability));
	}
	return {};
}

// Flag 0: a move that cannot work loses (battle.md, The enemy's choice; Confusion; Sleep; Teleport; Lucky Chant;
// Lock-On; Calm Mind).
Result<void> scoreBasic(Scoring &c, std::size_t s, const Move &m) {
	const Battler &self = c.self, &target = c.target;
	if (m.effect == effect::confuse && (target.condition & confusionTurns) != 0) {
		c.score[s] += score::confused;
	}
	if ((m.effect == effect::putToSleep || m.effect == effect::paralyse) && target.status != 0) {
		c.score[s] += score::useless;
	}
	if (m.effect == effect::teleport || (m.effect == effect::luckyChant && c.chanting)) {
		c.score[s] += score::useless;
	}
	if (m.effect == effect::lockOn &&
	    (c.targetLocked || self.ability == ability::noGuard || target.ability == ability::noGuard)) {
		c.score[s] += score::useless;
	}
	const auto change = statChange(m);
	if (!change) {
		return {};
	}
	if (change->also != Hp && self.stages[change->also] == maxStage && self.stages[change->stage] != maxStage) {
		c.score[s] += score::calmMindHalf;
	} else if (change->self ? self.stages[change->stage] == maxStage : target.stages[change->stage] == minStage) {
		c.score[s] += score::useless;
	} else if (!change->self) {
		auto blocked = keptByAbility(target, change->stage);
		if (!blocked) {
			return std::unexpected(blocked.error());
		}
		c.score[s] += *blocked ? score::useless : 0;
	}
	return {};
}

// Flag 1: a knock-out gains, a weaker move loses (battle.md, Flag 1).
Result<void> scoreAttack(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		return {};
	}
	if (c.estimated[s] >= c.target.hp) {
		c.score[s] += m.effect == effect::priorityDamage ? score::quickKnockOut : score::knockOut;
	} else if (c.estimated[s] < c.best) {
		c.score[s] += score::weaker;
	} else if (typeScore(m.type, c.target.types, c.data.types, neutralScore) == fourTimesScore) {
		return fail("battle: trainer AI flag 1 with a four-times effective move short of a knock-out is not measured");
	}
	return {};
}

// Flag 2's stat-drop blocks (battle.md, Flag 2), and Bide's (battle.md, Bide).
Result<void> scoreExpert(Scoring &c, std::size_t s, const Move &m) {
	const Battler &self = c.self, &target = c.target;
	const std::uint32_t own = hpPercent(self), theirs = hpPercent(target);
	if (m.effect == effect::bide && own <= bideHealthy) {
		c.score[s] += disfavour;
	}
	const auto change = statChange(m);
	if (!change || change->self) {
		return {};
	}
	const int hurtTarget = theirs <= hpHurt ? disfavour : 0;
	switch (change->stage) {
	case Attack:
		if (target.stages[Attack] != neutralStage) {
			c.score[s] -= own > hpHealthy ? 1 : favour;
			if (target.stages[Attack] <= lowStage) {
				c.chance(s, flag2Odds, disfavour);
			}
		}
		c.score[s] += hurtTarget;
		break;
	case Defence:
	case SpDefence:
	case Evasion:
		if (own < hpHurt || target.stages[change->stage] <= lowStage) {
			c.chance(s, flag2Odds, disfavour);
		}
		c.score[s] += hurtTarget;
		break;
	case Speed:
		if (orderSpeed(target) > orderSpeed(self)) {
			c.chance(s, speedOdds, favour);
		} else {
			c.score[s] += slowerDrop;
		}
		break;
	case Accuracy:
		if (own < hpHurt || theirs <= hpHurt) {
			c.chance(s, accuracyOdds, -1);
		}
		if (self.stages[Accuracy] <= lowAccuracy) {
			c.chance(s, ownAccuracyOdds, disfavour);
		}
		if (own <= hpHurt && target.stages[Accuracy] != neutralStage) {
			if (own < hpLow || theirs < hpLow) {
				c.score[s] += disfavour;
			} else {
				c.chance(s, accuracyHurtOdds, disfavour);
			}
		}
		break;
	default: break;
	}
	return {};
}

// Flag 3: on the first turn only, the set-up effects of its list (battle.md, Flag 3).
Result<void> scoreSetup(Scoring &c, std::size_t s, const Move &m) {
	if (c.turn == 0 && (statChange(m) || m.effect == effect::confuse || m.effect == effect::paralyse)) {
		c.chance(s, setupOdds, favour);
	}
	return {};
}

// Flag 5: status moves (battle.md, Flag 5).
Result<void> scoreStatus(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		c.chance(s, statusOdds, favour);
	}
	return {};
}

// Flag 7: the strongest move, then effectiveness as 40 × the chart's factors (battle.md, Flag 7).
Result<void> scoreStrongest(Scoring &c, std::size_t s, const Move &m) {
	if (statLowering(m) || !aiDamaging(m) || c.estimated[s] == 0) {
		return {};
	}
	const std::uint32_t factor = typeScore(m.type, c.target.types, c.data.types, neutralScore);
	const bool chart = m.effect != effect::levelDamage && m.effect != effect::sonicBoom;
	if (factor == quarterScore && chart) {
		return fail(std::format("battle: trainer AI flag 7 with a move of effectiveness {}/40 is not measured", factor));
	}
	if (chart && factor == halfScore) {
		if (c.targetPartner == nullptr) {
			return fail("battle: trainer AI flag 7 with a resisted move outside a double battle is not measured");
		}
		// No draw for a knock-out, or with the target's ally at 0% of its HP.
		const bool allyGone = c.targetPartner->maxHp == 0 || hpPercent(*c.targetPartner) == 0;
		if (c.estimated[s] < c.target.hp && !allyGone) {
			c.chance(s, resistedOdds, -1);
		}
	}
	// The strongest move's bonus; without it, the super-effective one.
	const bool bonus =
		c.estimated[s] == c.strongest && c.chance(s, m.effect == effect::priorityDamage ? quickOdds : halfOdds, 1);
	if (!bonus && chart && (factor == doubleScore || factor == fourTimesScore)) {
		c.chance(s, factor == doubleScore ? superOdds : fourTimesOdds, 1);
	}
	return {};
}

// Flag 9: every move gains (battle.md, The enemy's choice).
Result<void> scoreFlag9(Scoring &c, std::size_t s, const Move &) {
	c.score[s] += score::flag9;
	return {};
}

// Flag 10: the effects of its list (battle.md, Flag 10).
Result<void> scoreSetupList(Scoring &c, std::size_t s, const Move &m) {
	if (std::ranges::contains(setupListed, m.effect)) {
		c.chance(s, halfOdds, favour);
	}
	return {};
}

// Flags 4, 6 and 8 score none of the moves the engine plays.
Result<void> scoreNothing(Scoring &, std::size_t, const Move &) {
	return {};
}

// The flags' units, by bit, lowest scored first; a set flag without one is refused (battle.md, The flags).
constexpr std::array<FlagUnit, 11> flagUnits{scoreBasic,   scoreAttack,  scoreExpert,  scoreSetup,
                                             scoreNothing, scoreStatus,  scoreNothing, scoreStrongest,
                                             scoreNothing, scoreFlag9,   scoreSetupList};

// The damage estimates of the moves, the best of them, and flag 7's strongest, which beats the partner's moves too
// (battle.md, Flag 7 and Quick Attack).
Result<void> estimateAll(Scoring &c, const Battler *partner, std::uint32_t flags) {
	for (std::size_t s = 0; s < c.moves.size(); ++s) {
		if (c.moves[s] != nullptr && aiDamaging(*c.moves[s])) {
			auto d = aiEstimate(c.self, c.target, *c.moves[s], c.data);
			if (!d) {
				return std::unexpected(d.error());
			}
			c.estimated[s] = *d;
			c.best = std::max(c.best, *d);
		}
	}
	c.strongest = c.best;
	for (std::size_t s = 0; partner != nullptr && s < partner->moves.size(); ++s) {
		const std::uint16_t id = partner->moves[s];
		auto m = id == 0 ? Result<const Move *>(nullptr) : moveOf(c.data, id);
		if (!m) {
			return std::unexpected(m.error());
		}
		if (*m == nullptr) {
			continue;
		}
		if ((*m)->effect == effect::levelDamage && id != move::seismicToss && id != move::nightShade) {
			return fail(std::format("battle: the trainer AI beside move {} of effect 87 is not measured", id));
		}
		if ((*m)->effect == effect::levelDamage || ((*m)->power > 0 && (*m)->kind != kind::status)) {
			if ((*m)->effect == effect::levelDamage && untouched(**m, c.target, c.data.types)) {
				return fail("battle: the trainer AI beside a level-damage move its target's type blocks is not measured");
			}
			auto d = aiEstimate(*partner, c.target, **m, c.data);
			if (!d) {
				return std::unexpected(d.error());
			}
			c.strongest = std::max(c.strongest, *d);
		}
	}
	if (aiFlag::has(flags, aiFlag::strongest) && c.best == 0) {
		for (const Move *m : c.moves) {
			if (m != nullptr && statChange(*m) && !statLowering(*m)) {
				return fail("battle: trainer AI flag 7 with only status moves is not measured");  // O90
			}
		}
	}
	return {};
}

}  // namespace

Result<std::array<int, 4>> scoreMoves(Lcg &rng, const Battler &self, const Battler &target, std::uint32_t flags,
                                      std::uint32_t turn, const Data &data, const Battler *partner,
                                      const Battler *targetPartner, bool chanting, bool targetLocked) {
	Scoring c{.rng = rng, .self = self, .target = target, .targetPartner = targetPartner, .turn = turn, .data = data,
	          .chanting = chanting, .targetLocked = targetLocked};
	for (std::size_t s = 0; s < self.moves.size(); ++s) {
		if (self.moves[s] == 0) {
			c.score[s] = score::empty;
			continue;
		}
		if (self.pp[s] == 0) {
			return fail("battle: a trainer's move without PP is not measured");
		}
		auto m = moveOf(data, self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		if (auto r = measured(self, target, self.moves[s], **m, flags, data); !r) {
			return std::unexpected(r.error());
		}
		c.moves[s] = *m;
		c.score[s] = score::usable;
	}
	if (auto r = estimateAll(c, partner, flags); !r) {
		return std::unexpected(r.error());
	}
	for (unsigned flag = 0; flag < aiFlag::count; ++flag) {
		if ((flags >> flag & 1) == 0) {
			continue;
		}
		if (flag >= flagUnits.size()) {
			return fail(std::format("battle: trainer AI flag {} is not measured", flag));
		}
		for (std::size_t s = 0; s < c.moves.size(); ++s) {
			if (c.moves[s] != nullptr) {
				if (auto r = flagUnits[flag](c, s, *c.moves[s]); !r) {
					return std::unexpected(r.error());
				}
			}
		}
	}
	return c.score;
}

namespace {

// ORed into the trainer's flags in a double battle (battle.md, Double battles: the AI).
constexpr std::uint32_t doubleFlag = aiFlag::mask(aiFlag::strongest);
// The values the AI draws before a target's scores and before each target's (battle.md, Double battles: the AI).
constexpr std::size_t aiValues = 4;

}  // namespace

Result<Choice> chooseEnemy(BattleState &state, std::uint8_t battler, const Data &data) {
	if (state.count != 4 || battler % 2 == 0 || !standing(state, battler)) {
		return fail(std::format("battle: battler {} is not a standing enemy", battler));
	}
	state.rng.next();  // the foe pick; the choice does not read it
	for (std::size_t i = 0; i < aiValues; ++i) {
		state.rng.next();
	}
	const Battler &self = state.battlers[battler];
	std::array<int, 4> best{score::empty, score::empty, score::empty, score::empty};
	std::array<std::uint8_t, 4> bestSlot{};
	for (std::uint8_t i = 0; i < 4; ++i) {
		if (i == battler || !standing(state, i)) {
			continue;
		}
		for (std::size_t k = 0; k < aiValues; ++k) {
			state.rng.next();
		}
		if (i == (battler ^ 2u)) {
			state.rng.next();  // the ally's tie-break; it is never the target (battle.md, Double battles: the AI)
			continue;
		}
		const std::uint8_t ally = battler ^ 2u;
		// The second battler of a one-trainer double reads no flags of the trainer's (battle.md, Double battles: the AI).
		const std::uint32_t flags = (battler == 1 ? state.aiFlags : 0) | doubleFlag;
		auto scored = scoreMoves(state.rng, self, state.battlers[i], flags, state.turns, data,
		                         standing(state, ally) ? &state.battlers[ally] : nullptr, &state.battlers[i ^ 2u],
		                         state.chant[battler % 2] != 0, state.locked[i] != 0);
		if (!scored) {
			return std::unexpected(scored.error());
		}
		const int top = *std::max_element(scored->begin(), scored->end());
		std::array<std::uint8_t, 4> tied{};
		std::uint8_t count = 0;
		for (std::uint8_t s = 0; s < 4; ++s) {
			if ((*scored)[s] == top && self.moves[s] != 0) {
				tied[count++] = s;
			}
		}
		if (count == 0) {
			return fail("battle: the trainer's battler has no move");
		}
		if (top < 0) {
			// The game keeps each target's best as an unsigned byte (battle.md, Double battles: the AI).
			return fail("battle: the trainer AI with a best score below 0 is not measured");
		}
		bestSlot[i] = tied[static_cast<std::size_t>(state.rng.next() % count)];
		best[i] = top;
	}
	const int top = *std::max_element(best.begin(), best.end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t i = 0; i < 4; ++i) {
		if (best[i] == top && top >= 0) {
			tied[count++] = i;
		}
	}
	if (count == 0) {
		return fail("battle: the trainer's battler has no foe standing");
	}
	const std::uint8_t target = tied[static_cast<std::size_t>(state.rng.next() % count)];
	return Choice{.slot = bestSlot[target], .target = target};
}

}  // namespace pt::sim::battle
