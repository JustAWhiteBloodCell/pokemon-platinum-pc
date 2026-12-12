#include "sim/battle/ai.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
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
// The target side's screens cut it as in the battle (battle-moves.md, Reflect and Light Screen), and in a
// double battle a move at more than one battler takes the spread 3/4 (battle-moves.md, Earthquake).
Result<std::uint16_t> estimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data,
                               const Screens &screens, bool doubles) {
	const bool spread = doubles && (m.target == Target::BothFoes || m.target == Target::AllOthers);
	const Screened screened = m.kind == MoveKind::Physical ? screens[kReflect]
	                          : m.kind == MoveKind::Special ? screens[kLightScreen]
	                                                        : Screened::None;
	return damage(attacker, defender, m, data.types, false, kRandomTop, spread, screened);
}

}  // namespace

namespace {

// Future Sight, a damaging move the AI estimates as one landing now (battle-moves.md, Future Sight).
constexpr std::array kForeseeing{Effect::FutureSight};
bool foresees(const Move &m) {
	return std::ranges::any_of(kForeseeing, [&](Effect e) { return m.effect == e; });
}

// The trainer AI's damaging moves: a multi-hit move counts as one strike, and level damage as the level (battle.md,
// The enemy's choice: multi-hit and level damage).
bool aiDamaging(const Move &m) {
	return damaging(m) || (foresees(m) && m.power > 0) || m.effect == Effect::Feint || ((m.effect == Effect::MultiHit || m.effect == Effect::DoubleHit) && m.kind != MoveKind::Status && m.power > 1) || m.effect == Effect::LevelDamage ||
	       m.effect == Effect::SonicBoom || m.effect == Effect::DragonRage;
}

// The fixed amounts the AI estimates (battle.md, Fixed damage).
constexpr std::array<std::pair<Effect, std::uint16_t>, 2> kFixedEstimates{
	{{Effect::SonicBoom, kSonicBoomDamage}, {Effect::DragonRage, kDragonRageDamage}}};
bool fixedAmount(const Move &m) {
	return m.effect == Effect::LevelDamage ||
	       std::ranges::any_of(kFixedEstimates, [&](const auto &row) { return m.effect == row.first; });
}

}  // namespace

namespace {

// The AI's effectiveness score of move `m` at `target`: the chart's, or 0 where Magnet Rise lifts it, as the battle's
// type routine reads it (battle-moves.md, Magnet Rise).
std::uint32_t moveScore(const Move &m, const Battler &target, const Data &data) {
	return lifted(m, target) ? 0 : typeScore(m.type, target.types, data.types, kNeutralScore);
}

// A target Leech Seed cannot take: already seeded, or Grass (battle-moves.md, Leech Seed).
bool seedless(const Battler &b) {
	return (b.moveEffects & kSeeded) != 0 || b.types[0] == Type::Grass || b.types[1] == Type::Grass;
}

// The damaging moves the AI estimates at 0 damage, so they are never its strongest (battle-moves.md, Sucker
// Punch; Recharge; Magnitude; Self-Destruct; Stockpile, Spit Up and Swallow; Wring Out).
constexpr std::array kUnestimated{Effect::SuckerPunch, Effect::Recharge, Effect::Flail, Effect::Magnitude,
                                  Effect::Selfdestruct, Effect::SpitUp, Effect::WringOut, Effect::SolarBeam};
bool unestimated(const Move &m) {
	return std::ranges::find(kUnestimated, static_cast<Effect>(m.effect)) != kUnestimated.end();
}

// The moves whose power the AI works out from the compared speeds, as the battle does (battle-moves.md, Gyro
// Ball).
constexpr std::array kSpeedPowered{Effect::GyroBall};

Result<std::uint16_t> aiEstimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data,
                                 std::uint32_t attackerSpeed, std::uint32_t defenderSpeed, const Screens &screens,
                                 bool doubles = false) {
	if (lifted(m, defender) || unestimated(m)) {
		return 0;
	}
	if (std::ranges::find(kSpeedPowered, static_cast<Effect>(m.effect)) != kSpeedPowered.end()) {
		auto power = gyroPower(attackerSpeed, defenderSpeed);
		if (!power) {
			return std::unexpected(power.error());
		}
		Move powered = m;
		powered.power = static_cast<std::uint8_t>(*power);
		return estimate(attacker, defender, powered, data, screens, doubles);
	}
	if (m.effect == Effect::Return || m.effect == Effect::Frustration) {
		Move powered = m;
		powered.power = friendPower(attacker, m);
		return estimate(attacker, defender, powered, data, screens, doubles);
	}
	if (m.effect == Effect::WeightPower) {
		if (defender.species >= data.weights.size()) {
			return fail(std::format("battle: no weight for species {}", defender.species));
		}
		Move powered = m;
		powered.power = static_cast<std::uint8_t>(powerByWeight(data.weights[defender.species]));
		return estimate(attacker, defender, powered, data, screens, doubles);
	}
	// A fixed value is 0 at a type the move cannot touch (battle.md, The enemy's choice: multi-hit and level damage).
	if (fixedAmount(m) && untouched(m, defender, data.types)) {
		return 0;
	}
	if (m.effect == Effect::LevelDamage) {
		return attacker.level;
	}
	for (const auto &[effect, amount] : kFixedEstimates) {
		if (m.effect == effect) {
			return amount;
		}
	}
	return estimate(attacker, defender, m, data, screens, doubles);
}

}  // namespace

