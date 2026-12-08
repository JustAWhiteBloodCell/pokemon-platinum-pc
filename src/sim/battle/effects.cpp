#include "sim/battle/effects.h"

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

Result<bool> keptByAbility(const Battler &target, Stage stage) {
	if (target.ability == ability::clearBody || target.ability == ability::whiteSmoke || (target.ability == ability::hyperCutter && stage == Attack)) {
		return fail(std::format("battle: lowering a stage of a battler with ability {} is not measured", target.ability));
	}
	return target.ability == ability::keenEye && stage == Accuracy;
}

bool cannotMove(Lcg &rng, const Battler &b) {
	return (b.status & paralysed) != 0 && rng.next() % fullParalysisOdds == 0;
}

Result<bool> chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace) {
		return fail("battle: a paralysis chance with Serene Grace is not measured");
	}
	// Drawn before the target's HP and status are checked (battle.md, Paralysis).
	if (rng.next() % percent >= move.effectChance || target.status != 0 || target.hp == 0) {
		return false;
	}
	if (target.ability == ability::limber || target.ability == ability::shieldDust) {
		return fail(std::format("battle: paralysis of a battler with ability {} is not measured", target.ability));
	}
	target.status |= paralysed;
	if (target.ability == ability::synchronize && user.status == 0) {  // passed back to the user (battle.md, Paralysis)
		if (user.ability == ability::limber) {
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
	if (rng.next() % thawOdds != 0 && m.effect != effect::burnAndThaw && m.effect != effect::flareBlitz) {
		return true;
	}
	b.status &= ~freezeBit;
	return false;
}

Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace) {
		return fail("battle: a freeze chance with Serene Grace is not measured");
	}
	// Drawn before the target's HP is checked (battle.md, Freeze).
	if (rng.next() % percent >= move.effectChance || target.hp == 0) {
		return false;
	}
	if (target.ability == ability::magmaArmor || target.ability == ability::shieldDust || target.types[0] == type::ice ||
	    target.types[1] == type::ice || target.status != 0) {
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
	const std::uint16_t half = std::max<std::uint16_t>(1, dealt / drainShare);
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
	if (rng.next() % confusionCoin != 0) {
		return false;
	}
	// A typeless physical hit of power 40 on itself, with a random factor and no critical draw (battle.md, Confusion).
	const Move self{.kind = kind::physical, .power = confusionPower, .type = type::typeless};
	const auto random = static_cast<std::uint8_t>(randomTop - rng.next() % randomSpan);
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
	if (target.ability == ability::ownTempo) {
		return fail("battle: confusing a battler with Own Tempo is not measured");
	}
	target.condition |= rng.next() % lengthSpan + confusionShortest;
	return {};
}

