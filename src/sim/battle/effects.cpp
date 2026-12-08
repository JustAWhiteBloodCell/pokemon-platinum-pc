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
	return (b.status & paralysed) != 0 && rng.next() % 4 == 0;
}

Result<bool> chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace) {
		return fail("battle: a paralysis chance with Serene Grace is not measured");
	}
	// Drawn before the target's HP and status are checked (battle.md, Paralysis).
	if (rng.next() % 100 >= move.effectChance || target.status != 0 || target.hp == 0) {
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
	if (rng.next() % 5 != 0 && m.effect != effect::burnAndThaw && m.effect != effect::flareBlitz) {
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
	if (rng.next() % 100 >= move.effectChance || target.hp == 0) {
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
	if (rng.next() % 2 != 0) {
		return false;
	}
	// A typeless physical hit of power 40 on itself, with a random factor and no critical draw (battle.md, Confusion).
	const Move self{.kind = kind::physical, .power = confusionPower, .type = type::typeless};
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
	if (target.ability == ability::ownTempo) {
		return fail("battle: confusing a battler with Own Tempo is not measured");
	}
	target.condition |= rng.next() % 4 + 2u;
	return {};
}

Result<bool> chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace || target.ability == ability::shieldDust || target.ability == ability::innerFocus) {
		return fail(std::format("battle: a flinch chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance (battle.md, Flinching).
	return rng.next() % 100 < move.effectChance && target.hp > 0;
}

Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace || target.ability == ability::shieldDust) {
		return fail(std::format("battle: a stat-drop chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	constexpr std::array<Stage, 6> stages{Attack, Defence, Speed, SpAttack, SpDefence, Accuracy};
	const Stage stage = stages[static_cast<std::size_t>(move.effect - effect::lowerAttackChance)];
	// The draw of a paralysis chance, before the target's HP is checked (battle.md, Stat drops by chance).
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
	if (user.ability == ability::sereneGrace) {
		return fail("battle: a burn or poison chance with Serene Grace is not measured");
	}
	const bool burn = move.effect != effect::poisonChance;
	// The draw of a paralysis chance, before the target's HP is checked (battle.md, Burn and poison).
	if (rng.next() % 100 >= move.effectChance || target.hp == 0) {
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
		return fail("battle: a effect::trap on a battler with Magic Guard is not measured");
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
	const std::uint32_t turns = rng.next() % 4 + 3;  // the confusion and sleep length's draw
	target.condition |= turns << 13;
}

std::uint16_t residual(const Battler &b) {
	if (b.hp == 0 || (b.status & (poisoned | burned)) == 0) {
		return 0;
	}
	return static_cast<std::uint16_t>(std::max(1, b.maxHp / 8));  // battle.md, Burn and poison
}

Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const Move &move) {
	if (user.ability == ability::sereneGrace || target.ability == ability::shieldDust) {
		return fail(std::format("battle: a confusion chance with ability {} or {} is not measured", user.ability,
		                        target.ability));
	}
	// The draw of a paralysis chance (battle.md, Confusion).
	if (rng.next() % 100 >= move.effectChance || (target.condition & confusionTurns) != 0 || target.hp == 0) {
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
		target.status = rng.next() % 4 + 2u;  // as confusion's length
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

}  // namespace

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
	const bool biding = m.effect == effect::bide && (self.condition & bideTurns) != 0;  // no PP on its later turns
	if (self.pp[spent] == 0 && !biding) {
		return fail(std::format("battle: move {} chosen from slot {} while slot {} holds it without PP is not measured",
		                        a.move, slot, spent));
	}
	if (!biding) {
		self.pp[spent] -= 1;
	}
	const std::uint16_t hpBefore = target.hp;
	if (m.effect == effect::multiHit) {
		if ((effectFlags(m.type, target.types, data.types) & noneFlag) != 0) {
			return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
		}
		// The count: 2 or 3 from one draw, else 2-5 from a second (battle.md, Multi-hit moves).
		const std::uint16_t first = state.rng.next() % 4;
		const int count = first < 2 ? first + 2 : state.rng.next() % 4 + 2;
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
		if (m.effect == effect::neverMiss) {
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
			if (m.effect == effect::drain && a.damage > 0) {
				if (target.ability == ability::liquidOoze) {
					return fail("battle: a effect::drain move on a battler with Liquid Ooze is not measured");
				}
				a.drained = drained(self, a.damage);
				self.hp += a.drained;
			}
			if (m.effect == effect::recoil && a.damage > 0) {
				a.recoiled = std::max<std::uint16_t>(1, a.damage / 4);  // battle.md, Recoil
				if (self.ability == ability::rockHead || self.ability == ability::magicGuard || a.recoiled >= self.hp) {
					return fail("battle: effect::recoil with Rock Head or Magic Guard, or that knocks the user out, is not measured");
				}
				self.hp -= a.recoiled;
			}
		}
		const bool immune = (effectFlags(m.type, target.types, data.types) & noneFlag) != 0;
		if (m.effect == effect::paralysisChance && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto paralysedNow = chanceToParalyse(state.rng, self, target, m);
			if (!paralysedNow) {
				return std::unexpected(paralysedNow.error());
			}
			a.paralysedTarget = *paralysedNow;
		}
		if (m.effect == effect::confusionChance && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto confusedNow = chanceToConfuse(state.rng, self, target, m);
			if (!confusedNow) {
				return std::unexpected(confusedNow.error());
			}
			a.confusedTarget = *confusedNow;
		}
		if ((m.effect == effect::poisonChance || m.effect == effect::burnChance || m.effect == effect::burnAndThaw) && a.hit) {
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
		if (m.effect >= effect::lowerAttackChance && m.effect <= effect::lowerAccuracyChance && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto loweredNow = chanceToLower(state.rng, self, target, m);
			if (!loweredNow) {
				return std::unexpected(loweredNow.error());
			}
			a.lowered = *loweredNow;
		}
		if (m.effect == effect::trap && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			hold(state.rng, target);
		}
		if (m.effect == effect::iceFang && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto frozenNow = chanceToFreeze(state.rng, self, target, m);
			if (!frozenNow) {
				return std::unexpected(frozenNow.error());
			}
			a.statusTarget = *frozenNow;
		}
		if ((m.effect == effect::flinchChance || m.effect == effect::stomp || m.effect == effect::twister || m.effect == effect::iceFang) && a.hit) {
			if (immune) {
				return fail(std::format("battle: move {} on a target its type cannot touch is not measured", a.move));
			}
			auto flinchedNow = chanceToFlinch(state.rng, self, target, m);
			if (!flinchedNow) {
				return std::unexpected(flinchedNow.error());
			}
			turn.flinched[1 - who] = turn.flinched[1 - who] || *flinchedNow;
		}
		if (m.type == type::fire && a.damage > 0 && target.hp > 0 && (target.status & freezeBit) != 0) {
			if (self.ability == ability::normalize) {
				return fail("battle: a Fire move with Normalize on a frozen target is not measured");
			}
			target.status &= ~freezeBit;  // a Fire hit thaws the target (battle.md, Freeze)
		}
	} else if (m.effect == effect::levelDamage || m.effect == effect::sonicBoom) {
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
			a.damage = std::min<std::uint16_t>(m.effect == effect::sonicBoom ? 20 : self.level, target.hp);
			target.hp -= a.damage;
		}
	} else if (m.effect == effect::putToSleep || m.effect == effect::paralyse) {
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
	} else if (m.effect == effect::confuse) {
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
		if (m.effect == effect::defenseCurl) {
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
	} else if (m.effect == effect::teleport) {
		if (state.kind != Kind::Trainer) {
			return fail("battle: Teleport outside a trainer battle is not measured");
		}
		failed = true;  // no draw; it fails in a trainer battle (battle.md, Teleport)
		a.hit = true;
	} else if (m.effect == effect::lockOn) {
		// No draw: its accuracy is 0 (battle.md, Lock-On).
		a.hit = true;
		state.locked[1 - who] = 2;
	} else if (m.effect == effect::luckyChant) {
		// No draw; it fails while the side has it (battle.md, Lucky Chant).
		a.hit = true;
		failed = state.chant[who] != 0;
		if (!failed) {
			state.chant[who] = 5;
		}
	} else if (m.effect == effect::bide) {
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
				if (target.types[0] == type::ghost || target.types[1] == type::ghost) {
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
	// After a move, two pairs when it hit, one when it missed or had no effect, one draw when it
	// fainted the target (battle.md, Fainting); what they decide is not known.
	const bool none = damaging(m) && (effectFlags(m.type, target.types, data.types) & noneFlag) != 0;
	const int after = target.hp == 0 ? 1 : m.effect == effect::multiHit || !a.hit || none || failed ? 2 : 4;
	for (int i = 0; i < after; ++i) {
		state.rng.next();
	}
	turn.actions.push_back(a);
	if (target.hp == 0) {
		state.over = true;
	}
	return {};
}

}  // namespace pt::sim::battle