namespace {

// The switch-out test's numbers (battle.md, The trainer's switch-out test): moves that cannot touch, 1 in 3 going on
// to the absorbing-ability test, 9 in 10 staying in for each super-effective move, the stages raised that keep it
// in, and test h's 1 in 2 for an immune reserve and 1 in 3 for a resisting one.
constexpr int kUselessMoves = 2;
constexpr std::uint32_t kAbsorbOdds = 3, kStayOdds = 10, kImmuneOdds = 2, kResistOdds = 3;
constexpr int kRaisedStages = 4;

using Decision = std::optional<std::size_t>;

// What the switch-out test does not play: the opponent's and the reserves' abilities and items that change it.
Result<void> switchMeasured(const Battler &self, const Battler &target, std::span<const Battler> reserves,
                            const Data &data) {
	const Ability blocking[] = {Ability::ShadowTag, Ability::ArenaTrap, Ability::WonderGuard, Ability::Levitate,
	                            Ability::Normalize};
	const bool steel = self.types[0] == Type::Steel || self.types[1] == Type::Steel;
	if (std::ranges::any_of(blocking, [&](Ability a) { return target.ability == a; }) ||
	    (target.ability == Ability::MagnetPull && steel)) {
		return fail(std::format("battle: the trainer's switch-out test against ability {} is not measured",
		                        target.ability));
	}
	for (const Battler &r : reserves) {
		if (!holdPlayed(r.item, data) || r.ability == Ability::WonderGuard ||
		    r.ability == Ability::Normalize) {
			return fail("battle: the trainer's switch-out test with a reserve holding an item, or with "
			            "Wonder Guard or Normalize, is not measured");
		}
	}
	return {};
}

// Test c: every damaging move has no effect, and there are two or more (refused). Returns which moves are super
// effective against the opponent.
Result<std::array<bool, 4>> effectiveMoves(const Battler &self, const Battler &target, const Data &data) {
	std::size_t useless = 0, touching = 0;
	std::array<bool, 4> effective{};
	for (std::size_t s = 0; s < self.moves.size(); ++s) {
		if (self.moves[s] == 0) {
			continue;
		}
		auto m = moveOf(data, self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		const std::uint8_t flags = effectFlags((*m)->type, target.types, data.types);
		if ((*m)->power != 0) {
			((flags & noneFlag) != 0 ? useless : touching) += 1;
		}
		effective[s] = (flags & superFlag) != 0;
	}
	if (touching == 0 && useless >= kUselessMoves) {
		return fail("battle: the trainer's test of moves that cannot touch the opponent is not played");
	}
	return effective;
}

std::unexpected<Error> afterPlayerSwitch() {
	return fail("battle: the trainer's switch-out test after the player's switch is not measured");
}

// The absorbing-ability test: with a super-effective move, 1 in 3 goes on; then a reserve whose ability absorbs the
// last move's type comes in on an odd draw.
Result<Decision> absorbTest(BattleState &state, std::span<const Battler> reserves, const Move *last, bool any) {
	const bool absorber = std::ranges::any_of(reserves, [](const Battler &r) {
		return r.ability == Ability::VoltAbsorb || r.ability == Ability::WaterAbsorb || r.ability == Ability::FlashFire;
	});
	if ((any && state.rng.next() % kAbsorbOdds != 0) || !absorber) {
		return Decision{};
	}
	if (state.lastMoveUnknown) {
		return afterPlayerSwitch();
	}
	struct Absorb {
		Type type;
		Ability ability;
	};
	constexpr std::array<Absorb, 3> absorbs{
		{{Type::Fire, Ability::FlashFire}, {Type::Water, Ability::WaterAbsorb}, {Type::Electric, Ability::VoltAbsorb}}};
	const auto found = last == nullptr ? absorbs.end()
	                                   : std::ranges::find_if(absorbs, [&](const Absorb &a) { return last->type == a.type; });
	if (found == absorbs.end() || state.battlers[1].ability == found->ability) {
		return Decision{};
	}
	for (std::size_t r = 0; r < reserves.size(); ++r) {
		if (reserves[r].ability == found->ability && (state.rng.next() & 1) == 1) {
			return Decision{r};
		}
	}
	return Decision{};
}

// The stay-in tests: each super-effective move keeps the battler in 9 times in 10 (test e needs a sleeping Pokémon,
// which no battle here has); test g, stages raised by 4 or more in all.
bool staysIn(BattleState &state, const std::array<bool, 4> &effective) {
	for (const bool e : effective) {
		if (e && state.rng.next() % kStayOdds != 0) {
			return true;
		}
	}
	int raised = 0;
	for (const std::uint8_t stage : state.battlers[1].stages) {
		raised += stage > kNeutralStage ? stage - kNeutralStage : 0;
	}
	return raised >= kRaisedStages;
}

// The effectiveness flags of the last move against a reserve: the chart's, with no effect where Levitate
// meets a Ground move (battle.md, The trainer's switch-out test: effectiveness flags).
std::uint8_t reserveFlags(const Move &last, const Battler &reserve, const Data &data) {
	if (last.type == Type::Ground && reserve.ability == Ability::Levitate) {
		return noneFlag;
	}
	return effectFlags(last.type, reserve.types, data.types);
}

// Test h: a reserve that takes the last move with no effect (1 in 2), then one that resists it (1 in 3), and has a
// move super effective against the opponent.
Result<Decision> resistTest(BattleState &state, std::span<const Battler> reserves, const Move *last, const Data &data) {
	const Battler &target = state.battlers[0];
	std::vector<std::array<bool, 4>> hits;
	bool hitter = false;
	for (const Battler &r : reserves) {
		std::array<bool, 4> h{};
		for (std::size_t k = 0; k < r.moves.size(); ++k) {
			if (r.moves[k] == 0) {
				continue;
			}
			auto m = moveOf(data, r.moves[k]);
			if (!m) {
				return std::unexpected(m.error());
			}
			h[k] = superEffective(**m, target, data.types);
			hitter = hitter || h[k];
		}
		hits.push_back(h);
	}
	if (hitter && state.lastMoveUnknown) {
		return afterPlayerSwitch();
	}
	if (!hitter || last == nullptr) {
		return Decision{};
	}
	struct Step {
		std::uint8_t flag;
		std::uint32_t odds;
	};
	for (const Step step : {Step{noneFlag, kImmuneOdds}, Step{weakFlag, kResistOdds}}) {
		for (std::size_t r = 0; r < reserves.size(); ++r) {
			if ((reserveFlags(*last, reserves[r], data) & step.flag) == 0) {
				continue;
			}
			for (const bool h : hits[r]) {
				if (h && state.rng.next() % step.odds == 0) {
					return Decision{r};
				}
			}
		}
	}
	return Decision{};
}

// The trainer AI's test whether to switch out, before its move choice (battle.md, The trainer's switch-out test): its
// tests in the game's order, with their draws. The reserve it switches to, if it does.
Result<Decision> switchTest(BattleState &state, const Data &data) {
	const Battler &self = state.battlers[1], &target = state.battlers[0];
	if (state.reserves == 0 || (self.condition & kTrapTurns) != 0) {
		return Decision{};  // held: no switch, and not the test's first step (battle-moves.md, Wrap and Bind)
	}
	const std::span<const Battler> reserves(state.reserve.data(), state.reserves);
	if (auto r = switchMeasured(self, target, reserves, data); !r) {
		return std::unexpected(r.error());
	}
	auto effective = effectiveMoves(self, target, data);
	if (!effective) {
		return std::unexpected(effective.error());
	}
	// The last move used on the battler, for the absorbing-ability test and test h.
	const Move *last = nullptr;
	if (state.lastMove != 0) {
		auto m = moveOf(data, state.lastMove);
		if (!m) {
			return std::unexpected(m.error());
		}
		last = (*m)->power != 0 ? *m : nullptr;
	}
	auto absorbed = absorbTest(state, reserves, last, std::ranges::contains(*effective, true));
	if (!absorbed || *absorbed) {
		return absorbed;
	}
	if (staysIn(state, *effective)) {
		return Decision{};
	}
	return resistTest(state, reserves, last, data);
}

}  // namespace

namespace {

// The AI's choice with a move Imprison blocks is refused: the game leaves it out of the choice in a way not measured
// (battle-moves.md, Imprison).
Result<void> unblocked(const BattleState &state, std::uint8_t battler) {
	for (std::uint16_t m : state.battlers[battler].moves) {
		if (state.gravity != 0 && std::ranges::contains(kGrounded, m)) {
			return fail(std::format("battle: the AI's choice for battler {} with move {} barred by Gravity is not "
			                        "measured", battler, m));
		}
		if (m != 0 && imprisoned(state, battler, m)) {
			return fail(std::format("battle: the AI's choice for battler {} with move {} blocked by Imprison is not "
			                        "measured", battler, m));
		}
	}
	return {};
}

// What flag 0 reads of the lasting effects for `self` scoring against `target`.
Lasting lastingFor(const BattleState &state, std::uint8_t self, std::uint8_t target) {
	return {.chanting = state.chant[self % 2] != 0, .targetLocked = state.locked[target] != 0,
	        .foreseeing = state.foreseeing[0] || state.foreseeing[1], .selfSpeed = state.compared[self],
	        .targetSpeed = state.compared[target], .partnerSpeed = state.compared[self ^ 2u],
	        .fallenPartner = state.count == 4 && !standing(state, self ^ 2u) ? &state.battlers[self ^ 2u] : nullptr,
	        .settled = state.arrived[self] != state.turns,
	        .targetTurnsIn = state.turns - state.arrived[target],
	        .sports = sportsOn(std::span(state.battlers).first(state.count)),
	        .screened = {state.screens[self % kSides][kReflect] != 0, state.screens[self % kSides][kLightScreen] != 0},
	        .targetScreens = screensAt(state, target), .gravity = state.gravity != 0,
	        .guarded = state.safeguard[self % kSides] != 0, .targetGuarded = state.safeguard[target % kSides] != 0,
	        .winds = {state.tailwind[self % kSides] != 0, state.tailwind[target % kSides] != 0},
	        .weather = state.weather, .targetRocks = state.rocks[target % kSides],
	        .targetSpikes = state.toxicSpikes[target % kSides],
	        .taunted = state.taunted[self] != 0, .disabled = state.disabled[self],
	        .targetEncored = state.encoreLeft[target] != 0, .targetDisabled = state.disableLeft[target] != 0,
	        .nothingUsed = state.battleLast == 0, .stockpile = state.stockpile[self],
	        .usedItem = state.usedItem[self], .usedMoves = usedCount(state.usedMoves[self]),
	        .selfReserves = self % kSides == 0 ? state.playerReserves : state.reserves,
	        .targetReserves = target % kSides == 0 ? state.playerReserves : state.reserves};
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
	if (struggles(state.battlers[1])) {
		return kStruggleSlot;  // no move to score: no draw (battle-moves.md, Struggle)
	}
	for (int i = 0; i < 4; ++i) {
		state.rng.next();  // one per slot; nothing seen depended on them (battle.md, the trainer's draw 1)
	}
	auto scored = scoreMoves(state.rng, state.battlers[1], state.battlers[0], state.aiFlags, state.turns, data, nullptr,
	                         nullptr, lastingFor(state, 1, 0));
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
	const bool physical = move.kind == MoveKind::Physical;
	const std::uint64_t attack =
		staged(physical ? attacker.attack : attacker.spAttack, attacker.stages[physical ? Attack : SpAttack]);
	const std::uint64_t defence =
		staged(physical ? defender.defence : defender.spDefence, defender.stages[physical ? Defence : SpDefence]);
	std::uint64_t x = attack * move.power * (attacker.level * kLevelScale / kLevelShare + kLevelBase);
	x = (defence == 0 ? 0 : x / defence) / kFormulaDivisor + kFormulaBase;
	if (move.type == attacker.types[0] || move.type == attacker.types[1]) {
		x = x * kBoostTenths / kFactorUnit;
	}
	for (const auto &row : types.rows) {
		if (row.attacker == move.type && (row.defender == defender.types[0] || row.defender == defender.types[1])) {
			x = x * row.factor / kFactorUnit;
		}
	}
	return static_cast<std::uint32_t>(std::min<std::uint64_t>(x, 0xFFFFFFFF));
}

}  // namespace

namespace {

// Phase 1 of the trainer's pick: the best type matchup that has a super effective move, if any.
std::optional<std::size_t> bestMatchup(std::span<const Battler> party, const std::vector<std::size_t> &left,
                                       const Battler &opponent, const Data &data) {
	std::vector<std::size_t> standing = left;
	while (!standing.empty()) {
		std::size_t best = 0;
		std::uint32_t bestScore = 0;
		for (std::size_t k = 0; k < standing.size(); ++k) {
			const Battler &b = party[standing[k]];
			const std::uint32_t score =
				typeScore(b.types[0], opponent.types, data.types, kNeutralScore) +
				typeScore(b.types[1], opponent.types, data.types, kNeutralScore);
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
	return std::nullopt;
}

// Phase 2 of the trainer's pick: the most damage from any one move; all 0 gives the first in order.
std::size_t mostDamage(std::span<const Battler> party, const std::vector<std::size_t> &left, const Battler &fainted,
                       const Battler &opponent, const Data &data) {
	std::size_t chosen = left.front();
	std::uint32_t most = 0;
	for (const std::size_t i : left) {
		for (const std::uint16_t m : party[i].moves) {
			const Move &move = data.moves[m];
			// Power 1 marks damage the formula does not give; status moves score nothing.
			if (m == 0 || move.kind > raw(MoveKind::Special) || move.power <= 1) {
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
	if (!holdPlayed(fainted.item, data) || !holdPlayed(opponent.item, data) || fainted.ability == Ability::Adaptability || fainted.ability == Ability::Normalize ||
	    opponent.ability == Ability::Levitate || fainted.stages[Attack] > kMaxStage || fainted.stages[SpAttack] > kMaxStage ||
	    opponent.stages[Defence] > kMaxStage || opponent.stages[SpDefence] > kMaxStage) {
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
	if (const auto matched = bestMatchup(party, left, opponent, data)) {
		return *matched;
	}
	return mostDamage(party, left, fainted, opponent, data);
}

Result<std::uint8_t> chooseEnemy(BattleState &state, const Data &data) {
	if (auto r = unblocked(state, 1); !r) {
		return std::unexpected(r.error());
	}
	if (state.kind == Kind::Trainer) {
		return chooseTrainer(state, data, nullptr);
	}
	const Battler &self = state.battlers[1];
	if (state.taunted[1] != 0 || state.disabled[1] != 0) {
		return fail("battle: a taunted or disabled wild Pokémon's choice is not measured");
	}
	std::array<std::uint8_t, 4> slots{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (usable(self, s)) {
			slots[count++] = s;
		}
	}
	if (count == 0) {
		return kStruggleSlot;  // no draw (battle-moves.md, Struggle)
	}
	return slots[static_cast<std::size_t>(state.rng.next() % count)];
}

namespace {

// The HP shares, in kPercent of the maximum, the flag 2 blocks compare (battle.md, Flag 2).
constexpr std::uint32_t kHpHealthy = 90, kHpHurt = 70, kHpLow = 40;
// A target stage the flag 2 blocks call low (battle.md, Flag 2).
constexpr std::uint8_t kLowStage = 3, kLowAccuracy = 4;
// The score steps of flags 2, 3, 5 and 10 (battle.md, Flag 2; Flag 3; Flag 5; Flag 10).
constexpr int kFavour = 2, kDisfavour = -2, kSlowerDrop = -3;
// Brick Break's term at a target side with Reflect or Light Screen up (battle-moves.md, Brick Break).
constexpr int kScreenBreak = 1;
// Bide's own HP threshold under flag 2 (battle-moves.md, Bide).
constexpr std::uint32_t kBideHealthy = 90;
// Flag 2's Mud Sport: +1 at an Electric target while the AI's HP is at half or more, else -1
// (battle-moves.md, Mud Sport).
constexpr std::uint32_t kSportHealthy = 50;
constexpr int kSportChange = 1;
// Flag 2's weather moves: -1 below this share of HP in percent, else +1 with another weather up (battle.md,
// Sunny Day; Rain Dance and Hail).
constexpr std::uint32_t kWeatherHealthy = 40;
constexpr int kWeatherChange = 1;
// Flag 7's Helping Hand at the AI's partner: a draw while the partner's HP is above half (battle-moves.md,
// Helping Hand).
constexpr std::uint8_t kHelpOdds = 64;
constexpr std::uint32_t kHelpHealthy = 50;
// Flag 7's Acupressure at the AI's partner: the HP bands and the second draw's threshold (battle.md,
// Acupressure).
constexpr std::uint32_t kPressLowHp = 51, kPressHighHp = 90;
constexpr std::uint8_t kPressOdds = 80;
// Flag 0's Acupressure limit with Simple: past +2 (battle-moves.md, Acupressure).
constexpr std::uint8_t kSimpleLimit = kNeutralStage + 3;
// Flag 2's change to a drain move the target resists (battle.md, Absorb).
constexpr int kResistedDrain = -3;
// Flag 2's Brine (battle-moves.md, Brine): -1 at a target it does not hurt fully; at a target's HP share at most
// this, +1 and a draw for another +1.
constexpr std::uint32_t kBrineLowHp = 50;
// Flag 2's Psych Up (battle-moves.md, Psych Up): a target stage past this is worth taking; the changes for
// its own stages low.
constexpr std::uint8_t kPsychHighStage = kNeutralStage + 2;
constexpr int kPsychOwnLow = 1, kPsychOwnEvasionLow = 2;
constexpr int kBrineChange = 1;
// Flag 2's Fling with nothing to throw at a target that resists it (battle-moves.md, Fling).
constexpr int kFlingResisted = -1;
// Flag 2's Recycle (battle-moves.md, Recycle): the used-up items it draws for, the rest -2.
constexpr std::array<std::uint16_t, 3> kRecycleWorth{150, 157, 207};
constexpr int kRecycleFavour = 1;
// Flag 2's Memento (battle-moves.md, Memento): the target's evasion stages that cost -1, and a draw for
// another; the AI's own HP percentages it reads; the changes.
constexpr std::uint8_t kMementoEvasive = kNeutralStage + 1, kMementoVeryEvasive = kNeutralStage + 4;
constexpr std::uint32_t kMementoHealthy = 80, kMementoHalf = 50, kMementoLow = 30;
constexpr int kMementoHealthyFall = -3, kMementoChange = 1;
// Flag 2's Leaf Storm (battle-moves.md, Leaf Storm): the AI's own HP percentages above which it keeps its
// score, as the target moves first or not (`guess`), and the change.
constexpr std::uint32_t kFallHealthyFirst = 80, kFallHealthy = 60;
constexpr int kFallChange = -1;
// Flag 2's Wring Out (battle-moves.md, Wring Out): the target's HP percentages it reads, the draw's odds and
// the changes.
constexpr std::uint32_t kWringLow = 50, kWringHigh = 85;
constexpr std::uint8_t kWringOdds = 25;
constexpr int kWringChange = 1, kWringFullSlower = 2;
// Flag 2's SolarBeam (battle-moves.md, SolarBeam): the Power Herb it reads, the AI's own HP percentage at or
// below which it costs -1, and the changes.
constexpr std::uint16_t kPowerHerb = 271;
constexpr std::uint32_t kBeamLowHp = 38;
constexpr int kBeamChange = 2, kBeamLow = -1;
// Flag 2's Last Resort (battle-moves.md, Last Resort): -1 resisted, +1 when it would work.
constexpr int kResortChange = 1;
// Flag 2's Role Play (battle-moves.md, Role Play): the abilities it seeks, the draw's odds and the changes.
constexpr std::array kRolePlaySought{
	Ability::SpeedBoost, Ability::BattleArmor, Ability::SandVeil, Ability::Static, Ability::FlashFire,
	Ability::WonderGuard, Ability::EffectSpore, Ability::SwiftSwim, Ability::HugePower, Ability::RainDish,
	Ability::CuteCharm, Ability::ShedSkin, Ability::MarvelScale, Ability::PurePower, Ability::Chlorophyll,
	Ability::ShieldDust, Ability::Adaptability, Ability::MagicGuard, Ability::MoldBreaker, Ability::SuperLuck,
	Ability::Unaware, Ability::TintedLens, Ability::Filter, Ability::SolidRock, Ability::Reckless};
constexpr std::uint32_t kRolePlayOdds = 50;
constexpr int kRolePlayWorth = 2, kRolePlayNone = -1;

// The chance steps' thresholds (battle.md, Flag 2; Flag 3; Flag 5; Flag 7; Flag 10): a step passes when the draw's low
// byte is at least it.
// Flag 2's Stealth Rock draws: the first, and the second with Roar or Whirlwind known (battle-moves.md,
// Stealth Rock).
constexpr std::uint8_t kRockOdds = 128, kRoarOdds = 64;
// Flag 2's Roar and Whirlwind (battle-moves.md, Roar and Whirlwind): at a target in for more than 3 turns, a
// draw at 64 and one at 128, each for +2; else at a target's stage above +2 or rocks on its side, one at 128
// for +2; else -3.
constexpr std::uint32_t kRoarSettledTurns = 3;
constexpr int kRoarFavour = 2, kRoarDisfavour = -3;
constexpr std::uint8_t kRoarRaisedStage = kNeutralStage + 2;
constexpr std::array kRoarStages{Attack, Defence, SpAttack, SpDefence, Evasion};
constexpr std::uint8_t kHalfOdds = 128, kFlag2Odds = 50, kSpeedOdds = 70, kAccuracyHurtOdds = 70, kAccuracyOdds = 100, kOwnAccuracyOdds = 80,
                       kSetupOdds = 80, kStatusOdds = 100, kResistedOdds = 64, kQuickOdds = 50, kSuperOdds = 100,
                       kFourTimesOdds = 64;

// The effects flag 10 favours (battle.md, Flag 10).
constexpr std::array<Effect, 12> kSetupListed{
	Effect::PutToSleep,          Effect::LowerAttack,         Effect::LowerDefence,
	Effect::LowerAccuracy,
	Effect::LowerEvasion,        Effect::Confuse,             Effect::HarshlyLowerAttack,
	Effect::HarshlyLowerDefence,
	Effect::HarshlyLowerSpeed,   Effect::HarshlyLowerSpDefence, Effect::Poison,         Effect::Paralyse};

// The abilities flag 0 reads against sleep and Thunder Wave, which the engine refuses (battle.md, Sleep).
constexpr std::array<Ability, 6> kStatusBlocks{Ability::Insomnia,   Ability::VitalSpirit, Ability::Limber,
                                                   Ability::VoltAbsorb, Ability::MotorDrive,  Ability::MagicGuard};

// What a flag's unit reads and writes: the battlers, the moves and their estimates, and the scores.
struct Scoring {
	Lcg &rng;
	const Battler &self, &target;
	const Battler *partner, *targetPartner;
	const Battler *fallenPartner;
	std::uint32_t turn;
	const Data &data;
	bool chanting, targetLocked, foreseeing, settled;
	std::uint32_t targetTurnsIn;
	std::uint32_t sports;
	std::array<bool, 2> screened;
	Screens targetScreens;
	bool gravity;
	bool guarded, targetGuarded;
	std::array<bool, 2> winds;
	Weather weather;
	bool targetRocks;
	std::uint8_t targetSpikes;
	bool targetEncored;
	bool targetDisabled;
	bool nothingUsed;
	std::uint8_t stockpile;
	std::uint16_t usedItem;
	std::size_t usedMoves;
	std::uint8_t selfReserves, targetReserves;
	std::uint32_t selfSpeed, targetSpeed, partnerSpeed;
	std::array<const Move *, 4> moves{};
	std::array<Move, 4> own{};  // each slot's move as the AI reads it: Hidden Power's type and power (battle.md)
	std::array<std::uint16_t, 4> estimated{};
	std::uint16_t best = 0, strongest = 0;
	std::array<int, 4> score{};

	// A chance step on slot `s`: one draw, and `change` when it passes.
	bool chance(std::size_t s, std::uint8_t threshold, int change) {
		const bool passed = (rng.next() & kChanceMask) >= threshold;
		if (passed) {
			score[s] += change;
		}
		return passed;
	}
};

using FlagUnit = Result<void> (*)(Scoring &, std::size_t slot, const Move &m);

std::uint32_t hpPercent(const Battler &b) {
	return b.hp * kPercent / b.maxHp;
}

// Whether the AI's scoring of move `m` at `target` is measured (battle.md, The enemy's choice); refused by name if
// not.
// A battler's speed as the AI's compare reads it: doubled while Tailwind blows on its side (battle-moves.md,
// Tailwind).
std::uint32_t aiSpeed(const Battler &b, bool wind) {
	return wind ? orderSpeed(b) * kTailwindFactor : orderSpeed(b);
}

Result<void> measuredStatMove(const Battler &self, const Battler &target, const Move &m, std::uint32_t flags,
                              const Data &data, std::array<bool, 2> winds);

// The effects the AI is measured with only under flags 0, 1, 5 and 7 (battle.md: Swift; Lucky Chant; Lock-On;
// Teleport; Brave Bird; Close Combat; Double Hit; Imprison; Magnet Rise; Gyro Ball).
constexpr std::array kChantFlagsOnly{Effect::NeverMiss,   Effect::LuckyChant,       Effect::LockOn,    Effect::Teleport,
                                     Effect::RecoilThird, Effect::LowerOwnDefences, Effect::DoubleHit, Effect::Foresight,
                                     Effect::MeanLook,    Effect::Haze,             Effect::CrashOnMiss, Effect::Pursuit,
                                     Effect::FutureSight, Effect::Imprison,         Effect::MagnetRise, Effect::GyroBall,
                                     Effect::VitalThrow, Effect::Bounce, Effect::Dig, Effect::UTurn,
                                     Effect::BeatUp};
// The effects the AI is measured with only under flags 0, 1 and 7: flag 2 changes their scores in ways not measured and
// flag 3 draws for them (battle.md: Focus Energy; Poison Gas; Fake Out; Minimize; Wake-Up Slap; Reflect and Light
// Screen; Morning Sun; Feint; battle-moves.md, Rest).
constexpr std::array kBasicFlagsOnly{Effect::FocusEnergy, Effect::Poison, Effect::Toxic, Effect::FakeOut,
                                     Effect::Minimize, Effect::WakeUpSlap, Effect::Reflect,
                                     Effect::LightScreen, Effect::MorningSun, Effect::Recover, Effect::Roost,
                                     Effect::Rest,
                                     Effect::Refresh, Effect::Acupressure, Effect::Feint, Effect::Revenge,
                                     Effect::Swagger, Effect::Recharge, Effect::Safeguard, Effect::Flail,
                                     Effect::Protect, Effect::Taunt, Effect::Curse, Effect::Spite,
                                     Effect::Splash, Effect::Charge, Effect::Endeavor, Effect::Encore,
                                     Effect::Selfdestruct, Effect::Rollout, Effect::Endure, Effect::LeechSeed,
                                     Effect::Copycat, Effect::Stockpile, Effect::SpitUp, Effect::Swallow,
                                     Effect::Assist, Effect::MirrorMove,
                                     Effect::Return, Effect::Frustration, Effect::Payback, Effect::Assurance,
                                     Effect::Tickle,
                                     Effect::BugBite, Effect::KnockOff, Effect::Chatter, Effect::Uproar,
                                     Effect::FuryCutter, Effect::Disable, Effect::WorrySeed,
                                     Effect::HelpingHand, Effect::Tailwind};
// Mud Sport, AncientPower, Metal Claw, Low Kick and Follow Me are measured under flags 0, 1, 2, 3 and 7
// (battle-moves.md, Mud Sport; AncientPower; Metal Claw; Low Kick and Grass Knot; Follow Me).
constexpr std::uint32_t kSportFlags = aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) |
                                      aiFlag::mask(aiFlag::Bit::Expert) | aiFlag::mask(aiFlag::Bit::Setup) |
                                      aiFlag::mask(aiFlag::Bit::Strongest);
constexpr std::uint32_t kBasicFlags =
	aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) | aiFlag::mask(aiFlag::Bit::Strongest);
// Aqua Ring is measured under flags 0, 1, 3 and 7: flag 2's draw is not (battle-moves.md, Aqua Ring).
constexpr std::uint32_t kRingFlags = kBasicFlags | aiFlag::mask(aiFlag::Bit::Setup);
// The flags each of these effects is measured under (battle.md: Mud Sport; Follow Me; AncientPower; Metal Claw; Low
// Kick and Grass Knot; Aqua Ring).
// Gravity is measured under flags 0, 1 and 7: flag 2 draws for it (battle-moves.md, Gravity).
constexpr std::uint32_t kGravityFlags =
	aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Attack) | aiFlag::mask(aiFlag::Bit::Strongest);
// Magnitude, Yawn, Psych Up, Fling and Recycle are measured under flags 0, 1, 2 and 7 (battle-moves.md,
// Magnitude; Yawn; Psych Up; Fling; Recycle).
constexpr std::uint32_t kMagnitudeFlags = kBasicFlags | aiFlag::mask(aiFlag::Bit::Expert);
constexpr std::array<std::pair<Effect, std::uint32_t>, 28> kMeasuredFlags{{
	{Effect::Fling, kMagnitudeFlags},    // battle-moves.md, Fling
	{Effect::Recycle, kMagnitudeFlags},  // battle-moves.md, Recycle
	{Effect::Yawn, kMagnitudeFlags},     // battle-moves.md, Yawn
	{Effect::PsychUp, kMagnitudeFlags},  // battle-moves.md, Psych Up
	{Effect::MudSport, kSportFlags},
	{Effect::WaterSport, kSportFlags},
	{Effect::Metronome, kSportFlags},
	{Effect::FollowMe, kSportFlags},
	{Effect::RaiseAllChance, kSportFlags},
	{Effect::RaiseAttackChance, kSportFlags},
	{Effect::RaiseDefenceChance, kSportFlags},
	{Effect::Rampage, kSportFlags},  // battle-moves.md, Petal Dance
	{Effect::RolePlay, kSportFlags},  // battle-moves.md, Role Play
	{Effect::WeightPower, kSportFlags},
	{Effect::AquaRing, kRingFlags},
	{Effect::Ingrain, kRingFlags},
	{Effect::Gravity, kGravityFlags},
	{Effect::Magnitude, kMagnitudeFlags},
	{Effect::Mimic, kSportFlags},
	{Effect::Sandstorm, kSportFlags},  // battle-moves.md, Sandstorm
	{Effect::SunnyDay, kSportFlags},  // battle-moves.md, Sunny Day
	{Effect::RainDance, kSportFlags},  // battle-moves.md, Rain Dance and Hail
	{Effect::Hail, kSportFlags},
	{Effect::StealthRock, kSportFlags},  // battle-moves.md, Stealth Rock
	{Effect::ToxicSpikes, kSportFlags},  // battle-moves.md, Toxic Spikes
	// battle-moves.md, Roar and Whirlwind: flag 5's is the status moves' own
	{Effect::Roar, kRingFlags | aiFlag::mask(aiFlag::Bit::Expert) | aiFlag::mask(aiFlag::Bit::Status)},
	// Sucker Punch under flags 0 and 7: flags 1 and 2 have draws of their own for it (battle-moves.md, Sucker
	// Punch).
	// battle-moves.md, Baton Pass: flag 2 draws for it; flag 5 has a test of its own
	{Effect::BatonPass, kRingFlags},
	{Effect::SuckerPunch, aiFlag::mask(aiFlag::Bit::Basic) | aiFlag::mask(aiFlag::Bit::Strongest)},
}};
// The status moves flag 0 may read Safeguard for, not measured at a side under it (battle-moves.md,
// Safeguard).
constexpr std::array kGuardUnmeasured{Effect::PutToSleep, Effect::Paralyse, Effect::Poison, Effect::Toxic,
                                      Effect::Yawn};
// The status moves the AI is measured with (battle.md, The enemy's choice).
constexpr std::array kStatusMeasured{Effect::Confuse, Effect::Swagger, Effect::PutToSleep, Effect::Paralyse,
                                     Effect::Bide, Effect::LuckyChant, Effect::LockOn, Effect::Teleport,
                                     Effect::Foresight, Effect::MeanLook, Effect::Haze, Effect::Imprison,
                                     Effect::MagnetRise, Effect::FocusEnergy, Effect::Poison,
                                     Effect::MudSport, Effect::WaterSport, Effect::AquaRing, Effect::FollowMe,
                                     Effect::Ingrain, Effect::Yawn, Effect::PsychUp, Effect::Fling,
                                     Effect::Recycle, Effect::Memento,
                                     Effect::Metronome, Effect::Reflect, Effect::LightScreen,
                                     Effect::MorningSun, Effect::Recover, Effect::Roost, Effect::Refresh,
                                     Effect::Rest,
                                     Effect::Acupressure, Effect::Gravity, Effect::Mimic, Effect::Toxic,
                                     Effect::WillOWisp, Effect::Safeguard, Effect::Protect, Effect::Taunt,
                                     Effect::Curse, Effect::Spite, Effect::Splash, Effect::Charge,
                                     Effect::Endeavor, Effect::Encore, Effect::Endure, Effect::LeechSeed,
                                     Effect::Copycat, Effect::Stockpile, Effect::Swallow, Effect::Disable,
                                     Effect::Assist, Effect::MirrorMove,
                                     Effect::WorrySeed, Effect::RolePlay, Effect::HelpingHand,
                                     Effect::Tailwind,
                                     Effect::Sandstorm, Effect::StealthRock, Effect::SunnyDay,
                                     Effect::ToxicSpikes,
                                     Effect::RainDance, Effect::Hail, Effect::Roar,
                                     Effect::BatonPass};

Result<void> measured(const Battler &self, const Battler &target, std::uint16_t id, const Move &m, std::uint32_t flags,
                      const Data &data, const Lasting &lasting) {
	const bool targetGuarded = lasting.targetGuarded;
	// Flag 1 at a target four times weak to the move's type (battle.md: Sandstorm; Sunny Day).
	const bool typedStatus = weatherSetBy(m.effect) != Weather::None || m.effect == Effect::StealthRock;
	if (typedStatus && aiFlag::has(flags, aiFlag::Bit::Attack) &&
	    typeScore(m.type, target.types, data.types, kNeutralScore) == kFourTimesScore) {
		return fail("battle: trainer AI flag 1 with a typed status move at a target four times weak to its "
		            "type is not measured");
	}
	// The weather moves' flags have terms for the AI's own abilities that work in the weather; flag 0 skips
	// its tests for some (battle-moves.md, Sunny Day; Rain Dance and Hail).
	if (const Weather w = weatherSetBy(m.effect); w != Weather::None && weatherAbility(w, self.ability)) {
		return fail(std::format("battle: the trainer AI's move of effect {} with ability {} is not measured",
		                        m.effect, self.ability));
	}
	const std::uint16_t e = m.effect;
	// Flag 0 reads Safeguard for confusion and Will-O-Wisp; for the other status moves it is not measured (battle.md,
	// Safeguard).
	if (targetGuarded && std::ranges::find(kGuardUnmeasured, static_cast<Effect>(e)) != kGuardUnmeasured.end()) {
		return fail(std::format("battle: the trainer AI with effect {} at a side under Safeguard is not measured", e));
	}
	if (!aiDamaging(m) && !statChange(m) && std::ranges::find(kStatusMeasured, static_cast<Effect>(e)) == kStatusMeasured.end()) {
		return fail(std::format("battle: the trainer AI with a move of effect {} is not measured", e));
	}
	if (e == Effect::Recoil) {
		return fail("battle: the trainer AI with a recoil move is not measured");
	}
	if (m.type == Type::Electric && aiDamaging(m) &&
	    (target.ability == Ability::VoltAbsorb || target.ability == Ability::MotorDrive)) {
		return fail(std::format("battle: the trainer AI with an Electric move at ability {} is not measured",
		                        target.ability));
	}
	// Flag 0's -10 at a Wonder Guard target the move is not super effective at (battle-moves.md, Magnitude;
	// Endeavor).
	if ((e == Effect::Magnitude || e == Effect::Endeavor || e == Effect::HiddenPower || e == Effect::Return ||
	     e == Effect::Frustration) &&
	    target.ability == Ability::WonderGuard) {
		return fail(std::format("battle: the trainer AI with effect {} at Wonder Guard is not measured", e));
	}
	if (std::ranges::any_of(kChantFlagsOnly, [&](Effect only) { return e == only; }) &&
	    (flags & ~aiFlag::kChantFlags) != 0) {
		return fail(std::format("battle: the trainer AI with a move of effect {} under flags past 0, 1, 5 and 7 is not "
		                        "measured",
		                        e));
	}
	if (std::ranges::find(kBasicFlagsOnly, static_cast<Effect>(e)) != kBasicFlagsOnly.end() &&
	    (flags & ~kBasicFlags) != 0) {
		return fail(std::format("battle: the trainer AI with a move of effect {} under flags past 0, 1 and 7 is not "
		                        "measured",
		                        e));
	}
	if (const auto limit = std::ranges::find(kMeasuredFlags, static_cast<Effect>(e), &std::pair<Effect, std::uint32_t>::first);
	    limit != kMeasuredFlags.end() && (flags & ~limit->second) != 0) {
		return fail(std::format("battle: the trainer AI with a move of effect {} under flags {:#x} is not measured", e,
		                        flags));
	}
	if ((e == Effect::Poison || e == Effect::Toxic) &&
	    (target.ability == Ability::Immunity || target.ability == Ability::MagicGuard ||
	     target.ability == Ability::PoisonHeal || target.ability == Ability::LeafGuard ||
	     target.ability == Ability::Hydration)) {
		return fail(std::format("battle: the trainer AI with a poison move at ability {} is not measured",
		                        target.ability));
	}
	// Will-O-Wisp: flag 0's -10 at Water Veil or Magic Guard, and flag 1's draw at a target 4 times weak to Fire
	// (battle-moves.md, Will-O-Wisp).
	if (e == Effect::WillOWisp &&
	    (target.ability == Ability::WaterVeil || target.ability == Ability::MagicGuard ||
	     (aiFlag::has(flags, aiFlag::Bit::Attack) &&
	      typeScore(m.type, target.types, data.types, kNeutralScore) == kFourTimesScore))) {
		return fail(std::format("battle: the trainer AI with Will-O-Wisp at ability {} or a target 4 times weak to "
		                        "Fire is not measured", target.ability));
	}
	// Leech Seed: flag 0's -10 at Magic Guard (battle-moves.md, Leech Seed).
	if (e == Effect::LeechSeed && target.ability == Ability::MagicGuard) {
		return fail("battle: the trainer AI with Leech Seed at Magic Guard is not measured");
	}
	// Curse: flag 0's tests with Simple, and its -10 at Magic Guard for a Ghost (battle-moves.md, Curse).
	if (e == Effect::Curse && (self.ability == Ability::Simple || target.ability == Ability::MagicGuard)) {
		return fail("battle: the trainer AI with Curse beside Simple or Magic Guard is not measured");
	}
	// Flag 1's draw for Reversal at a target 4 times weak to it, and for Detect (battle-moves.md, Flail and
	// Reversal; Protect and Detect).
	if ((e == Effect::Flail || e == Effect::Protect) && aiFlag::has(flags, aiFlag::Bit::Attack) &&
	    typeScore(m.type, target.types, data.types, kNeutralScore) == kFourTimesScore) {
		return fail("battle: the trainer AI with Reversal or Detect at a target 4 times weak to it is not measured");
	}
	if (e == Effect::LevelDamage && id != MoveId::SeismicToss && id != MoveId::NightShade) {
		return fail(std::format("battle: the trainer AI with move {} of effect 87 is not measured", id));
	}
	if (e == Effect::SonicBoom && id != MoveId::SonicBoom) {
		return fail(std::format("battle: the trainer AI with move {} of effect 130 is not measured", id));
	}
	if (((e == Effect::MultiHit || e == Effect::DoubleHit) && untouched(m, target, data.types)) ||
	    ((e == Effect::MultiHit || e == Effect::DoubleHit || fixedAmount(m)) &&
	     target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with a multi-hit or level-damage move at a target it cannot touch, or at "
		            "Wonder Guard, is not measured");
	}
	if (e == Effect::Bide && ((flags & ~aiFlag::kBideFlags) != 0 || target.types[0] == Type::Ghost ||
	                          target.types[1] == Type::Ghost || target.ability == Ability::WonderGuard)) {
		return fail("battle: the trainer AI with Bide under flags past 0, 1, 2 and 7, or at a Ghost type or Wonder "
		            "Guard, is not measured");
	}
	const bool expert = aiFlag::has(flags, aiFlag::Bit::Expert);
	if (e == Effect::LowerSpeedChance && expert) {
		return fail("battle: trainer AI flag 2 with a speed-drop chance (effect 70) is not measured");
	}
	if ((e == Effect::PutToSleep || e == Effect::Paralyse || e == Effect::Yawn) &&
	    (std::ranges::any_of(kStatusBlocks, [&](Ability a) { return target.ability == a; }) ||
	     (e == Effect::Paralyse && (effectFlags(m.type, target.types, data.types) & noneFlag) != 0))) {
		return fail(std::format("battle: the trainer AI with effect {} on ability {} or an immune type is not measured",
		                        e, target.ability));
	}
	if ((e == Effect::Confuse || e == Effect::Swagger) &&
	    (expert || aiFlag::has(flags, aiFlag::Bit::Flag8) || aiFlag::has(flags, aiFlag::Bit::SetupList) ||
	     target.ability == Ability::OwnTempo)) {
		return fail("battle: the trainer AI with a confusing move under flag 2, 8 or 10, or on Own Tempo, is not "
		            "measured");
	}
	return measuredStatMove(self, target, m, flags, data, lasting.winds);
}

// The stat-move refusals of measured(): what the AI's scoring of a stat change does not yet cover.
Result<void> measuredStatMove(const Battler &self, const Battler &target, const Move &m, std::uint32_t flags,
                              const Data &data, std::array<bool, 2> winds) {
	const std::uint16_t e = m.effect;
	const bool expert = aiFlag::has(flags, aiFlag::Bit::Expert);
	const auto change = statChange(m);
	if (!change) {
		return {};
	}
	if (change->also != Hp && aiFlag::has(flags, aiFlag::Bit::Setup)) {
		return fail("battle: trainer AI flag 3 with Calm Mind or Dragon Dance is not measured");
	}
	if (change->self && expert) {
		return fail(std::format("battle: trainer AI flag 2 with a move of effect {} is not measured", e));  // O90
	}
	if (!change->self && expert) {
		// Flag 2 reads the class of the target's main move: only a target whose damaging moves are all physical is
		// measured (battle.md, Flag 2).
		for (const std::uint16_t known : target.moves) {
			if (known != 0 && known < data.moves.size() && data.moves[known].kind == MoveKind::Special &&
			    data.moves[known].power > 0) {
				return fail("battle: trainer AI flag 2 with a stat drop at a target with a special move is not measured");
			}
		}
		if (change->stage == SpAttack || (change->stage == Speed && aiSpeed(self, winds[0]) == aiSpeed(target, winds[1]))) {
			return fail("battle: trainer AI flag 2 with a special attack drop, or a speed drop at equal speeds, is not "
			            "measured");
		}
	}
	const bool aim = change->stage == Accuracy || change->stage == Evasion;
	if (!statLowering(m) &&
	    (self.ability == Ability::Simple ||
	     (aim && (self.ability == Ability::NoGuard || target.ability == Ability::NoGuard)))) {
		return fail(std::format("battle: the trainer AI with ability {} or {} and a stat move is not measured",
		                        self.ability, target.ability));
	}
	return {};
}

// Haze changes nothing when none of the user's stages is below neutral and none of the target's above it (battle.md,
// Haze).
// The stages flag 0's Psych Up test reads, and those flag 2's reads (battle-moves.md, Psych Up).
constexpr std::array kPsychStages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion};
constexpr std::array kPsychExpertStages{Attack, Defence, SpAttack, SpDefence};

bool hazeChangesNothing(const Scoring &c) {
	for (std::size_t stage = Attack; stage <= Evasion; ++stage) {
		if (c.self.stages[stage] < kNeutralStage || c.target.stages[stage] > kNeutralStage) {
			return false;
		}
	}
	return true;
}

// Flag 0's moves that cannot work, each with the test that says so and what it loses (battle.md: Teleport; Lucky
// Chant; Lock-On; Foresight; Mean Look; Haze; Future Sight; Imprison; Magnet Rise; Captivate). Future Sight's test comes after the chart's, which ends
// flag 0 at a type it cannot touch.
using UselessTest = bool (*)(const Scoring &, const Move &);
struct Useless {
	Effect effect;
	UselessTest test;
	int change = score::kUseless;
};
const std::array<Useless, 67> kUselessWhen{{
	// Endeavor at a type it cannot touch (battle-moves.md, Endeavor); Hidden Power again (battle-moves.md,
	// Hidden Power).
	{Effect::Endeavor, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::HiddenPower, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Encore, [](const Scoring &c, const Move &) { return c.targetEncored; }, score::kEncored},
	{Effect::Disable, [](const Scoring &c, const Move &) { return c.targetDisabled; }, score::kDisabled},
	// Helping Hand with no partner standing (battle-moves.md, Helping Hand; `guess`).
	{Effect::HelpingHand, [](const Scoring &c, const Move &) { return c.partner == nullptr; }},
	// Worry Seed at an ability it cannot change or that already keeps sleep off, or at a sleeping target with
	// no move to use asleep (battle-moves.md, Worry Seed).
	{Effect::WorrySeed, [](const Scoring &c, const Move &) {
		 constexpr std::array kKept{Ability::Truant, Ability::Insomnia, Ability::VitalSpirit,
		                            Ability::Multitype};
		 const bool sleepMove = std::ranges::any_of(c.target.moves, [](std::uint16_t m) {
			 return m == raw(MoveId::SleepTalk) || m == raw(MoveId::Snore);
		 });
		 return std::ranges::contains(kKept, static_cast<Ability>(c.target.ability)) ||
		        ((c.target.status & kSleepBits) != 0 && !sleepMove);
	 }},
	// Stockpile at a count of 3; Spit Up and Swallow at 0, Swallow also at a type it cannot touch and, as
	// Recover's block, at full HP (battle-moves.md, Stockpile, Spit Up and Swallow). Spit Up's untouched
	// target is the damage test's.
	{Effect::Stockpile, [](const Scoring &c, const Move &) { return c.stockpile == kStockpileMost; }},
	{Effect::SpitUp, [](const Scoring &c, const Move &m) {
		 return c.stockpile == 0 && !untouched(m, c.target, c.data.types);
	 }},
	{Effect::Swallow, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Swallow, [](const Scoring &c, const Move &) { return c.stockpile == 0; }},
	{Effect::Swallow, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; }, score::kFullHp},
	// Copycat before any move, when the AI moves first (battle-moves.md, Copycat).
	{Effect::Copycat, [](const Scoring &c, const Move &) { return c.nothingUsed && c.selfSpeed > c.targetSpeed; }},
	// Self-Destruct: at a type it cannot touch; by the AI's last member against a side with more, or with none
	// (battle-moves.md, Self-Destruct).
	{Effect::Selfdestruct, [](const Scoring &c, const Move &m) { return untouched(m, c.target, c.data.types); }},
	{Effect::Selfdestruct, [](const Scoring &c, const Move &) { return c.selfReserves == 0 && c.targetReserves != 0; }},
	{Effect::Selfdestruct, [](const Scoring &c, const Move &) { return c.selfReserves == 0; }, score::kLastBlast},
	// Memento (battle-moves.md, Memento): at a Clear Body or White Smoke target unless the AI's has Mold
	// Breaker; at a target's Attack at the limit; -8 at its Special Attack there; with no member to come in.
	{Effect::Memento, [](const Scoring &c, const Move &) {
		 const auto a = static_cast<Ability>(c.target.ability);
		 return c.self.ability != raw(Ability::MoldBreaker) &&
		        (a == Ability::ClearBody || a == Ability::WhiteSmoke);
	 }},
	{Effect::Memento, [](const Scoring &c, const Move &) { return c.target.stages[Attack] == kMinStage; }},
	{Effect::Memento, [](const Scoring &c, const Move &) { return c.target.stages[SpAttack] == kMinStage; },
	 score::kMementoSpAttack},
	{Effect::Memento, [](const Scoring &c, const Move &) { return c.selfReserves == 0; }},
	// Last Resort that would fail (battle-moves.md, Last Resort).
	{Effect::LastResort,
	 [](const Scoring &c, const Move &) { return !lastResortReady(c.self, c.usedMoves); }},
	{Effect::Teleport, [](const Scoring &, const Move &) { return true; }},
	// Baton Pass with no member on the AI's side to come in (battle-moves.md, Baton Pass).
	{Effect::BatonPass, [](const Scoring &c, const Move &) { return c.selfReserves == 0; }},
	{Effect::LuckyChant, [](const Scoring &c, const Move &) { return c.chanting; }},
	{Effect::LockOn,
	 [](const Scoring &c, const Move &) {
		 return c.targetLocked || c.self.ability == Ability::NoGuard || c.target.ability == Ability::NoGuard;
	 }},
	{Effect::Foresight, [](const Scoring &c, const Move &) { return (c.target.condition & kIdentified) != 0; }},
	{Effect::MeanLook, [](const Scoring &c, const Move &) { return (c.target.condition & kHeld) != 0; }},
	{Effect::Haze, [](const Scoring &c, const Move &) { return hazeChangesNothing(c); }},
	// Fling with nothing to throw (battle-moves.md, Fling).
	{Effect::Fling, [](const Scoring &c, const Move &) { return c.self.item == 0; }},
	// Recycle with nothing used up; a held item is not read (battle-moves.md, Recycle).
	{Effect::Recycle, [](const Scoring &c, const Move &) { return c.usedItem == 0; }},
	// Psych Up with no stage of its own below neutral and none of the target's above (battle-moves.md, Psych
	// Up).
	{Effect::PsychUp, [](const Scoring &c, const Move &) {
		 return std::ranges::none_of(kPsychStages, [&](Stage k) {
			 return c.self.stages[k] < kNeutralStage || c.target.stages[k] > kNeutralStage;
		 });
	 }},
	{Effect::FutureSight,
	 [](const Scoring &c, const Move &m) { return c.foreseeing && !untouched(m, c.target, c.data.types); },
	 score::kForeseen},
	{Effect::Imprison,
	 [](const Scoring &c, const Move &) {
		 return (c.self.moveEffects & kImprisoning) == 0 && (c.target.moveEffects & kImprisonSeen) != 0;
	 }},
	{Effect::Captivate,
	 [](const Scoring &c, const Move &) {
		 return c.target.ability == Ability::Oblivious || !attracted(c.self, c.target, c.data);
	 }},
	{Effect::FocusEnergy, [](const Scoring &c, const Move &) { return (c.self.condition & kFocused) != 0; }},
	{Effect::FakeOut, [](const Scoring &c, const Move &) { return c.settled; }},
	{Effect::MudSport, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kMudSport) != 0; }},
	{Effect::WaterSport, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kWaterSport) != 0; }},
	{Effect::AquaRing, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kAquaRing) != 0; }},
	{Effect::Ingrain, [](const Scoring &c, const Move &) { return (c.self.moveEffects & kRooted) != 0; }},
	{Effect::Reflect, [](const Scoring &c, const Move &) { return c.screened[kReflect]; }, score::kScreenUp},
	{Effect::LightScreen, [](const Scoring &c, const Move &) { return c.screened[kLightScreen]; }, score::kScreenUp},
	{Effect::MorningSun, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; }, score::kFullHp},
	{Effect::Recover, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; },
	 score::kFullHp},
	{Effect::Roost, [](const Scoring &c, const Move &) { return c.self.hp == c.self.maxHp; }, score::kFullHp},
	// Acupressure with one of the AI's own stages at +6, or past +2 with Simple (battle-moves.md,
	// Acupressure).
	{Effect::Acupressure, [](const Scoring &c, const Move &) {
		 const auto stages = std::span(c.self.stages).subspan(Attack);
		 const std::uint8_t limit = c.self.ability == Ability::Simple ? kSimpleLimit : kMaxStage;
		 return std::ranges::any_of(stages, [&](std::uint8_t st) { return st >= limit; });
	 }},
	// Refresh with nothing to cure (battle-moves.md, Refresh).
	{Effect::Refresh, [](const Scoring &c, const Move &) {
		 return (c.self.status & (kPoisoned | kBadlyPoisoned | kBurned | kParalysed)) == 0;
	 }},
	{Effect::Gravity, [](const Scoring &c, const Move &) { return c.gravity; }},
	{Effect::Poison,
	 [](const Scoring &c, const Move &) {
		 return c.target.status != 0 || std::ranges::any_of(c.target.types, [](std::uint8_t t) {
			        return t == raw(Type::Poison) || t == raw(Type::Steel);
		        });
	 }},
	{Effect::Toxic,
	 [](const Scoring &c, const Move &) {
		 return c.target.status != 0 || std::ranges::any_of(c.target.types, [](std::uint8_t t) {
			        return t == raw(Type::Poison) || t == raw(Type::Steel);
		        });
	 }},
	{Effect::Safeguard, [](const Scoring &c, const Move &) { return c.guarded; }, score::kSafeguardUp},
	// battle-moves.md, Tailwind
	{Effect::Tailwind, [](const Scoring &c, const Move &) { return c.winds[0]; }},
	{Effect::Sandstorm, [](const Scoring &c, const Move &) { return c.weather == Weather::Sand; },
	 score::kWeatherUp},  // battle-moves.md, Sandstorm
	// Sunny Day at a target with Hydration and a status, else with sun up (battle-moves.md, Sunny Day).
	{Effect::SunnyDay,
	 [](const Scoring &c, const Move &) {
		 return c.target.ability == Ability::Hydration && c.target.status != 0;
	 }},
	{Effect::SunnyDay, [](const Scoring &c, const Move &) { return c.weather == Weather::Sun; },
	 score::kWeatherUp},
	// Rain Dance at a target with Hydration and a status, else with rain up; Hail with hail up, else at a
	// target with Ice Body (battle-moves.md, Rain Dance and Hail).
	{Effect::RainDance,
	 [](const Scoring &c, const Move &) {
		 return c.target.ability == Ability::Hydration && c.target.status != 0;
	 },
	 score::kWeatherUp},
	{Effect::RainDance, [](const Scoring &c, const Move &) { return c.weather == Weather::Rain; },
	 score::kWeatherUp},
	{Effect::Hail, [](const Scoring &c, const Move &) { return c.weather == Weather::Hail; },
	 score::kWeatherUp},
	{Effect::Hail, [](const Scoring &c, const Move &) { return c.target.ability == Ability::IceBody; },
	 score::kWeatherUp},
	// Knock Off at a target with no item, or with Sticky Hold (battle-moves.md, Knock Off).
	{Effect::KnockOff, [](const Scoring &c, const Move &) {
		 return c.target.item == 0 || c.target.ability == Ability::StickyHold;
	 }},
	// Stealth Rock with rocks already on the target's side, or no member there to come in (battle-moves.md,
	// Stealth Rock).
	{Effect::StealthRock,
	 [](const Scoring &c, const Move &) { return c.targetRocks || c.targetReserves == 0; }},
	// Toxic Spikes at two layers on the target's side, or no member there to come in (battle-moves.md, Toxic
	// Spikes).
	{Effect::ToxicSpikes,
	 [](const Scoring &c, const Move &) {
		 return c.targetSpikes == kToxicSpikesMost || c.targetReserves == 0;
	 }},
	// battle-moves.md, Leech Seed
	{Effect::LeechSeed, [](const Scoring &c, const Move &) { return seedless(c.target); }},
	// Roar and Whirlwind with no member on the target's side to come in, or at Suction Cups (battle-moves.md,
	// Roar and Whirlwind); Roar's test for Soundproof is not measured, as the sound load refuses Soundproof.
	{Effect::Roar,
	 [](const Scoring &c, const Move &) {
		 return c.targetReserves == 0 || c.target.ability == Ability::SuctionCups;
	 }},
	// Curse: a Ghost's at a target already cursed; another's with its Attack stage at the limit, else its Defence's
	// (battle-moves.md, Curse).
	{Effect::Curse,
	 [](const Scoring &c, const Move &) {
		 return ghostly(c.self) ? (c.target.condition & kCursed) != 0 : c.self.stages[Attack] == kMaxStage;
	 }},
	{Effect::Curse, [](const Scoring &c, const Move &) { return !ghostly(c.self) && c.self.stages[Defence] == kMaxStage; },
	 score::kCurseDefenceTop},
	{Effect::WillOWisp,
	 [](const Scoring &c, const Move &) {
		 return c.targetGuarded || c.target.status != 0 ||
		        std::ranges::any_of(c.target.types, [](std::uint8_t t) { return t == raw(Type::Fire); });
	 }},
	{Effect::MagnetRise,
	 [](const Scoring &c, const Move &) {
		 return (c.self.moveEffects & kMagnetRisen) != 0 || c.self.ability == Ability::Levitate ||
		        std::ranges::find(c.self.types, raw(Type::Flying)) != c.self.types.end();
	 }},
}};

