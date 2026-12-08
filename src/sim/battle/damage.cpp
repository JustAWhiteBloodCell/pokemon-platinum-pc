#include "sim/battle/damage.h"

#include <algorithm>
#include <format>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

}  // namespace

namespace {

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

}  // namespace

std::uint32_t staged(std::uint32_t stat, std::uint8_t stage) {
	return stat * stageRatio[stage][0] / stageRatio[stage][1];
}

std::uint32_t orderSpeed(const Battler &b) {
	const std::uint32_t s = staged(b.speed, b.stages[Speed]);
	return (b.status & paralysed) != 0 ? s / 4 : s;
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

bool untouched(const Move &move, const Battler &target, const TypeTable &types) {
	return (effectFlags(move.type, target.types, types) & noneFlag) != 0;
}

bool superEffective(const Move &move, const Battler &defender, const TypeTable &types) {
	return (effectFlags(move.type, defender.types, types) & superFlag) != 0;
}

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
	constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 4> pinch{
	    {{ability::overgrow, type::grass}, {ability::blaze, type::fire}, {ability::torrent, type::water}, {ability::swarm, type::bug}}};
	std::uint64_t power = move.power;
	for (const auto &[ability, type] : pinch) {
		if (attacker.ability == ability && move.type == type && attacker.hp <= attacker.maxHp / 3) {
			power = power * 15 / 10;
		}
	}
	std::uint64_t x = (attacker.level * 2u / 5 + 2) * power * attack / defence / 50;
	if (attacker.ability == ability::guts && attacker.status != 0) {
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

}  // namespace pt::sim::battle