Result<bool> chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace || target.ability == ability::shieldDust || target.ability == ability::innerFocus) {
		return fail(std::format("battle: a flinch chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance (battle.md, Flinching).
	return rng.next() % percent < move.effectChance && target.hp > 0;
}

Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace || target.ability == ability::shieldDust) {
		return fail(std::format("battle: a stat-drop chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	constexpr std::array<Stage, 6> stages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy};
	const Stage stage = stages[static_cast<std::size_t>(move.effect - effect::lowerAttackChance)];
	// The draw of a paralysis chance, before the target's HP is checked (battle.md, Stat drops by chance).
	if (rng.next() % percent >= move.effectChance || target.hp == 0) {
		return false;
	}
	auto kept = keptByAbility(target, stage);
	if (!kept) {
		return std::unexpected(kept.error());
	}
	if (*kept || target.stages[stage] == minStage) {
		return false;
	}
	--target.stages[stage];
	return true;
}

Result<bool> chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace) {
		return fail("battle: a burn or poison chance with Serene Grace is not measured");
	}
	const bool burn = move.effect != effect::poisonChance;
	// The draw of a paralysis chance, before the target's HP is checked (battle.md, Burn and poison).
	if (rng.next() % percent >= move.effectChance || target.hp == 0) {
		return false;
	}
	const std::uint8_t keeps = burn ? ability::waterVeil : ability::immunity;
	if (target.ability == keeps || target.ability == ability::leafGuard || target.ability == ability::shieldDust) {
		return fail(std::format("battle: a burn or poison chance on a battler with ability {} is not measured",
		                        target.ability));
	}
	const auto kept = [&](const Battler &b) {
		const auto is = [&](std::uint8_t type) { return b.types[0] == type || b.types[1] == type; };
		return burn ? is(type::fire) : is(type::poison) || is(type::steel);
	};
	if (target.status != 0 || kept(target)) {
		return false;
	}
	const std::uint32_t bit = burn ? burned : poisoned;
	target.status |= bit;
	if (target.ability == ability::synchronize && user.status == 0) {  // passed back to the user, as paralysis (battle.md)
		if (kept(user) || user.ability == keeps || user.ability == ability::leafGuard) {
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
	if (b.ability == ability::magicGuard) {
		return fail("battle: a hold on a battler with Magic Guard is not measured");
	}
	b.condition -= trapTurn;
	if ((b.condition & trapTurns) == 0) {
		return std::uint16_t{0};  // let go, with no loss
	}
	return static_cast<std::uint16_t>(std::max(1, b.maxHp / trapShare));
}

void hold(Lcg &rng, Battler &target) {
	if (target.hp == 0 || (target.condition & trapTurns) != 0) {
		return;
	}
	const std::uint32_t turns = rng.next() % lengthSpan + holdShortest;  // the confusion and sleep length's draw
	target.condition |= turns << trapShift;
}

std::uint16_t residual(const Battler &b) {
	if (b.hp == 0 || (b.status & (poisoned | burned)) == 0) {
		return 0;
	}
	return static_cast<std::uint16_t>(std::max(1, b.maxHp / residualShare));  // battle.md, Burn and poison
}

Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace || target.ability == ability::shieldDust) {
		return fail(std::format("battle: a confusion chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance (battle.md, Confusion).
	if (rng.next() % percent >= move.effectChance || (target.condition & confusionTurns) != 0 || target.hp == 0) {
		return false;
	}
	auto r = confuseTarget(rng, target);
	if (!r) {
		return std::unexpected(r.error());
	}
	return true;
}

Result<bool> inflict(Lcg &rng, Battler &target, const Move &move, const formats::move::TypeTable &types) {
	if (move.effect == effect::putToSleep && (target.ability == ability::insomnia || target.ability == ability::vitalSpirit)) {
		return fail(std::format("battle: sleep on a battler with ability {} is not measured", target.ability));
	}
	if (move.effect == effect::paralyse) {
		if (target.ability == ability::limber || target.ability == ability::synchronize || target.ability == ability::voltAbsorb ||
		    target.ability == ability::motorDrive) {
			return fail(std::format("battle: Thunder Wave on a battler with ability {} is not measured", target.ability));
		}
		if ((effectFlags(move.type, target.types, types) & noneFlag) != 0) {
			return fail("battle: Thunder Wave on a battler its type cannot touch is not measured");
		}
	}
	if (target.status != 0) {
		return false;
	}
	if (move.effect == effect::putToSleep) {
		target.status = rng.next() % lengthSpan + sleepShortest;  // as confusion's length
	} else {
		target.status = paralysed;
	}
	return true;
}


bool standing(const BattleState &state, std::uint8_t battler) {
	return battler < state.count && state.battlers[battler].hp > 0;
}

std::uint8_t passDraws(const BattleState &state) {
	std::uint8_t n = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (standing(state, b) && standing(state, static_cast<std::uint8_t>(b ^ 1))) {
			++n;
		}
	}
	return n;
}

void pass(BattleState &state) {
	for (std::uint8_t i = passDraws(state); i > 0; --i) {
		state.rng.next();
	}
}

void let(BattleState &state, std::uint8_t battler) {
	for (std::size_t held = 0; held < state.trapper.size(); ++held) {
		if (state.trapper[held] == battler) {
			state.battlers[held].condition &= ~trapTurns;
			state.trapper[held] = noBattler;
		}
	}
}

void unlock(BattleState &state, std::uint8_t battler) {
	for (std::size_t b = 0; b < state.locked.size(); ++b) {
		if (b == battler || state.lockedBy[b] == battler) {
			state.locked[b] = 0;
			state.lockedBy[b] = noBattler;
		}
	}
}

namespace {

// What a handler reads and writes: one battler's move, after the before-move hooks and its PP.
struct Context {
	BattleState &state;
	std::uint8_t who;
	Choice choice;
	const Move &move;
	const Data &data;
	const std::array<std::uint8_t, 4> &speedOrder;
	Turn &turn;
	bool biding;  // a later turn of Bide
};

using Handler = Result<void> (*)(Context &);

// The foes of `b` in battler order.
std::array<std::uint8_t, 2> foesOf(std::uint8_t b) {
	return b % 2 == 0 ? std::array<std::uint8_t, 2>{1, 3} : std::array<std::uint8_t, 2>{0, 2};
}

// The chosen foe, or when it is down a retarget: the draw's low bit picks a foe, the other when that one is down
// (battle.md, Double battles).
std::uint8_t aimAt(BattleState &s, std::uint8_t who, std::uint8_t chosen) {
	if (standing(s, chosen)) {
		return chosen;
	}
	const auto foes = foesOf(who);
	const std::uint8_t target = foes[s.rng.next() & 1];
	return standing(s, target) ? target : (foes[0] == target ? foes[1] : foes[0]);
}

// The accuracy hook: the draw at `target`; under `who`'s Lock-On a miss still hits (battle.md, Lock-On).
Result<bool> aimHits(BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	auto hit = hits(s.battlers[who], s.battlers[target], m, static_cast<std::uint16_t>(s.rng.next()));
	if (hit && s.locked[target] != 0 && s.lockedBy[target] == who) {
		return true;
	}
	return hit;
}

// The damage hook's critical hit: the draw at stage 0, which Lucky Chant on the target's side ignores (battle.md,
// Critical hits; Lucky Chant).
bool criticalHit(BattleState &s, std::uint8_t target) {
	return s.rng.next() % criticalOdds == 0 && s.chant[target % 2] == 0;
}

std::uint8_t randomFactor(BattleState &s) {
	return static_cast<std::uint8_t>(randomTop - s.rng.next() % randomSpan);
}

// A foe's experience, shared between the player's standing battlers (battle.md, Double battles: experience).
Result<void> giveExperience(BattleState &s, const Battler &foe, const Data &data, Turn &turn) {
	const auto share = static_cast<std::uint8_t>(standing(s, 0) + standing(s, 2));
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		Battler &winner = s.battlers[b];
		if (!standing(s, b)) {
			continue;
		}
		auto gained = gain(winner, foe, Kind::Trainer, data, winner.trainerId != s.playerId, share);
		if (!gained) {
			return std::unexpected(gained.error());
		}
		turn.gains.push_back({.battler = b, .gain = std::move(*gained)});
	}
	return {};
}

// Damage dealt to `target`, with the hooks after it: Bide's store (battle.md, Bide).
void strike(Context &c, std::uint8_t target, std::uint16_t dealt) {
	BattleState &s = c.state;
	Battler &foe = s.battlers[target];
	foe.hp = static_cast<std::uint16_t>(foe.hp - dealt);
	if ((foe.condition & bideTurns) != 0) {
		s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + dealt);
		s.struckBy[target] = c.who;
	}
}

// In a double battle a battler that faints is reset at once, its holds end and the experience is given (battle.md,
// Double battles: the end). A single battle ends instead.
Result<void> fainted(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &foe = s.battlers[target];
	if (foe.hp != 0 || s.count != 4) {
		return {};
	}
	foe.stages.fill(neutralStage);
	foe.condition = 0;
	let(s, target);
	s.trapper[target] = noBattler;
	return target % 2 == 1 ? giveExperience(s, foe, c.data, c.turn) : Result<void>{};
}

Action actionOf(const Context &c, std::uint8_t target) {
	return Action{.battler = c.who, .slot = c.choice.slot, .target = target,
	              .move = c.state.battlers[c.who].moves[c.choice.slot]};
}

std::unexpected<Error> untouchable(const Context &c, std::uint8_t target) {
	return fail(std::format("battle: move {} on battler {}, which its type cannot touch, is not measured",
	                        c.state.battlers[c.who].moves[c.choice.slot], target));
}

bool hasChance(effect::Id e) {
	return e != effect::plainDamage && e != effect::priorityDamage && e != effect::neverMiss && e != effect::drain &&
	       e != effect::recoil;
}

// The chance after a damaging hit, by the move's effect (battle.md: Paralysis, Confusion, Burn and poison, Stat drops
// by chance, Wrap and Bind, Freeze, Flinching), then the after-hit hook of a Fire hit on a frozen target.
Result<void> secondary(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	const auto e = static_cast<effect::Id>(m.effect);
	const auto take = [](Result<bool> r, bool &into) -> Result<void> {
		if (!r) {
			return std::unexpected(r.error());
		}
		into = *r;
		return {};
	};
	Result<void> r{};
	if (e == effect::paralysisChance) {
		r = take(chanceToParalyse(s.rng, self, foe, m), a.paralysedTarget);
	} else if (e == effect::confusionChance) {
		r = take(chanceToConfuse(s.rng, self, foe, m), a.confusedTarget);
	} else if (e == effect::poisonChance || e == effect::burnChance || e == effect::burnAndThaw) {
		Lcg peek = s.rng;
		if ((foe.status & freezeBit) != 0 && peek.next() % percent < m.effectChance) {
			return fail("battle: a burn chance passed on a frozen target is not measured: which comes first, the burn "
			            "or the thaw");
		}
		r = take(chanceToBurnOrPoison(s.rng, self, foe, m), a.statusTarget);
	} else if (e >= effect::lowerAttackChance && e <= effect::lowerAccuracyChance) {
		r = take(chanceToLower(s.rng, self, foe, m), a.lowered);
	} else if (e == effect::trap) {
		if ((foe.condition & trapTurns) == 0) {
			hold(s.rng, foe);
			if ((foe.condition & trapTurns) != 0) {
				s.trapper[target] = c.who;
			}
		}
	} else if (e == effect::iceFang) {
		r = take(chanceToFreeze(s.rng, self, foe, m), a.statusTarget);
	}
	if (!r) {
		return r;
	}
	if (e == effect::flinchChance || e == effect::stomp || e == effect::twister || e == effect::iceFang) {
		bool flinched = false;
		if (auto f = take(chanceToFlinch(s.rng, self, foe, m), flinched); !f) {
			return f;
		}
		c.turn.flinched[target] = c.turn.flinched[target] || flinched;
	}
	if (m.type == type::fire && a.damage > 0 && foe.hp > 0 && (foe.status & freezeBit) != 0) {
		if (self.ability == ability::normalize) {
			return fail("battle: a Fire move with Normalize on a frozen target is not measured");
		}
		foe.status &= ~freezeBit;  // battle.md, Freeze
	}
	return {};
}

// One target of a damaging move: the critical, random factor and accuracy draws, the damage, drain or recoil, the
// chance, and a pass after a hit (battle.md, A move's draws; Double battles: passes). A single battle plays a hit on
// a target its type cannot touch, with no pass after.
Result<void> hitOne(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	Action a = actionOf(c, target);
	if (s.criticals) {
		a.critical = criticalHit(s, target);
	}
	const std::uint8_t random = randomFactor(s);
	if (m.effect == effect::neverMiss) {
		a.hit = true;  // no accuracy draw (battle.md, Swift)
	} else {
		auto hit = aimHits(s, c.who, target, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
	}
	if (a.hit && untouched(m, foe, c.data.types)) {
		if (s.count == 4 || hasChance(static_cast<effect::Id>(m.effect))) {
			return untouchable(c, target);
		}
		c.turn.actions.push_back(a);
		return {};
	}
	if (a.hit) {
		// The 3/4 while the target's partner stands, counted at this hit (battle.md, Double battles: spread moves).
		const bool spread = m.target == target::bothFoes && standing(s, static_cast<std::uint8_t>(target ^ 2));
		auto d = damage(self, foe, m, c.data.types, a.critical, random, spread);
		if (!d) {
			return std::unexpected(d.error());
		}
		a.damage = std::min(*d, foe.hp);
		strike(c, target, a.damage);
		if (m.effect == effect::drain && a.damage > 0) {
			if (foe.ability == ability::liquidOoze) {
				return fail("battle: a drain move on a battler with Liquid Ooze is not measured");
			}
			a.drained = drained(self, a.damage);
			self.hp = static_cast<std::uint16_t>(self.hp + a.drained);
		}
		if (m.effect == effect::recoil && a.damage > 0) {
			a.recoiled = std::max<std::uint16_t>(1, a.damage / recoilShare);  // battle.md, Recoil
			if (self.ability == ability::rockHead || self.ability == ability::magicGuard || a.recoiled >= self.hp) {
				return fail("battle: recoil with Rock Head or Magic Guard, or that knocks the user out, is not measured");
			}
			self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
		}
		if (auto r = secondary(c, target, a); !r) {
			return r;
		}
		if (auto r = fainted(c, target); !r) {
			return r;
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	return {};
}

// A damaging move at its chosen foe, or at each standing foe in speed order (battle.md, Double battles: spread
// moves), then the pass at the move's end.
Result<void> playDamage(Context &c) {
	if (c.move.target == target::chosen) {
		if (auto r = hitOne(c, aimAt(c.state, c.who, c.choice.target)); !r) {
			return r;
		}
	} else {
		const auto e = c.move.effect;
		const bool chance = e == effect::paralysisChance || e == effect::poisonChance || e == effect::burnChance ||
		                    e == effect::burnAndThaw;
		for (std::uint8_t target : c.speedOrder) {
			if (chance && target % 2 != c.who % 2 && standing(c.state, target) &&
			    c.state.battlers[target].ability == ability::synchronize) {
				return fail("battle: Synchronize on a target of a move that reaches more than one is not measured");
			}
		}
		for (std::uint8_t target : c.speedOrder) {
			if (standing(c.state, target) && target % 2 != c.who % 2) {
				if (auto r = hitOne(c, target); !r) {
					return r;
				}
			}
		}
	}
	pass(c.state);
	return {};
}

// A multi-hit move (battle.md, Multi-hit moves): the count from one or two draws, then for each strike a critical
// and random factor, the accuracy draw at the first, and a pass after each strike while the target stands.
Result<void> playMultiHit(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	if (untouched(c.move, foe, c.data.types)) {
		return untouchable(c, target);
	}
	const std::uint32_t first = s.rng.next() % multiHitSpan;
	const std::uint32_t count = first < multiHitFewest ? first + multiHitFewest
	                                                   : s.rng.next() % multiHitSpan + multiHitFewest;
	for (std::uint32_t i = 0; i < count && foe.hp > 0; ++i) {
		const bool critical = s.criticals && criticalHit(s, target);
		const std::uint8_t random = randomFactor(s);
		if (i == 0) {
			auto hit = aimHits(s, c.who, target, c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			if (!a.hit) {
				break;
			}
		}
		auto d = damage(self, foe, c.move, c.data.types, critical, random);
		if (!d) {
			return std::unexpected(d.error());
		}
		const std::uint16_t dealt = std::min(*d, foe.hp);
		if (dealt == foe.hp && s.count == 4) {
			return fail(std::format("battle: a faint from a multi-hit move in a double battle is not measured "
			                        "(battler {})", target));
		}
		strike(c, target, dealt);
		a.damage = static_cast<std::uint16_t>(a.damage + dealt);
		a.critical = a.critical || critical;
		a.strikes += 1;
		if (foe.hp > 0) {
			pass(s);
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// The user's level as damage, or SonicBoom's 20 (battle.md, Fixed damage): one accuracy draw, a pass after a hit.
Result<void> playFixed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(s, c.who, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (untouched(c.move, foe, c.data.types)) {
		return untouchable(c, target);
	}
	if (a.hit) {
		const std::uint16_t fixed = c.move.effect == effect::sonicBoom ? sonicBoomDamage : s.battlers[c.who].level;
		a.damage = std::min(fixed, foe.hp);
		if (a.damage == foe.hp && s.count == 4) {
			return fail(std::format("battle: a faint from fixed damage in a double battle is not measured (battler {})",
			                        target));
		}
		strike(c, target, a.damage);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Sleep, Thunder Wave and confusion (battle.md, Sleep; Paralysis; Confusion): one accuracy draw, the status if it
// takes, a pass when it took.
Result<void> playStatus(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(s, c.who, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (a.hit) {
		if (c.move.effect == effect::confuse) {
			if ((foe.condition & confusionTurns) == 0) {
				if (auto r = confuseTarget(s.rng, foe); !r) {
					return std::unexpected(r.error());
				}
				a.inflicted = a.confusedTarget = true;
			}
		} else {
			auto landed = inflict(s.rng, foe, c.move, c.data.types);
			if (!landed) {
				return std::unexpected(landed.error());
			}
			a.inflicted = a.statusTarget = *landed;
		}
		if (a.inflicted) {
			pass(s);
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// A stat-stage move on the user, the chosen foe, or each standing foe in speed order (battle.md, Stat-stage moves;
// Double battles: stat-stage moves): an accuracy draw for each foe, a pass after each that lands, a pass after the
// move.
Result<void> playStat(Context &c) {
	BattleState &s = c.state;
	const StatChange change = *statChange(c.move);
	Battler &self = s.battlers[c.who];
	if (c.move.effect == effect::defenseCurl) {
		self.condition |= curled;  // battle.md, Battlers
	}
	std::array<std::uint8_t, 4> targets{};
	std::size_t count = 0;
	if (change.self) {
		targets[count++] = c.who;
	} else if (c.move.target == target::chosen) {
		targets[count++] = aimAt(s, c.who, c.choice.target);
	} else {
		for (std::uint8_t target : c.speedOrder) {
			if (target % 2 != c.who % 2 && standing(s, target)) {
				targets[count++] = target;
			}
		}
	}
	for (std::size_t i = 0; i < count; ++i) {
		Battler &whose = s.battlers[targets[i]];
		Action a = actionOf(c, targets[i]);
		a.hit = true;
		bool kept = false;  // by the target's ability: the move still lands, with the same draws after
		if (!change.self) {
			auto hit = aimHits(s, c.who, targets[i], c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			if (a.hit) {
				auto blocked = keptByAbility(whose, change.stage);
				if (!blocked) {
					return std::unexpected(blocked.error());
				}
				kept = *blocked;
			}
		}
		// Both stages at the limit: the move fails, with a miss's draws (battle.md, Calm Mind).
		const bool failed =
			change.also != Hp && whose.stages[change.stage] == maxStage && whose.stages[change.also] == maxStage;
		if (a.hit && !failed) {
			// Each stage on its own: one at the limit does not stop the other (battle.md, Stat stages).
			for (const Stage st : {change.stage, change.also}) {
				if (!kept && st != Hp) {
					std::uint8_t &stage = whose.stages[st];
					stage = static_cast<std::uint8_t>(std::clamp<int>(stage + change.amount, minStage, maxStage));
				}
			}
			pass(s);
		}
		c.turn.actions.push_back(a);
	}
	pass(s);
	return {};
}

// Bide (battle.md, Bide): the lock, a turn of storing, then twice the damage taken at the last battler that dealt it,
// or a foe drawn when that one is down. No draw of its own; a pass on each turn as for a move that lands, and at the
// end.
Result<void> playBide(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = true;
	if (!c.biding) {
		self.condition |= bideLock | bideStart;
		s.stored[c.who] = 0;
		s.struckBy[c.who] = noBattler;
	} else if (((self.condition -= bideTurn) & bideTurns) == 0) {
		self.condition &= ~bideLock;
		if (s.stored[c.who] == 0 || s.struckBy[c.who] == noBattler) {
			a.hit = false;
		} else {
			const std::uint8_t target = aimAt(s, c.who, s.struckBy[c.who]);
			Battler &foe = s.battlers[target];
			if (foe.types[0] == type::ghost || foe.types[1] == type::ghost || !standing(s, target)) {
				return fail("battle: Bide's release at a Ghost type or with both foes down is not measured");
			}
			a.target = target;
			a.damage = static_cast<std::uint16_t>(std::min<std::uint32_t>(2u * s.stored[c.who], foe.hp));
			if (a.damage == foe.hp && s.count == 4) {
				return fail("battle: a faint from Bide in a double battle is not measured");
			}
			strike(c, target, a.damage);
		}
	}
	if (a.hit) {
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Lock-On: no draw (its accuracy is 0), the lock on the target, a pass and one at the end (battle.md, Lock-On).
Result<void> playLock(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = true;
	c.state.locked[target] = lockTurns;
	c.state.lockedBy[target] = c.who;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Lucky Chant: no draw, a pass if it takes and one at the end; it fails while the side has it (battle.md, Lucky
// Chant).
Result<void> playChant(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = c.state.chant[c.who % 2] == 0;
	if (a.hit) {
		c.state.chant[c.who % 2] = chantTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Teleport fails in a trainer's battle: no draw, the pass at the end (battle.md, Teleport).
Result<void> playTeleport(Context &c) {
	if (c.state.kind != Kind::Trainer) {
		return fail("battle: Teleport outside a trainer battle is not measured");
	}
	Action a = actionOf(c, c.who);
	a.hit = true;
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// An effect family: its handler, and the target fields it plays.
struct Family {
	Handler handler;
	bool chosen = false, bothFoes = false, user = false, userSide = false;
};

const Family damageFamily{.handler = playDamage, .chosen = true, .bothFoes = true};
const Family multiHitFamily{.handler = playMultiHit, .chosen = true};
const Family fixedFamily{.handler = playFixed, .chosen = true};
const Family statusFamily{.handler = playStatus, .chosen = true};
const Family statFamily{.handler = playStat, .chosen = true, .bothFoes = true, .user = true};
const Family bideFamily{.handler = playBide, .user = true};
const Family lockFamily{.handler = playLock, .chosen = true};
const Family chantFamily{.handler = playChant, .userSide = true};
const Family teleportFamily{.handler = playTeleport, .user = true};

// The handlers by effect (docs/design/battle-engine.md, Move effects).
const std::array<std::pair<effect::Id, const Family *>, 50> families{{
	{effect::plainDamage, &damageFamily},
	{effect::priorityDamage, &damageFamily},
	{effect::neverMiss, &damageFamily},
	{effect::drain, &damageFamily},
	{effect::recoil, &damageFamily},
	{effect::paralysisChance, &damageFamily},
	{effect::confusionChance, &damageFamily},
	{effect::poisonChance, &damageFamily},
	{effect::burnChance, &damageFamily},
	{effect::burnAndThaw, &damageFamily},
	{effect::flinchChance, &damageFamily},
	{effect::stomp, &damageFamily},
	{effect::twister, &damageFamily},
	{effect::iceFang, &damageFamily},
	{effect::trap, &damageFamily},
	{effect::lowerAttackChance, &damageFamily},
	{effect::lowerDefenceChance, &damageFamily},
	{effect::lowerSpeedChance, &damageFamily},
	{effect::lowerSpAttackChance, &damageFamily},
	{effect::lowerSpDefenceChance, &damageFamily},
	{effect::lowerAccuracyChance, &damageFamily},
	{effect::multiHit, &multiHitFamily},
	{effect::levelDamage, &fixedFamily},
	{effect::sonicBoom, &fixedFamily},
	{effect::putToSleep, &statusFamily},
	{effect::paralyse, &statusFamily},
	{effect::confuse, &statusFamily},
	{effect::raiseAttack, &statFamily},
	{effect::raiseDefence, &statFamily},
	{effect::raiseSpAttack, &statFamily},
	{effect::raiseEvasion, &statFamily},
	{effect::lowerAttack, &statFamily},
	{effect::lowerDefence, &statFamily},
	{effect::lowerSpeed, &statFamily},
	{effect::lowerAccuracy, &statFamily},
	{effect::lowerEvasion, &statFamily},
	{effect::sharplyRaiseAttack, &statFamily},
	{effect::sharplyRaiseDefence, &statFamily},
	{effect::sharplyRaiseSpeed, &statFamily},
	{effect::sharplyRaiseSpAttack, &statFamily},
	{effect::sharplyRaiseSpDefence, &statFamily},
	{effect::harshlyLowerAttack, &statFamily},
	{effect::harshlyLowerDefence, &statFamily},
	{effect::harshlyLowerSpeed, &statFamily},
	{effect::harshlyLowerSpDefence, &statFamily},
	{effect::defenseCurl, &statFamily},
	{effect::calmMind, &statFamily},
	{effect::bide, &bideFamily},
	{effect::lockOn, &lockFamily},
	{effect::luckyChant, &chantFamily},
}};

const Family *familyOf(const Move &m) {
	if (m.effect == effect::teleport) {
		return &teleportFamily;
	}
	for (const auto &[e, f] : families) {
		if (e == m.effect) {
			return f;
		}
	}
	return nullptr;
}

// Whether the family plays the move at its target field: a damaging one needs power and a kind that deals damage,
// a multi-hit one a kind that deals damage, a stat move on the user aims at the user and one on a foe at foes.
bool fits(const Family &f, const Move &m) {
	const bool aimed = m.target == target::chosen     ? f.chosen
	                   : m.target == target::bothFoes ? f.bothFoes
	                   : m.target == target::user     ? f.user
	                   : m.target == target::userSide && f.userSide;
	if (!aimed) {
		return false;
	}
	if (&f == &damageFamily) {
		return damaging(m);
	}
	if (&f == &multiHitFamily) {
		return m.kind != kind::status;
	}
	if (&f == &statFamily) {
		return statChange(m)->self == (m.target == target::user);
	}
	return true;
}

// The before-move hooks, in the game's order (battle.md, Freeze; Flinching; Sleep; Confusion; Paralysis): false when
// the battler does not move. A battler that does not move uses no PP.
Result<bool> beforeMove(BattleState &s, std::uint8_t who, const Move &m, const Data &data, Turn &turn) {
	Battler &self = s.battlers[who];
	const bool confused = (self.condition & confusionTurns) != 0, biding = (self.condition & bideTurns) != 0;
	if (confused && self.status != 0) {
		return fail(std::format("battle: battler {} both confused and with a status is not measured", who));
	}
	if (biding && (confused || (self.status & (sleepTurns | freezeBit)) != 0)) {
		return fail(std::format("battle: Bide's turns of battler {} confused, asleep or frozen are not measured", who));
	}
	if (staysFrozen(s.rng, self, m)) {  // before a flinch (battle.md, Freeze)
		turn.frozen[who] = true;
		return false;
	}
	if (turn.flinched[who]) {
		if (self.status != 0 || confused) {
			return fail(std::format("battle: a flinch of battler {} with a status or confusion is not measured", who));
		}
		self.condition &= ~(bideLock | bideTurns);  // a flinch ends Bide (battle.md, Bide)
		return false;
	}
	if (sleeps(self)) {
		turn.slept[who] = true;
		return false;
	}
	auto hurt = hurtsItself(s.rng, self, data.types);
	if (!hurt) {
		return std::unexpected(hurt.error());
	}
	turn.hurtItself[who] = *hurt;
	if (*hurt || cannotMove(s.rng, self)) {
		turn.fullyParalysed[who] = !*hurt;
		self.condition &= ~(bideLock | bideTurns);  // full paralysis ends Bide (battle.md, Bide)
		return false;
	}
	return true;
}

}  // namespace

Result<void> played(std::uint16_t id, const Data &data) {
	auto found = moveOf(data, id);
	if (!found) {
		return std::unexpected(found.error());
	}
	const Move &m = **found;
	const Family *f = familyOf(m);
	if (f == nullptr) {
		return fail(std::format("battle: move {} has effect {}, which no handler plays", id, m.effect));
	}
	if (!fits(*f, m)) {
		return fail(std::format("battle: move {} (effect {}, target field {:#x}) is not played", id, m.effect, m.target));
	}
	return {};
}

Result<void> act(BattleState &state, std::uint8_t who, Choice choice, const Data &data,
                 const std::array<std::uint8_t, 4> &speedOrder, Turn &turn) {
	Battler &self = state.battlers[who];
	const std::uint16_t id = self.moves[choice.slot];
	if (auto p = played(id, data); !p) {
		return p;
	}
	const Move &m = data.moves[id];
	auto moves = beforeMove(state, who, m, data, turn);
	if (!moves) {
		return std::unexpected(moves.error());
	}
	if (!*moves) {
		pass(state);  // the move's end still passes
		return {};
	}
	// The PP comes off the first slot holding the move (battle.md, Double battles).
	const auto spent = static_cast<std::size_t>(std::find(self.moves.begin(), self.moves.end(), id) - self.moves.begin());
	const bool biding = m.effect == effect::bide && (self.condition & bideTurns) != 0;  // no PP on its later turns
	if (!biding) {
		if (self.pp[spent] == 0) {
			return fail(std::format("battle: move {} chosen from slot {} while slot {} holds it without PP is not "
			                        "measured", id, choice.slot, spent));
		}
		self.pp[spent] -= 1;
	}
	Context c{.state = state, .who = who, .choice = choice, .move = m, .data = data, .speedOrder = speedOrder,
	          .turn = turn, .biding = biding};
	return familyOf(m)->handler(c);
}

}  // namespace pt::sim::battle