// Flag 0: a move that cannot work loses (battle.md, The enemy's choice; Confusion; Sleep; Teleport;
// battle-moves.md, Lucky Chant; Lock-On; Calm Mind).
// One of flag 0's loads of the target's ability, and the abilities its script tests next (battle.md, The AI's
// ability guess).
struct AbilityLoad {
	std::array<Ability, 6> tested{};
	std::size_t count = 0;
};
constexpr AbilityLoad kAbsorbLoad{{Ability::VoltAbsorb, Ability::MotorDrive, Ability::WaterAbsorb, Ability::FlashFire,
                                   Ability::WonderGuard, Ability::Levitate},
                                  6};
constexpr AbilityLoad kSoundLoad{{Ability::Soundproof}, 1};
constexpr AbilityLoad kCutterLoad{{Ability::HyperCutter}, 1};
constexpr AbilityLoad kClearBodyLoad{{Ability::ClearBody, Ability::WhiteSmoke}, 2};
constexpr AbilityLoad kPoisonLoad{{Ability::Immunity, Ability::MagicGuard, Ability::PoisonHeal, Ability::LeafGuard}, 4};
constexpr AbilityLoad kRainLoad{{Ability::Hydration}, 1};
constexpr AbilityLoad kIceBodyLoad{{Ability::IceBody}, 1};
constexpr AbilityLoad kWispLoad{{Ability::WaterVeil, Ability::MagicGuard}, 2};
constexpr AbilityLoad kCurseLoad{{Ability::MagicGuard}, 1};
constexpr AbilityLoad kNoGuardLoad{{Ability::NoGuard}, 1};
constexpr AbilityLoad kWonderGuardLoad{{Ability::WonderGuard}, 1};
constexpr AbilityLoad kDampLoad{{Ability::Damp}, 1};  // Self-Destruct's (battle-moves.md, Self-Destruct)
// Worry Seed's (battle-moves.md, Worry Seed).
constexpr AbilityLoad kWorryLoad{
	{Ability::Truant, Ability::Insomnia, Ability::VitalSpirit, Ability::Multitype}, 4};
// Magnitude's: a Mold Breaker test on the load before, then Levitate's load (battle-moves.md, Magnitude).
constexpr AbilityLoad kMagnitudeLoad{{Ability::MoldBreaker, Ability::Levitate}, 2};
// The effects whose guess is the sound load alone (battle.md, The AI's ability guess).
constexpr std::array kSoundOnly{Effect::PlainDamage, Effect::LowerAttack, Effect::Poison, Effect::FocusEnergy,
                                Effect::FakeOut, Effect::Drain, Effect::MudSport, Effect::WaterSport,
                                Effect::AquaRing, Effect::Ingrain, Effect::RaiseAllChance, Effect::WakeUpSlap,
                                Effect::FollowMe, Effect::Metronome, Effect::RaiseAttackChance,
                                Effect::RaiseDefenceChance,
                                Effect::Reflect, Effect::LightScreen, Effect::MorningSun, Effect::Recover,
                                Effect::Roost, Effect::Rest,
                                Effect::Refresh, Effect::Acupressure, Effect::Feint, Effect::Gravity,
                                Effect::Mimic, Effect::HighCritical, Effect::Earthquake, Effect::Revenge,
                                Effect::SuckerPunch, Effect::Recharge, Effect::Safeguard, Effect::Flail,
                                Effect::Protect, Effect::Taunt, Effect::Spite, Effect::Gust, Effect::Splash,
                                Effect::Charge, Effect::Endeavor, Effect::Rage, Effect::HiddenPower,
                                Effect::Encore, Effect::Selfdestruct, Effect::Rollout, Effect::Endure,
                                Effect::Copycat, Effect::Stockpile, Effect::SpitUp, Effect::Swallow,
                                Effect::Assist,
                                Effect::Payback, Effect::Assurance, Effect::BrickBreak, Effect::FuryCutter,
                                Effect::UTurn, Effect::BeatUp, Effect::Disable, Effect::HelpingHand,
                                Effect::BugBite, Effect::KnockOff, Effect::Chatter, Effect::Uproar,
                                Effect::Rampage, Effect::Tailwind,
                                Effect::Sandstorm, Effect::StealthRock, Effect::Roar,
                                Effect::ToxicSpikes,
                                Effect::BatonPass, Effect::RolePlay};
// The abilities the AI always knows: a load reads them with no draw.
constexpr std::array<Ability, 3> kAlwaysKnown{Ability::ShadowTag, Ability::MagnetPull, Ability::ArenaTrap};

// Flag 0's loads of the target's ability for one move, before its scores: a target whose species has two abilities
// draws once per load, an odd draw the first. The engine reads the true ability after, so a load whose tests one of
// the two abilities meets is refused, as are the loads of effects not walked. The AI's memory of a shown ability is
// not played: a load always draws (battle.md, The AI's ability guess).
Result<void> guessAbilities(Scoring &c, std::size_t s, const Move &m) {
	const Battler &target = c.target;
	if (target.species >= c.data.species.size()) {
		return fail(std::format("battle: no species {}", target.species));
	}
	const auto &pair = c.data.species[target.species].abilities;
	const auto known = static_cast<Ability>(target.ability);
	if (pair[0] == 0 || pair[1] == 0 || std::ranges::find(kAlwaysKnown, known) != kAlwaysKnown.end()) {
		return {};
	}
	std::array<const AbilityLoad *, 4> loads{};
	std::size_t count = 0;
	if (aiDamaging(m) && untouched(m, target, c.data.types)) {
		return fail("battle: the trainer AI's ability guess for a move without effect is not measured");
	}
	if (aiDamaging(m) && c.estimated[s] != 0 && c.self.ability != static_cast<std::uint8_t>(Ability::MoldBreaker)) {
		loads[count++] = &kAbsorbLoad;
	}
	loads[count++] = &kSoundLoad;
	const bool poisonProof = std::ranges::any_of(target.types, [](std::uint8_t t) {
		return t == raw(Type::Poison) || t == raw(Type::Steel);
	});
	if (m.effect == Effect::LowerAttack && target.stages[Attack] != kMinStage) {
		loads[count++] = &kCutterLoad;
		loads[count++] = &kClearBodyLoad;
	} else if ((m.effect == Effect::Poison || m.effect == Effect::Toxic) && !poisonProof) {
		loads[count++] = &kPoisonLoad;
		loads[count++] = &kRainLoad;
	} else if (m.effect == Effect::WillOWisp) {
		loads[count++] = &kWispLoad;
	} else if (m.effect == Effect::SunnyDay || m.effect == Effect::RainDance) {
		loads[count++] = &kRainLoad;
	} else if (m.effect == Effect::Hail) {
		// Only past the test for hail already up (battle-moves.md, Rain Dance and Hail).
		if (c.weather != Weather::Hail) {
			loads[count++] = &kIceBodyLoad;
		}
	} else if (m.effect == Effect::Curse) {
		// A Ghost's Curse loads the target's again unless it is already cursed (battle-moves.md, Curse).
		if (ghostly(c.self) && (target.condition & kCursed) == 0) {
			loads[count++] = &kCurseLoad;
		}
	} else if (m.effect == Effect::LeechSeed) {
		// Only past the seeded and Grass tests (battle-moves.md, Leech Seed).
		if (!seedless(target)) {
			loads[count++] = &kCurseLoad;
		}
	} else if (m.effect == Effect::Minimize) {
		loads[count++] = &kNoGuardLoad;
	} else if (m.effect == Effect::WeightPower || m.effect == Effect::Return || m.effect == Effect::Frustration) {
		loads[count++] = &kWonderGuardLoad;
	} else if (m.effect == Effect::Selfdestruct) {
		if (c.self.ability != raw(Ability::MoldBreaker)) {
			loads[count++] = &kDampLoad;
		}
	} else if (m.effect == Effect::WorrySeed) {
		loads[count++] = &kWorryLoad;
	} else if (m.effect == Effect::Tickle || m.effect == Effect::Memento) {
		// Clear Body's load, unless the user has Mold Breaker (battle-moves.md, Tickle; Memento).
		if (c.self.ability != raw(Ability::MoldBreaker)) {
			loads[count++] = &kClearBodyLoad;
		}
	} else if (m.effect == Effect::Magnitude) {
		loads[count++] = &kMagnitudeLoad;
		loads[count++] = &kWonderGuardLoad;
	} else if (std::ranges::find(kSoundOnly, static_cast<Effect>(m.effect)) == kSoundOnly.end()) {
		return fail(std::format("battle: the trainer AI's ability guess with a move of effect {} is not measured",
		                        static_cast<int>(m.effect)));
	}
	for (std::size_t i = 0; i < count; ++i) {
		c.rng.next();  // the guess: the engine reads the true ability, so the drawn one is not kept
		const auto tested = std::span(loads[i]->tested).first(loads[i]->count);
		for (std::uint8_t a : pair) {
			if (std::ranges::find(tested, static_cast<Ability>(a)) != tested.end()) {
				return fail(std::format("battle: the trainer AI's guess between abilities {} and {} is not measured",
				                        pair[0], pair[1]));
			}
		}
	}
	return {};
}

Result<void> scoreBasic(Scoring &c, std::size_t s, const Move &m) {
	if (auto r = guessAbilities(c, s, m); !r) {
		return r;
	}
	const Battler &self = c.self, &target = c.target;
	if ((m.effect == Effect::Confuse || m.effect == Effect::Swagger) && (target.condition & kConfusionTurns) != 0) {
		c.score[s] += score::kConfused;
	} else if ((m.effect == Effect::Confuse || m.effect == Effect::Swagger) && c.targetGuarded) {
		c.score[s] += score::kUseless;  // battle-moves.md, Safeguard
	}
	if ((m.effect == Effect::PutToSleep || m.effect == Effect::Paralyse || m.effect == Effect::Yawn) &&
	    target.status != 0) {
		c.score[s] += score::kUseless;
	}
	// A damaging move the chart gives no effect against the target (battle.md, The enemy's choice: flag 0).
	if (aiDamaging(m) && untouched(m, target, c.data.types)) {
		c.score[s] += score::kUseless;
	}
	for (const Useless &u : kUselessWhen) {
		if (m.effect == u.effect && u.test(c, m)) {
			c.score[s] += u.change;
			return {};  // the first penalty ends flag 0's script for the move (battle-moves.md, Captivate)
		}
	}
	const auto change = statChange(m);
	if (!change) {
		return {};
	}
	// The first stage at its limit, else the second (battle.md: Calm Mind; Tickle).
	const Battler &whose = change->self ? self : target;
	const std::uint8_t limit = change->amount > 0 ? kMaxStage : kMinStage;
	if (whose.stages[change->stage] == limit) {
		c.score[s] += score::kUseless;
	} else if (change->also != Hp && whose.stages[change->also] == limit) {
		c.score[s] += score::kCalmMindHalf;
	} else if (!change->self) {
		auto blocked = keptByAbility(target, change->stage);
		if (!blocked) {
			return std::unexpected(blocked.error());
		}
		c.score[s] += *blocked ? score::kUseless : 0;
	}
	return {};
}

// Flag 1: a knock-out gains, a weaker move loses (battle.md, Flag 1).
Result<void> scoreAttack(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		if (moveScore(m, c.target, c.data) == kFourTimesScore) {
			return fail("battle: trainer AI flag 1 with a status move of a four-times effective type is not measured");
		}
		return {};
	}
	if (m.effect == Effect::Selfdestruct) {
		return fail("battle: trainer AI flag 1 with Self-Destruct is not measured");
	}
	if (c.estimated[s] >= c.target.hp) {
		c.score[s] += m.effect == Effect::PriorityDamage ? score::kQuickKnockOut : score::kKnockOut;
	} else if (c.estimated[s] != 0 && c.estimated[s] < c.best) {
		// -1 for a weaker move, not for one estimated at 0 (battle-moves.md, Magnitude).
		c.score[s] += score::kWeaker;
	} else if (moveScore(m, c.target, c.data) == kFourTimesScore) {
		return fail("battle: trainer AI flag 1 with a four-times effective move short of a knock-out is not measured");
	}
	return {};
}

// Flag 2's Wring Out (battle-moves.md, Wring Out): -1 at a target it does not hurt fully, or below half HP;
// at full HP +1 with the target faster, else +2, then a draw for +1; above 85% a draw for +1. Equal speeds
// at full HP are refused: the game's turn-order test draws on a tie.
Result<void> scoreWringOut(Scoring &c, std::size_t s, const Move &m) {
	const std::uint32_t theirs = hpPercent(c.target);
	if (moveScore(m, c.target, c.data) <= kHalfScore || theirs < kWringLow) {
		c.score[s] -= kWringChange;
	} else if (c.target.hp == c.target.maxHp) {
		const auto targetSpeed = aiSpeed(c.target, c.winds[1]), selfSpeed = aiSpeed(c.self, c.winds[0]);
		if (targetSpeed == selfSpeed) {
			return fail("battle: trainer AI flag 2 with Wring Out at equal speeds is not measured");
		}
		c.score[s] += targetSpeed > selfSpeed ? kWringChange : kWringFullSlower;
		c.chance(s, kWringOdds, kWringChange);
	} else if (theirs > kWringHigh) {
		c.chance(s, kWringOdds, kWringChange);
	}
	return {};
}

// Flag 2's Memento (battle-moves.md, Memento): -1 at a target's evasion past +0, a draw for another -1 past
// +3; then by the AI's own HP: at 80% or more, unless the target moves first (`guess`), a draw for -3; above
// half, a draw for -1; else a draw for +1, and at 30% or less another. Equal speeds are refused.
Result<void> scoreMemento(Scoring &c, std::size_t s) {
	const std::uint32_t own = hpPercent(c.self);
	const auto targetSpeed = aiSpeed(c.target, c.winds[1]), selfSpeed = aiSpeed(c.self, c.winds[0]);
	if (own >= kMementoHealthy && targetSpeed == selfSpeed) {
		return fail("battle: trainer AI flag 2 with Memento at equal speeds is not measured");
	}
	if (c.target.stages[Evasion] >= kMementoEvasive) {
		c.score[s] += -kMementoChange;
		if (c.target.stages[Evasion] >= kMementoVeryEvasive) {
			c.chance(s, kHalfOdds, -kMementoChange);
		}
	}
	if (own >= kMementoHealthy && targetSpeed < selfSpeed) {
		c.chance(s, kFlag2Odds, kMementoHealthyFall);
	} else if (own > kMementoHalf) {
		c.chance(s, kFlag2Odds, -kMementoChange);
	} else {
		c.chance(s, kHalfOdds, kMementoChange);
		if (own <= kMementoLow) {
			c.chance(s, kFlag2Odds, kMementoChange);
		}
	}
	return {};
}

// Flag 2's stat-drop blocks (battle.md, Flag 2), Bide's (battle-moves.md, Bide) and a resisted drain's
// (battle.md, Absorb).
Result<void> scoreExpert(Scoring &c, std::size_t s, const Move &m) {
	const Battler &self = c.self, &target = c.target;
	const std::uint32_t own = hpPercent(self), theirs = hpPercent(target);
	if (m.effect == Effect::Bide && own <= kBideHealthy) {
		c.score[s] += kDisfavour;
	}
	if (m.effect == Effect::BrickBreak &&
	    std::ranges::any_of(c.targetScreens, [](Screened up) { return up != Screened::None; })) {
		c.score[s] += kScreenBreak;
	}
	if (m.effect == Effect::Drain && moveScore(m, target, c.data) <= kHalfScore) {
		c.chance(s, kFlag2Odds, kResistedDrain);
	}
	// Psych Up (battle-moves.md, Psych Up): -2 with no target stage past +2; else +1 with one of its own below
	// +1 and +2 with its evasion below +1; else a draw for -2.
	if (m.effect == Effect::PsychUp) {
		const auto high = [&](Stage k) { return target.stages[k] > kPsychHighStage; };
		const auto low = [&](Stage k) { return self.stages[k] <= kNeutralStage; };
		if (!std::ranges::any_of(kPsychExpertStages, high) && !high(Evasion)) {
			c.score[s] += kDisfavour;
		} else if (std::ranges::any_of(kPsychExpertStages, low)) {
			c.score[s] += kPsychOwnLow;
		} else if (low(Evasion)) {
			c.score[s] += kPsychOwnEvasionLow;
		} else {
			c.chance(s, kFlag2Odds, kDisfavour);
		}
	}
	// Fling with nothing to throw (battle-moves.md, Fling): -1 at a target it does not hurt fully, else -2.
	// Recycle (battle-moves.md, Recycle): a draw for +1 with one of three items used up, else -2.
	if (m.effect == Effect::Recycle) {
		if (std::ranges::contains(kRecycleWorth, c.usedItem)) {
			c.chance(s, kFlag2Odds, kRecycleFavour);
		} else {
			c.score[s] += kDisfavour;
		}
	}
	// Leaf Storm (battle-moves.md, Leaf Storm): -1 at a target it does not hurt fully; else -1 unless its own
	// HP is above 80% with the target moving first, or above 60% with it not. No draw.
	if (m.effect == Effect::SpAttackFall) {
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		if (moveScore(m, target, c.data) <= kHalfScore) {
			c.score[s] += kFallChange;
		} else if (targetSpeed == selfSpeed) {
			return fail("battle: trainer AI flag 2 with Leaf Storm at equal speeds is not measured");
		} else if (own <= (targetSpeed > selfSpeed ? kFallHealthyFirst : kFallHealthy)) {
			c.score[s] += kFallChange;
		}
	}
	// SolarBeam (battle-moves.md, SolarBeam), first match: -2 at a target it does not hurt fully; +2 in sun;
	// +2 holding a Power Herb; -2 at a target seen using Protect (refused: the record of seen moves is not
	// kept); -1 at 38% of its own HP or less. No draw.
	if (m.effect == Effect::SolarBeam) {
		const bool guarding = std::ranges::any_of(target.moves, [&](std::uint16_t id) {
			return id != 0 && id < c.data.moves.size() && c.data.moves[id].effect == raw(Effect::Protect);
		});
		if (moveScore(m, target, c.data) <= kHalfScore) {
			c.score[s] -= kBeamChange;
		} else if (c.weather == Weather::Sun || self.item == kPowerHerb) {
			c.score[s] += kBeamChange;
		} else if (guarding) {
			return fail("battle: trainer AI flag 2 with SolarBeam at a target that knows Protect is not "
			            "measured");
		} else if (own <= kBeamLowHp) {
			c.score[s] += kBeamLow;
		}
	}
	// Last Resort (battle-moves.md, Last Resort): -1 at a target it does not hurt fully, else +1 when it
	// would work. No draw.
	if (m.effect == Effect::LastResort) {
		if (moveScore(m, target, c.data) <= kHalfScore) {
			c.score[s] -= kResortChange;
		} else if (lastResortReady(self, c.usedMoves)) {
			c.score[s] += kResortChange;
		}
	}
	// Role Play (battle-moves.md, Role Play): -1 when the AI already has a sought ability; else a 50% draw
	// for +2 at a target with one, -1 at one without. The AI reads the target's species' ability, or the one
	// it has seen: a species with two, or a battler whose ability is not its species' own, is refused.
	if (m.effect == Effect::RolePlay) {
		const auto sought = [](std::uint8_t a) {
			return std::ranges::contains(kRolePlaySought, static_cast<Ability>(a));
		};
		if (sought(self.ability)) {
			c.score[s] += kRolePlayNone;
		} else if (target.species >= c.data.species.size()) {
			return fail(std::format("battle: no species {}", target.species));
		} else if (const auto &kinds = c.data.species[target.species].abilities;
		           (kinds[1] != 0 && kinds[1] != kinds[0]) || kinds[0] != target.ability) {
			return fail("battle: trainer AI flag 2 with Role Play at a species of two abilities, or at one "
			            "whose ability has changed, is not measured");
		} else if (sought(target.ability)) {
			c.chance(s, kRolePlayOdds, kRolePlayWorth);
		} else {
			c.score[s] += kRolePlayNone;
		}
	}
	if (m.effect == Effect::WringOut) {
		if (auto r = scoreWringOut(c, s, m); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Memento) {
		if (auto r = scoreMemento(c, s); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Fling) {
		c.score[s] += moveScore(m, target, c.data) <= kHalfScore ? kFlingResisted : kDisfavour;
	}
	if (m.effect == Effect::Brine) {
		if (moveScore(m, target, c.data) <= kHalfScore) {
			c.score[s] -= kBrineChange;
		} else if (theirs <= kBrineLowHp) {
			c.score[s] += kBrineChange;
			c.chance(s, kHalfOdds, kBrineChange);
		}
	}
	// The Sports: +1 at a target of the type they weaken, else -1, and -1 under half HP (battle-moves.md, Mud
	// Sport; Water Sport).
	constexpr std::array<std::pair<Effect, Type>, 2> kSportTargets{{{Effect::MudSport, Type::Electric},
	                                                                 {Effect::WaterSport, Type::Fire}}};
	for (const auto &[sport, weakened] : kSportTargets) {
		if (m.effect == sport) {
			const bool hit = std::ranges::contains(target.types, raw(weakened));
			c.score[s] += own >= kSportHealthy && hit ? kSportChange : -kSportChange;
		}
	}
	if (m.effect == Effect::Roar) {
		const bool raised =
			std::ranges::any_of(kRoarStages, [&](Stage k) { return target.stages[k] > kRoarRaisedStage; });
		if (c.targetTurnsIn > kRoarSettledTurns) {
			c.chance(s, kRoarOdds, kRoarFavour);
			c.chance(s, kRockOdds, kRoarFavour);
		} else if (raised || c.targetRocks) {
			c.chance(s, kRockOdds, kRoarFavour);
		} else {
			c.score[s] += kRoarDisfavour;
		}
	}
	// Stealth Rock and Toxic Spikes: a draw for +1, and on a pass a second for +1 when the AI knows Roar or
	// Whirlwind (battle-moves.md, Stealth Rock; Toxic Spikes).
	if ((m.effect == Effect::StealthRock || m.effect == Effect::ToxicSpikes) && c.chance(s, kRockOdds, 1) &&
	    std::ranges::any_of(self.moves,
	                        [](std::uint16_t k) { return k == MoveId::Roar || k == MoveId::Whirlwind; })) {
		c.chance(s, kRoarOdds, 1);
	}
	// The weather moves: -1 at low HP, else +1 with another weather up, and Hail's +2 more when the AI knows
	// Blizzard (battle-moves.md, Sunny Day; Rain Dance and Hail).
	if (const Weather w = weatherSetBy(m.effect); w != Weather::None && m.effect != Effect::Sandstorm) {
		const bool other = c.weather != Weather::None && c.weather != w;
		const bool blizzard = w == Weather::Hail && std::ranges::contains(self.moves, raw(MoveId::Blizzard));
		c.score[s] += own < kWeatherHealthy ? -kWeatherChange
		              : other                ? kWeatherChange + (blizzard ? score::kBlizzardKnown : 0)
		                                     : 0;
	}
	const auto change = statChange(m);
	if (!change || change->self) {
		return {};
	}
	const int hurtTarget = theirs <= kHpHurt ? kDisfavour : 0;
	switch (change->stage) {
	case Attack:
		if (target.stages[Attack] != kNeutralStage) {
			c.score[s] -= own > kHpHealthy ? 1 : kFavour;
			if (target.stages[Attack] <= kLowStage) {
				c.chance(s, kFlag2Odds, kDisfavour);
			}
		}
		c.score[s] += hurtTarget;
		break;
	case Defence:
	case SpDefence:
	case Evasion:
		if (own < kHpHurt || target.stages[change->stage] <= kLowStage) {
			c.chance(s, kFlag2Odds, kDisfavour);
		}
		c.score[s] += hurtTarget;
		break;
	case Speed:
		if (aiSpeed(c.target, c.winds[1]) > aiSpeed(c.self, c.winds[0])) {
			c.chance(s, kSpeedOdds, kFavour);
		} else {
			c.score[s] += kSlowerDrop;
		}
		break;
	case Accuracy:
		if (own < kHpHurt || theirs <= kHpHurt) {
			c.chance(s, kAccuracyOdds, -1);
		}
		if (self.stages[Accuracy] <= kLowAccuracy) {
			c.chance(s, kOwnAccuracyOdds, kDisfavour);
		}
		if (own <= kHpHurt && target.stages[Accuracy] != kNeutralStage) {
			if (own < kHpLow || theirs < kHpLow) {
				c.score[s] += kDisfavour;
			} else {
				c.chance(s, kAccuracyHurtOdds, kDisfavour);
			}
		}
		break;
	default: break;
	}
	return {};
}

// Flag 3: on the first turn only, the set-up effects of its list (battle.md, Flag 3).
Result<void> scoreSetup(Scoring &c, std::size_t s, const Move &m) {
	if (c.turn == 0 && (statChange(m) || m.effect == Effect::Confuse || m.effect == Effect::Paralyse)) {
		c.chance(s, kSetupOdds, kFavour);
	}
	return {};
}

// Flag 5: status moves (battle.md, Flag 5).
Result<void> scoreStatus(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		c.chance(s, kStatusOdds, kFavour);
	}
	return {};
}

// Flag 7's term for Discharge, which also hits the AI's partner (battle-doubles.md, Discharge): no draw.
Result<int> dischargePartner(const Battler *partner) {
	if (partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Discharge and no partner standing is not measured");
	}
	const auto has = [&](Type t) { return partner->types[0] == t || partner->types[1] == t; };
	if (partner->ability == Ability::MotorDrive || partner->ability == Ability::VoltAbsorb) {
		return score::kPartnerSafe;
	}
	if (has(Type::Water) || has(Type::Flying)) {
		return score::kPartnerWeak;
	}
	return has(Type::Ground) ? score::kPartnerSafe : score::kPartnerHit;
}

// Flag 7's partner branch for Future Sight (battle-moves.md, Future Sight), not decoded: refused beside a
// partner that knows Future Sight or Doom Desire.
Result<int> futureSightPartner(const Battler *partner) {
	const auto knows = [&](MoveId id) { return std::ranges::find(partner->moves, raw(id)) != partner->moves.end(); };
	if (partner != nullptr && (knows(MoveId::FutureSight) || knows(MoveId::DoomDesire))) {
		return fail("battle: trainer AI flag 7 with Future Sight beside a partner that knows it or Doom Desire is not "
		            "measured");
	}
	return 0;
}

// Flag 7's term for Earthquake, which also hits the AI's partner (battle-moves.md, Earthquake): no draw.
Result<int> quakePartner(const Battler *partner) {
	if (partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Earthquake and no partner standing is not measured");
	}
	const auto has = [&](Type t) { return std::ranges::contains(partner->types, raw(t)); };
	if ((partner->moveEffects & kMagnetRisen) != 0 || partner->ability == Ability::Levitate || has(Type::Flying)) {
		return score::kQuakeFloats;
	}
	if (has(Type::Fire) || has(Type::Electric) || has(Type::Poison) || has(Type::Rock)) {
		return score::kQuakeWeak;
	}
	return score::kQuakeHit;
}

using PartnerTerm = Result<int> (*)(const Battler *partner);
constexpr std::array<std::pair<MoveId, PartnerTerm>, 4> kPartnerTerms{{{MoveId::Discharge, dischargePartner},
                                                                       {MoveId::FutureSight, futureSightPartner},
                                                                       {MoveId::Earthquake, quakePartner},
                                                                       {MoveId::Magnitude, quakePartner}}};

// Flag 7's move list: the term for the AI's partner of a move that names one.
Result<void> partnerTerm(Scoring &c, std::size_t s) {
	for (const auto &[id, term] : kPartnerTerms) {
		if (c.self.moves[s] == raw(id)) {
			auto change = term(c.partner);
			if (!change) {
				return std::unexpected(change.error());
			}
			c.score[s] += *change;
		}
	}
	return {};
}

// Follow Me under flag 7 (battle-moves.md, Follow Me): one draw, and on 64 or more a change by the AI's own
// HP band and its partner's, each band above 30%, 50% and 90% of the HP. Rows are the AI's band, columns its
// partner's, lowest first.
constexpr std::uint8_t kFollowOdds = 64;
constexpr std::array<std::uint32_t, 3> kFollowBands{30, 50, 90};
constexpr std::array<std::array<int, 4>, 4> kFollowChange{{
	{-5, -5, -5, -5},
	{2, 1, -2, -2},
	{2, 1, -1, -2},
	{3, 2, 1, -1},
}};

std::size_t followBand(const Battler *b) {
	const std::uint32_t percent = b == nullptr || b->maxHp == 0 ? 0 : hpPercent(*b);
	return static_cast<std::size_t>(std::ranges::count_if(kFollowBands, [&](std::uint32_t edge) { return percent > edge; }));
}

Result<void> followTerm(Scoring &c, std::size_t s) {
	c.chance(s, kFollowOdds, kFollowChange[followBand(&c.self)][followBand(c.partner)]);
	return {};
}

// Flag 7's Gravity block (battle-moves.md, Gravity): what floats is Levitate, the Flying type or Magnet Rise.
// The AI reads its own side's abilities; a foe's counts only when its species has Levitate alone, and a
// species with Levitate as one of two is refused, as the AI's memory of a shown ability is not played. Every
// slot is read, fainted or not: the engine refuses a fainted one, whose stale values it does not keep as the
// game does.
constexpr std::uint8_t kFloatOdds = 64;

Result<bool> floats(const Scoring &c, const Battler *b, bool foe) {
	if (b == nullptr || b->hp == 0) {
		return fail("battle: trainer AI flag 7 with Gravity beside an empty or fainted slot is not measured");
	}
	bool levitates = b->ability == Ability::Levitate;
	if (foe) {
		if (b->species >= c.data.species.size()) {
			return fail(std::format("battle: no species {}", b->species));
		}
		const auto &pair = c.data.species[b->species].abilities;
		const bool two = pair[0] != 0 && pair[1] != 0;
		const bool either = pair[0] == raw(Ability::Levitate) || pair[1] == raw(Ability::Levitate);
		if (two && either) {
			return fail("battle: trainer AI flag 7 with Gravity at a foe that may have Levitate is not measured");
		}
		levitates = !two && either;
	}
	return levitates || std::ranges::find(b->types, raw(Type::Flying)) != b->types.end() ||
	       (b->moveEffects & kMagnetRisen) != 0;
}

Result<void> gravityTerm(Scoring &c, std::size_t s) {
	if (c.gravity) {
		c.score[s] += score::kGravityUp;
		return {};
	}
	const std::array<std::pair<const Battler *, bool>, 4> walk{
		{{&c.self, false}, {c.partner != nullptr ? c.partner : c.fallenPartner, false}, {&c.target, true},
		 {c.targetPartner, true}}};
	for (const auto &[b, foe] : walk) {
		auto up = floats(c, b, foe);
		if (!up) {
			return std::unexpected(up.error());
		}
		if (!*up) {
			continue;
		}
		if (foe) {
			c.chance(s, kFloatOdds, score::kFoeFloats);
		} else {
			c.score[s] += score::kOwnFloats;
		}
	}
	return {};
}

// Flag 7's Sandstorm block (battle-moves.md, Sandstorm): +2 for the AI itself and +2 for its partner, each
// that is a Rock type or has Sand Veil. No draw. Without a partner standing it is refused: what the game
// reads there is not measured.
Result<void> sandTerm(Scoring &c, std::size_t s) {
	if (c.partner == nullptr) {
		return fail("battle: trainer AI flag 7 with Sandstorm and no partner standing is not measured");
	}
	for (const Battler *b : {&c.self, c.partner}) {
		const bool rock = std::ranges::find(b->types, raw(Type::Rock)) != b->types.end();
		c.score[s] += rock || b->ability == Ability::SandVeil ? score::kSandSheltered : 0;
	}
	return {};
}

// Flag 7's Sunny Day, Rain Dance and Hail blocks (battle-moves.md, Sunny Day; Rain Dance and Hail): terms for
// the AI and its partner with an ability that works in the weather, which are refused, and Hail's +2 for each
// that knows Blizzard. Without a partner standing it is refused, as Sandstorm's.
Result<void> weatherTerm(Scoring &c, std::size_t s) {
	const Move &m = *c.moves[s];
	const Weather w = weatherSetBy(m.effect);
	if (c.partner == nullptr) {
		return fail(std::format(
			"battle: trainer AI flag 7 with effect {} and no partner standing is not measured", m.effect));
	}
	if (weatherAbility(w, c.partner->ability)) {
		return fail(std::format("battle: trainer AI flag 7 with effect {} beside ability {} is not measured",
		                        m.effect, c.partner->ability));
	}
	for (const Battler *b : {&c.self, c.partner}) {
		const bool blizzard = std::ranges::contains(b->moves, raw(MoveId::Blizzard));
		c.score[s] += w == Weather::Hail && blizzard ? score::kBlizzardKnown : 0;
	}
	return {};
}

// Flag 7's status moves with a block of their own (battle.md: Follow Me; Gravity; Sandstorm; Sunny Day; Rain
// Dance and Hail).
using StatusTerm = Result<void> (*)(Scoring &, std::size_t slot);
constexpr std::array<std::pair<Effect, StatusTerm>, 6> kStatusTerms{{{Effect::FollowMe, followTerm},
                                                                     {Effect::Gravity, gravityTerm},
                                                                     {Effect::Sandstorm, sandTerm},
                                                                     {Effect::SunnyDay, weatherTerm},
                                                                     {Effect::RainDance, weatherTerm},
                                                                     {Effect::Hail, weatherTerm}}};

// Flag 7: the strongest move, then effectiveness as 40 × the chart's factors (battle.md, Flag 7).
Result<void> scoreStrongest(Scoring &c, std::size_t s, const Move &m) {
	const auto partnerHelps = [&] {
		return c.partner != nullptr &&
		       std::ranges::find(c.partner->moves, raw(MoveId::HelpingHand)) != c.partner->moves.end();
	};
	const auto rod = [](const Battler *b) { return b != nullptr && b->ability == Ability::LightningRod; };
	if (m.kind == MoveKind::Status && m.type == Type::Electric && (rod(c.partner) || rod(c.targetPartner))) {
		return fail("battle: trainer AI flag 7 with an Electric status move beside Lightning Rod is not measured");
	}
	if (const auto *t = std::ranges::find_if(kStatusTerms, [&](const auto &row) { return m.effect == row.first; });
	    t != kStatusTerms.end()) {
		return t->second(c, s);
	}
	// A move the AI estimates at 0 goes the status moves' way, to the move list (battle-moves.md, Flail and
	// Reversal; Magnitude).
	if (statLowering(m) || !aiDamaging(m) || unestimated(m)) {
		return partnerTerm(c, s);
	}
	if (partnerHelps()) {
		// Past the move list and the type tests, a move with an estimate gains, the fixed-damage ones aside
		// (battle-moves.md, Helping Hand).
		const bool listed = std::ranges::any_of(kPartnerTerms, [&](const auto &row) {
			return c.self.moves[s] == raw(row.first);
		});
		if (listed || m.type == Type::Electric || m.type == Type::Fire || m.type == Type::Water) {
			return fail("battle: trainer AI flag 7 with a move of its own block beside a partner that knows "
			            "Helping Hand is not measured");
		}
		c.score[s] += c.estimated[s] != 0 && !fixedAmount(m) ? score::kHelpedAttack : 0;
	}
	const std::uint32_t factor = moveScore(m, c.target, c.data);
	const bool chart = !fixedAmount(m);
	if (factor == kQuarterScore && chart) {
		return fail(std::format("battle: trainer AI flag 7 with a move of effectiveness {}/40 is not measured", factor));
	}
	if (chart && factor == kHalfScore) {
		if (c.targetPartner == nullptr) {
			return fail("battle: trainer AI flag 7 with a resisted move outside a double battle is not measured");
		}
		// No draw for a knock-out, or with the target's ally at 0% of its HP.
		const bool allyGone = c.targetPartner->maxHp == 0 || hpPercent(*c.targetPartner) == 0;
		if (c.estimated[s] < c.target.hp && !allyGone) {
			c.chance(s, kResistedOdds, -1);
		}
	}
	// The strongest move's bonus; without it, the super-effective one.
	const bool bonus =
		c.estimated[s] == c.strongest && c.chance(s, m.effect == Effect::PriorityDamage ? kQuickOdds : kHalfOdds, 1);
	if (!bonus && chart && (factor == kDoubleScore || factor == kFourTimesScore)) {
		c.chance(s, factor == kDoubleScore ? kSuperOdds : kFourTimesOdds, 1);
	}
	return partnerTerm(c, s);
}

// Flag 9: every move gains (battle.md, The enemy's choice).
Result<void> scoreFlag9(Scoring &c, std::size_t s, const Move &) {
	c.score[s] += score::kFlag9;
	return {};
}

// Flag 10: the effects of its list (battle.md, Flag 10).
Result<void> scoreSetupList(Scoring &c, std::size_t s, const Move &m) {
	if (std::ranges::any_of(kSetupListed, [&](Effect e) { return m.effect == e; })) {
		c.chance(s, kHalfOdds, kFavour);
	}
	return {};
}

// Flags 4, 6 and 8 score none of the moves the engine plays.
Result<void> scoreNothing(Scoring &, std::size_t, const Move &) {
	return {};
}

// The flags' units, by bit, lowest scored first; a set flag without one is refused (battle.md, The flags).
constexpr std::array<FlagUnit, 11> kFlagUnits{scoreBasic,   scoreAttack,  scoreExpert,  scoreSetup,
                                             scoreNothing, scoreStatus,  scoreNothing, scoreStrongest,
                                             scoreNothing, scoreFlag9,   scoreSetupList};

// A special move's estimate at a Rock target in sand is refused, as is a Fire or Water move's in sun or rain:
// whether the AI's estimate reads the weather is not measured (battle-moves.md, Sandstorm; Sunny Day).
Result<void> weatherEstimated(const Scoring &c, const Move &m) {
	const bool rock = std::ranges::find(c.target.types, raw(Type::Rock)) != c.target.types.end();
	if (c.weather == Weather::Sand && m.kind == MoveKind::Special && rock) {
		return fail("battle: the trainer AI's estimate of a special move at a Rock target in sand is not "
		            "measured");
	}
	const bool sunOrRain = c.weather == Weather::Sun || c.weather == Weather::Rain;
	if (sunOrRain && (m.type == raw(Type::Fire) || m.type == raw(Type::Water))) {
		return fail("battle: the trainer AI's estimate of a Fire or Water move in sun or rain is not "
		            "measured");
	}
	return {};
}

// The damage estimates of the moves, the best of them, and flag 7's strongest, which beats the partner's moves too
// (battle.md, Flag 7 and Quick Attack).
Result<void> estimateAll(Scoring &c, const Battler *partner, std::uint32_t flags) {
	for (std::size_t s = 0; s < c.moves.size(); ++s) {
		if (c.moves[s] != nullptr && aiDamaging(*c.moves[s])) {
			const Move used = sported(charged(*c.moves[s], c.self), c.sports);
			if (auto r = weatherEstimated(c, used); !r) {
				return r;
			}
			auto d = aiEstimate(c.self, c.target, used, c.data, c.selfSpeed, c.targetSpeed, c.targetScreens,
			                    c.targetPartner != nullptr);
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
		if ((*m)->effect == Effect::LevelDamage && id != MoveId::SeismicToss && id != MoveId::NightShade) {
			return fail(std::format("battle: the trainer AI beside move {} of effect 87 is not measured", id));
		}
		if ((*m)->effect == Effect::LevelDamage || ((*m)->power > 0 && (*m)->kind != MoveKind::Status)) {
			const Move used = sported(charged(hidden(**m, *partner), *partner), c.sports);
			if (auto r = weatherEstimated(c, used); !r) {
				return r;
			}
			auto d = aiEstimate(*partner, c.target, used, c.data, c.partnerSpeed, c.targetSpeed, c.targetScreens,
			                    c.targetPartner != nullptr);
			if (!d) {
				return std::unexpected(d.error());
			}
			c.strongest = std::max(c.strongest, *d);
		}
	}
	if (aiFlag::has(flags, aiFlag::Bit::Strongest) && c.best == 0) {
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
                                      const Battler *targetPartner, Lasting lasting) {
	Scoring c{.rng = rng, .self = self, .target = target, .partner = partner, .targetPartner = targetPartner,
	          .fallenPartner = lasting.fallenPartner, .turn = turn,
	          .data = data, .chanting = lasting.chanting, .targetLocked = lasting.targetLocked,
	          .foreseeing = lasting.foreseeing, .settled = lasting.settled, .targetTurnsIn = lasting.targetTurnsIn, .sports = lasting.sports, .screened = lasting.screened, .targetScreens = lasting.targetScreens, .gravity = lasting.gravity, .guarded = lasting.guarded, .targetGuarded = lasting.targetGuarded, .winds = lasting.winds, .weather = lasting.weather, .targetRocks = lasting.targetRocks,
	          .targetSpikes = lasting.targetSpikes, .targetEncored = lasting.targetEncored, .targetDisabled = lasting.targetDisabled, .nothingUsed = lasting.nothingUsed, .stockpile = lasting.stockpile,
	          .usedItem = lasting.usedItem, .usedMoves = lasting.usedMoves,
	          .selfReserves = lasting.selfReserves, .targetReserves = lasting.targetReserves, .selfSpeed = lasting.selfSpeed, .targetSpeed = lasting.targetSpeed,
	          .partnerSpeed = lasting.partnerSpeed};
	for (std::size_t s = 0; s < self.moves.size(); ++s) {
		if (self.moves[s] == 0) {
			c.score[s] = score::kEmpty;
			continue;
		}
		if (self.pp[s] == 0) {  // barred: its script does not run (battle-moves.md, Struggle)
			c.score[s] = score::kEmpty;
			continue;
		}
		auto m = moveOf(data, self.moves[s]);
		if (!m) {
			return std::unexpected(m.error());
		}
		if (lasting.taunted && (*m)->power == 0) {
			c.score[s] = score::kBarred;
			continue;
		}
		c.own[s] = hidden(**m, self);
		if (auto r = measured(self, target, self.moves[s], c.own[s], flags, data, lasting); !r) {
			return std::unexpected(r.error());
		}
		c.moves[s] = &c.own[s];
		c.score[s] = score::kUsable;
	}
	if (auto r = estimateAll(c, partner != nullptr ? partner : lasting.fallenPartner, flags); !r) {
		return std::unexpected(r.error());
	}
	for (unsigned flag = 0; flag < aiFlag::kCount; ++flag) {
		if ((flags >> flag & 1) == 0) {
			continue;
		}
		if (flag >= kFlagUnits.size()) {
			return fail(std::format("battle: trainer AI flag {} is not measured", flag));
		}
		for (std::size_t s = 0; s < c.moves.size(); ++s) {
			if (c.moves[s] != nullptr) {
				if (auto r = kFlagUnits[flag](c, s, *c.moves[s]); !r) {
					return std::unexpected(r.error());
				}
			}
		}
	}
	// A disabled move is scored as any, and left out after (battle-moves.md, Disable).
	for (std::size_t s = 0; s < c.moves.size(); ++s) {
		if (lasting.disabled != 0 && self.moves[s] == lasting.disabled) {
			c.score[s] = score::kBarred;
		}
	}
	return c.score;
}

namespace {

// ORed into the trainer's flags in a double battle (battle-doubles.md, Double battles: the AI).
constexpr std::uint32_t kDoubleFlag = aiFlag::mask(aiFlag::Bit::Strongest);
// The values the AI draws before a target's scores and before each target's (battle-doubles.md, Double
// battles: the AI).
constexpr std::size_t kAiValues = 4;

}  // namespace

namespace {

// One foe's best move for a double battle's enemy battler: the top score, with ties broken by a draw.
struct Aim {
	std::uint8_t slot = 0;
	int score = 0;
};

Result<Aim> bestAgainst(BattleState &state, std::uint8_t battler, std::uint8_t i, const Data &data) {
	const Battler &self = state.battlers[battler];
	const std::uint8_t ally = battler ^ 2u;
	// The second battler of a one-trainer double reads no flags of the trainer's (battle-doubles.md, Double
	// battles: the AI); in a multi battle each AI battler reads its own trainer's (battle-doubles.md, Multi
	// battles).
	const std::array<std::uint32_t, 4> trainerFlags{0, state.aiFlags, state.partnerFlags,
	                                                state.multi ? state.secondFlags : 0};
	const std::uint32_t flags = trainerFlags[battler] | kDoubleFlag;
	auto scored = scoreMoves(state.rng, self, state.battlers[i], flags, state.turns, data,
	                         standing(state, ally) ? &state.battlers[ally] : nullptr, &state.battlers[i ^ 2u],
	                         lastingFor(state, battler, i));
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
		// The game keeps each target's best as an unsigned byte (battle-doubles.md, Double battles: the AI).
		return fail("battle: the trainer AI with a best score below 0 is not measured");
	}
	return Aim{.slot = tied[static_cast<std::size_t>(state.rng.next() % count)], .score = top};
}

// Flag 7's terms at the AI's own partner (battle.md: Helping Hand; Acupressure); any other move takes -30.
using AllyTerm = Result<int> (*)(Lcg &rng, const Battler &partner);

Result<int> helpTerm(Lcg &rng, const Battler &partner) {
	if (hpPercent(partner) <= kHelpHealthy) {
		return fail("battle: the trainer AI's Helping Hand at a partner at half its HP or less is not "
		            "measured");
	}
	return (rng.next() & kChanceMask) >= kHelpOdds ? score::kHelpWell : score::kHelpPoorly;
}

// Acupressure: -30 with a stage of the partner at +6; else by its HP: below 51%, -1; above 90%, one draw;
// between, a first draw that must pass before the second.
Result<int> pressTerm(Lcg &rng, const Battler &partner) {
	if (partner.ability == Ability::Simple) {
		return fail("battle: the trainer AI's Acupressure at a Simple partner is not measured");
	}
	const auto stages = std::span(partner.stages).subspan(Attack);
	if (std::ranges::any_of(stages, [](std::uint8_t st) { return st == kMaxStage; })) {
		return score::kAllyMove;
	}
	const std::uint32_t hp = hpPercent(partner);
	if (hp < kPressLowHp) {
		return score::kPressLow;
	}
	if (hp <= kPressHighHp && (rng.next() & kChanceMask) < kHalfOdds) {
		return 0;
	}
	return (rng.next() & kChanceMask) >= kPressOdds ? score::kPressWell : 0;
}

constexpr std::array<std::pair<MoveId, AllyTerm>, 2> kAllyTerms{
	{{MoveId::HelpingHand, helpTerm}, {MoveId::Acupressure, pressTerm}}};

// The AI's best move at its own partner (battle.md: Double battles: the AI; Helping Hand): each slot at 100
// with flag 7's term, slot by slot, then the tie-break. With no move of its own term there, no draw but the
// tie-break and no best kept. A best below 100 is not kept.
Result<Aim> allyBest(BattleState &state, std::uint8_t battler) {
	const Battler &self = state.battlers[battler];
	const Battler &partner = state.battlers[battler ^ 2u];
	const auto termOf = [](std::uint16_t move) {
		return std::ranges::find_if(kAllyTerms, [&](const auto &row) { return move == raw(row.first); });
	};
	if (std::ranges::none_of(self.moves, [&](std::uint16_t m) { return termOf(m) != kAllyTerms.end(); })) {
		state.rng.next();  // the tie-break
		return Aim{.slot = 0, .score = score::kEmpty};
	}
	const std::array<std::uint32_t, 4> trainerFlags{0, state.aiFlags, state.partnerFlags,
	                                                state.multi ? state.secondFlags : 0};
	if ((trainerFlags[battler] & ~aiFlag::mask(aiFlag::Bit::Basic)) != 0 || state.taunted[battler] != 0 ||
	    state.disabled[battler] != 0) {
		return fail("battle: the trainer AI at its partner is not measured past flags 0 and 7");
	}
	std::array<int, 4> scores{};
	for (std::size_t s = 0; s < scores.size(); ++s) {
		if (self.moves[s] == 0) {
			scores[s] = score::kEmpty;
			continue;
		}
		const auto *term = termOf(self.moves[s]);
		if (term == kAllyTerms.end()) {
			scores[s] = score::kUsable + score::kAllyMove;
			continue;
		}
		auto change = term->second(state.rng, partner);
		if (!change) {
			return std::unexpected(change.error());
		}
		scores[s] = score::kUsable + *change;
	}
	const int top = *std::max_element(scores.begin(), scores.end());
	std::array<std::uint8_t, 4> tied{};
	std::uint8_t count = 0;
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (scores[s] == top && self.moves[s] != 0) {
			tied[count++] = s;
		}
	}
	const auto pick = tied[static_cast<std::size_t>(state.rng.next() % count)];
	return Aim{.slot = pick, .score = top >= score::kUsable ? top : score::kEmpty};
}

}  // namespace

Result<Choice> chooseEnemy(BattleState &state, std::uint8_t battler, const Data &data) {
	const bool partner = state.multi && battler == 2;
	if (state.count != 4 || (battler % 2 == 0 && !partner) || !standing(state, battler)) {
		return fail(std::format("battle: battler {} is not a standing AI battler", battler));
	}
	if (auto r = unblocked(state, battler); !r) {
		return std::unexpected(r.error());
	}
	state.rng.next();  // the foe pick; the choice does not read it
	for (std::size_t i = 0; i < kAiValues; ++i) {
		state.rng.next();
	}
	std::array<int, 4> best{score::kEmpty, score::kEmpty, score::kEmpty, score::kEmpty};
	std::array<std::uint8_t, 4> bestSlot{};
	for (std::uint8_t i = 0; i < 4; ++i) {
		if (i == battler || !standing(state, i)) {
			continue;
		}
		for (std::size_t k = 0; k < kAiValues; ++k) {
			state.rng.next();
		}
		if (i == (battler ^ 2u)) {
			auto aim = allyBest(state, battler);
			if (!aim) {
				return std::unexpected(aim.error());
			}
			bestSlot[i] = aim->slot;
			best[i] = aim->score;
			continue;
		}
		auto aim = bestAgainst(state, battler, i, data);
		if (!aim) {
			return std::unexpected(aim.error());
		}
		bestSlot[i] = aim->slot;
		best[i] = aim->score;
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
	const std::uint16_t chosen = state.battlers[battler].moves[bestSlot[target]];
	const bool self = chosen < data.moves.size() && selfAimed(state.battlers[battler], data.moves[chosen]);
	// A move at the user or its partner, picked at a foe, is aimed at the user (battle-moves.md,
	// Acupressure).
	const bool foeAimed = chosen < data.moves.size() && data.moves[chosen].target == Target::UserOrAlly &&
	                      target % 2 != battler % 2;
	return Choice{.slot = bestSlot[target], .target = self || foeAimed ? battler : target};
}

}  // namespace pt::sim::battle
