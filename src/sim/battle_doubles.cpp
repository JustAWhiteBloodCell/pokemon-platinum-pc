#include "sim/battle_doubles.h"

#include <algorithm>
#include <format>
#include <string>

namespace pt::sim::battle::doubles {
namespace {

using formats::move::Move;

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// ORed into the trainer's flags in a double battle (battle.md, Double battles: the AI).
constexpr std::uint32_t doubleFlag = aiFlag::mask(aiFlag::strongest);

bool standing(const DoubleState &s, std::uint8_t b) {
	return s.battlers[b].hp > 0;
}

// The foes of `b` in battler order: 1 and 3 for the player's, 0 and 2 for the trainer's.
std::array<std::uint8_t, 2> foesOf(std::uint8_t b) {
	return b % 2 == 0 ? std::array<std::uint8_t, 2>{1, 3} : std::array<std::uint8_t, 2>{0, 2};
}

Result<const Move *> moveOf(const Data &data, std::uint16_t id) {
	if (id == 0 || id >= data.moves.size()) {
		return fail(std::format("doubles: no move {}", id));
	}
	return &data.moves[id];
}

// The holds of the battlers `b` held end, as it faints or its place is filled (battle.md, Wrap and Bind).
void let(DoubleState &s, std::uint8_t b) {
	for (std::uint8_t held = 0; held < 4; ++held) {
		if (s.trapper[held] == b) {
			s.battlers[held].condition &= ~trapTurns;
			s.trapper[held] = 4;
		}
	}
}

void pass(DoubleState &s) {
	for (std::uint8_t i = passDraws(s); i > 0; --i) {
		s.rng.next();
	}
}

// A foe's experience, shared between the player's standing battlers (battle.md, Double battles: experience).
Result<void> giveExperience(DoubleState &s, const Battler &foe, const Data &data, Turn &turn) {
	const std::uint8_t share = static_cast<std::uint8_t>(standing(s, 0) + standing(s, 2));
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		Battler &winner = s.battlers[b];
		if (!standing(s, b)) {
			continue;
		}
		auto gained = gain(winner, foe, Kind::Trainer, data, winner.trainerId != s.playerId, share);
		if (!gained) {
			return std::unexpected(gained.error());
		}
		turn.gains.push_back({b, std::move(*gained)});
	}
	return {};
}

// The chosen foe, or when it is down a retarget: the draw's low bit picks a foe, the other when that one is down
// (battle.md, Double battles).
std::uint8_t aimAt(DoubleState &s, std::uint8_t who, std::uint8_t chosen) {
	if (standing(s, chosen)) {
		return chosen;
	}
	const auto foes = foesOf(who);
	const std::uint8_t target = foes[s.rng.next() & 1];
	return standing(s, target) ? target : (foes[0] == target ? foes[1] : foes[0]);
}

// The accuracy draw at `target`; under `who`'s Lock-On a miss still hits (battle.md, Lock-On).
Result<bool> aimHits(DoubleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	auto hit = hits(s.battlers[who], s.battlers[target], m, s.rng.next());
	if (hit && s.locked[target] != 0 && s.lockedBy[target] == who) {
		return true;
	}
	return hit;
}

// One target of a damaging move: the draws, the damage, the chances (battle.md, Double battles).
Result<void> hitOne(DoubleState &s, std::uint8_t who, std::uint8_t target, const Choice &choice, const Move &m,
                    const Data &data, Turn &turn) {
	Battler &self = s.battlers[who], &foe = s.battlers[target];
	Action a{.battler = who, .slot = choice.slot, .target = target, .move = self.moves[choice.slot]};
	if (s.criticals) {
		a.critical = s.rng.next() % 16 == 0 && s.chant[target % 2] == 0;  // the draw under Lucky Chant too
	}
	const auto random = static_cast<std::uint8_t>(100 - s.rng.next() % 16);
	if (m.effect == effect::neverMiss) {
		a.hit = true;  // no accuracy draw (battle.md, Swift)
	} else {
		auto hit = aimHits(s, who, target, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
	}
	if (a.hit) {
		// The 3/4 while the target's partner stands, counted at this hit (battle.md, Double battles: spread moves).
		const bool spread = m.target == target::bothFoes && standing(s, static_cast<std::uint8_t>(target ^ 2));
		auto d = damage(self, foe, m, data.types, a.critical, random, spread);
		if (!d) {
			return std::unexpected(d.error());
		}
		if (*d == 0) {
			return fail(std::format("doubles: move {} has no effect on battler {}, not measured", a.move, target));
		}
		a.damage = std::min(*d, foe.hp);
		foe.hp -= a.damage;
		if ((foe.condition & bideTurns) != 0) {
			s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + a.damage);
			s.struckBy[target] = who;
		}
		if (m.effect == effect::drain) {
			if (foe.ability == ability::liquidOoze) {
				return fail(std::format("doubles: a effect::drain move on battler {} with Liquid Ooze is not measured", target));
			}
			a.drained = drained(self, a.damage);
			self.hp += a.drained;
		}
		if (m.effect == effect::paralysisChance) {
			auto paralysedNow = chanceToParalyse(s.rng, self, foe, m);
			if (!paralysedNow) {
				return std::unexpected(paralysedNow.error());
			}
			a.paralysedTarget = *paralysedNow;
		}
		if (m.effect == effect::confusionChance) {
			auto confusedNow = chanceToConfuse(s.rng, self, foe, m);
			if (!confusedNow) {
				return std::unexpected(confusedNow.error());
			}
			a.confusedTarget = *confusedNow;
		}
		if (m.effect == effect::poisonChance || m.effect == effect::burnChance || m.effect == effect::burnAndThaw) {
			Lcg peek = s.rng;
			if ((foe.status & freezeBit) != 0 && peek.next() % 100 < m.effectChance) {
				return fail("doubles: a burn chance passed on a frozen target is not measured: which comes first, the "
				            "burn or the thaw");
			}
			auto statusNow = chanceToBurnOrPoison(s.rng, self, foe, m);
			if (!statusNow) {
				return std::unexpected(statusNow.error());
			}
			a.statusTarget = *statusNow;
		}
		if (m.effect >= effect::lowerAttackChance && m.effect <= effect::lowerAccuracyChance) {
			auto loweredNow = chanceToLower(s.rng, self, foe, m);
			if (!loweredNow) {
				return std::unexpected(loweredNow.error());
			}
			a.lowered = *loweredNow;
		}
		if (m.effect == effect::trap && (foe.condition & trapTurns) == 0) {
			hold(s.rng, foe);
			if ((foe.condition & trapTurns) != 0) {
				s.trapper[target] = who;
			}
		}
		if (m.effect == effect::iceFang) {
			auto frozenNow = chanceToFreeze(s.rng, self, foe, m);
			if (!frozenNow) {
				return std::unexpected(frozenNow.error());
			}
			a.statusTarget = *frozenNow;
		}
		if (m.effect == effect::flinchChance || m.effect == effect::stomp || m.effect == effect::twister || m.effect == effect::iceFang) {
			auto flinchedNow = chanceToFlinch(s.rng, self, foe, m);
			if (!flinchedNow) {
				return std::unexpected(flinchedNow.error());
			}
			turn.flinched[target] = turn.flinched[target] || *flinchedNow;
		}
		if (m.type == type::fire && foe.hp > 0 && (foe.status & freezeBit) != 0) {
			if (self.ability == ability::normalize) {
				return fail("doubles: a Fire move with Normalize on a frozen target is not measured");
			}
			foe.status &= ~freezeBit;  // a Fire hit thaws the target (battle.md, Freeze)
		}
		if (foe.hp == 0) {
			foe.stages.fill(neutralStage);  // battle.md, Double battles: the end
			foe.condition = 0;
			let(s, target);
			s.trapper[target] = 4;
		}
		if (foe.hp == 0 && target % 2 == 1) {
			auto given = giveExperience(s, foe, data, turn);
			if (!given) {
				return given;
			}
		}
		pass(s);  // after a target is hit (battle.md, Double battles: passes)
	}
	turn.actions.push_back(a);
	return {};
}

// A damaging move at its chosen foe, or at each standing foe in speed order (battle.md, Double battles: spread
// moves).
Result<void> playDamage(DoubleState &s, std::uint8_t who, const Choice &choice, const Move &m, const Data &data,
                        const std::array<std::uint8_t, 4> &speedOrder, Turn &turn) {
	if (m.target == target::chosen) {
		auto r = hitOne(s, who, aimAt(s, who, choice.target), choice, m, data, turn);
		if (!r) {
			return r;
		}
	} else {
		const bool chance = m.effect == effect::paralysisChance || m.effect == effect::poisonChance || m.effect == effect::burnChance ||
		                    m.effect == effect::burnAndThaw;
		for (std::uint8_t target : speedOrder) {
			if (chance && target % 2 != who % 2 && standing(s, target) && s.battlers[target].ability == ability::synchronize) {
				return fail("doubles: Synchronize on a target of a move that reaches more than one is not measured");
			}
		}
		for (std::uint8_t target : speedOrder) {
			if (standing(s, target) && target % 2 != who % 2) {
				auto r = hitOne(s, who, target, choice, m, data, turn);
				if (!r) {
					return r;
				}
			}
		}
	}
	pass(s);  // after the move (battle.md, Double battles: passes)
	return {};
}

// A stat-stage move on the user, the chosen foe, or each standing foe in speed order (battle.md, Double battles:
// stat-stage moves): an accuracy draw for each foe, a pass after each that lands, a pass after the move.
Result<void> playStat(DoubleState &s, std::uint8_t who, const Choice &choice, const Move &m, const StatChange &change,
                      const std::array<std::uint8_t, 4> &speedOrder, Turn &turn) {
	Battler &self = s.battlers[who];
	if (m.effect == effect::defenseCurl) {
		self.condition |= curled;  // battle.md, Battlers
	}
	std::array<std::uint8_t, 4> targets{};
	std::size_t count = 0;
	if (change.self) {
		targets[count++] = who;
	} else if (m.target == target::chosen) {
		targets[count++] = aimAt(s, who, choice.target);
	} else {
		for (std::uint8_t target : speedOrder) {
			if (target % 2 != who % 2 && standing(s, target)) {
				targets[count++] = target;
			}
		}
	}
	for (std::size_t i = 0; i < count; ++i) {
		Battler &whose = s.battlers[targets[i]];
		Action a{.battler = who, .slot = choice.slot, .target = targets[i], .move = self.moves[choice.slot], .hit = true};
		bool kept = false;
		if (!change.self) {
			auto hit = aimHits(s, who, targets[i], m);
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
		// Both stages at the limit: the move fails, with no pass after (battle.md, Double battles: stat-stage moves).
		const bool failed = change.also != Hp && whose.stages[change.stage] == 12 && whose.stages[change.also] == 12;
		if (a.hit && !failed) {
			for (const Stage st : {change.stage, change.also}) {
				if (!kept && st != Hp) {
					std::uint8_t &stage = whose.stages[st];
					stage = static_cast<std::uint8_t>(std::clamp(stage + change.amount, 0, 12));  // at the limit, no change
				}
			}
			pass(s);
		}
		turn.actions.push_back(a);
	}
	pass(s);
	return {};
}

// Bide (battle.md, Bide): the lock, a turn of storing, then twice the damage taken at the last battler that dealt it,
// or a foe drawn when that one is down. No other draw; a pass on each turn as for a move that lands, and at the end.
Result<void> playBide(DoubleState &s, std::uint8_t who, const Choice &choice, bool biding, Turn &turn) {
	Battler &self = s.battlers[who];
	Action a{.battler = who, .slot = choice.slot, .target = who, .move = self.moves[choice.slot], .hit = true};
	if (!biding) {
		self.condition |= bideLock | 0x200;
		s.stored[who] = 0;
		s.struckBy[who] = 4;
	} else if (((self.condition -= 0x100) & bideTurns) == 0) {
		self.condition &= ~bideLock;
		if (s.stored[who] == 0 || s.struckBy[who] == 4) {
			a.hit = false;
		} else {
			const std::uint8_t target = aimAt(s, who, s.struckBy[who]);
			Battler &foe = s.battlers[target];
			if (foe.types[0] == type::ghost || foe.types[1] == type::ghost || !standing(s, target)) {
				return fail("doubles: Bide's release at a Ghost type or with both foes down is not measured");
			}
			a.target = target;
			a.damage = static_cast<std::uint16_t>(std::min<std::uint32_t>(2u * s.stored[who], foe.hp));
			foe.hp -= a.damage;
			if (foe.hp == 0) {
				return fail("doubles: a faint from Bide is not measured");
			}
			if ((foe.condition & bideTurns) != 0) {
				s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + a.damage);
				s.struckBy[target] = who;
			}
		}
	}
	if (a.hit) {
		pass(s);  // as a move that lands, on every turn of Bide (battle.md, Bide)
	}
	turn.actions.push_back(a);
	pass(s);
	return {};
}

// Lock-On: no draw (its accuracy is 0), the lock on the target, a pass and one at the end (battle.md, Lock-On).
void playLock(DoubleState &s, std::uint8_t who, const Choice &choice, Turn &turn) {
	const std::uint8_t target = aimAt(s, who, choice.target);
	Action a{.battler = who, .slot = choice.slot, .target = target, .move = s.battlers[who].moves[choice.slot],
	         .hit = true};
	s.locked[target] = 2;
	s.lockedBy[target] = who;
	pass(s);
	turn.actions.push_back(a);
	pass(s);
}

// Lucky Chant: no draw, a pass if it takes and one at the end; it fails while the side has it (battle.md, Lucky
// Chant).
void playChant(DoubleState &s, std::uint8_t who, const Choice &choice, Turn &turn) {
	Action a{.battler = who, .slot = choice.slot, .target = who, .move = s.battlers[who].moves[choice.slot]};
	a.hit = s.chant[who % 2] == 0;
	if (a.hit) {
		s.chant[who % 2] = 5;
		pass(s);
	}
	turn.actions.push_back(a);
	pass(s);
}

// Damage to `target`, with Bide's store (battle.md, Bide).
void strike(DoubleState &s, std::uint8_t who, std::uint8_t target, std::uint16_t dealt) {
	Battler &foe = s.battlers[target];
	foe.hp -= dealt;
	if ((foe.condition & bideTurns) != 0) {
		s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + dealt);
		s.struckBy[target] = who;
	}
}

// A move at one chosen foe that a single battle plays on its own terms: sleep, confusion and Thunder Wave (status
// moves), the user's level as damage, and multi-hit moves (battle.md, Double battles: other moves). One accuracy
// draw; a pass after a status move that takes, after the fixed damage, or after each strike while the foe stands; a
// pass at the end.
Result<void> playOther(DoubleState &s, std::uint8_t who, const Choice &choice, const Move &m, const Data &data,
                       Turn &turn) {
	Battler &self = s.battlers[who];
	const std::uint8_t target = aimAt(s, who, choice.target);
	Battler &foe = s.battlers[target];
	Action a{.battler = who, .slot = choice.slot, .target = target, .move = self.moves[choice.slot]};
	const bool immune = untouched(m, foe, data.types);
	if (m.effect == effect::multiHit) {
		if (immune) {
			return fail(std::format("doubles: move {} on battler {}, which its type cannot touch, is not measured", a.move,
			                        target));
		}
		const std::uint16_t first = s.rng.next() % 4;  // as in a single battle (battle.md, Multi-hit moves)
		const int count = first < 2 ? first + 2 : s.rng.next() % 4 + 2;
		for (int i = 0; i < count && foe.hp > 0; ++i) {
			const bool critical = s.criticals && s.rng.next() % 16 == 0 && s.chant[target % 2] == 0;
			const auto random = static_cast<std::uint8_t>(100 - s.rng.next() % 16);
			if (i == 0) {
				auto hit = aimHits(s, who, target, m);
				if (!hit) {
					return std::unexpected(hit.error());
				}
				a.hit = *hit;
				if (!a.hit) {
					break;
				}
			}
			const bool spread = false;
			auto d = damage(self, foe, m, data.types, critical, random, spread);
			if (!d) {
				return std::unexpected(d.error());
			}
			const std::uint16_t dealt = std::min(*d, foe.hp);
			strike(s, who, target, dealt);
			a.damage = static_cast<std::uint16_t>(a.damage + dealt);
			a.critical = a.critical || critical;
			a.strikes += 1;
			if (foe.hp == 0) {
				return fail(std::format("doubles: a faint from a multi-hit move is not measured (battler {})", target));
			}
			pass(s);
		}
	} else {
		auto hit = aimHits(s, who, target, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
		if (m.effect == effect::levelDamage || m.effect == effect::sonicBoom) {
			if (immune) {
				return fail(std::format("doubles: move {} on battler {}, which its type cannot touch, is not measured",
				                        a.move, target));
			}
			if (a.hit) {
				a.damage = std::min<std::uint16_t>(m.effect == effect::sonicBoom ? 20 : self.level, foe.hp);
				strike(s, who, target, a.damage);
				if (foe.hp == 0) {
					return fail(std::format("doubles: a faint from fixed damage is not measured (battler {})", target));
				}
				pass(s);
			}
		} else if (a.hit) {
			if (m.effect == effect::confuse) {
				if ((foe.condition & confusionTurns) == 0) {
					auto r = confuseTarget(s.rng, foe);
					if (!r) {
						return std::unexpected(r.error());
					}
					a.inflicted = true;
				}
			} else {
				auto landed = inflict(s.rng, foe, m, data.types);
				if (!landed) {
					return std::unexpected(landed.error());
				}
				a.inflicted = *landed;
			}
			if (a.inflicted) {
				pass(s);
			}
		}
	}
	turn.actions.push_back(a);
	pass(s);
	return {};
}

Result<const Move *> checked(const DoubleState &s, std::uint8_t b, const Choice &c, const Data &data) {
	const Battler &self = s.battlers[b];
	if (c.slot >= 4 || self.moves[c.slot] == 0 || self.pp[c.slot] == 0) {
		return fail(std::format("doubles: battler {} has no usable move in slot {}", b, c.slot));
	}
	if (auto p = played(self.moves[c.slot], data); !p) {
		return std::unexpected(p.error());
	}
	const Move &move = data.moves[self.moves[c.slot]];
	if (move.target == target::chosen && (c.target > 3 || c.target % 2 == b % 2)) {
		return fail(std::format("doubles: battler {} aims at battler {}, not a foe; not measured", b, c.target));
	}
	return &move;
}

}  // namespace

Result<void> played(std::uint16_t move, const Data &data) {
	auto m = moveOf(data, move);
	if (!m) {
		return std::unexpected(m.error());
	}
	const Move &mv = **m;
	const auto change = statChange(mv);
	if ((damaging(mv) && (mv.target == target::chosen || mv.target == target::bothFoes)) ||
	    (change && (change->self ? mv.target == target::user : mv.target == target::chosen || mv.target == target::bothFoes)) ||
	    (mv.effect == effect::bide && mv.target == target::user) || (mv.effect == effect::luckyChant && mv.target == target::userSide) || (mv.effect == effect::teleport && mv.target == target::user) ||
	    (mv.effect == effect::lockOn && mv.target == target::chosen) ||
	    ((mv.effect == effect::putToSleep || mv.effect == effect::confuse || mv.effect == effect::paralyse || mv.effect == effect::levelDamage ||
	      mv.effect == effect::sonicBoom ||
	      (mv.effect == effect::multiHit && mv.kind < 2)) &&
	     mv.target == target::chosen)) {
		return {};
	}
	return fail(std::format("doubles: move {} (effect {}, target field {:#x}) is not played", move, mv.effect, mv.target));
}

Result<void> aimed(const DoubleState &state, std::uint8_t battler, const Choice &choice, const Data &data) {
	if (battler > 3) {
		return fail(std::format("doubles: no battler {}", battler));
	}
	auto m = checked(state, battler, choice, data);
	if (!m) {
		return std::unexpected(m.error());
	}
	if ((*m)->target == target::chosen && state.battlers[choice.target].hp == 0) {
		return fail(std::format("doubles: battler {} aims at battler {}, which has fainted", battler, choice.target));
	}
	return {};
}

namespace {

// The sort after the choices, which is the turn's order: as sortBySpeed, with a higher priority first and a tie draw
// only between equal priorities (battle.md, Double battles: sorting by speed).
std::array<std::uint8_t, 4> sortForTurn(DoubleState &state, const std::array<int, 4> &priority) {
	std::array<std::uint8_t, 4> order{0, 1, 2, 3};
	for (std::size_t i = 0; i < 4; ++i) {
		for (std::size_t j = i + 1; j < 4; ++j) {
			const std::uint8_t a = order[i], c = order[j];
			const bool aUp = standing(state, a), cUp = standing(state, c);
			const std::uint32_t sa = orderSpeed(state.battlers[a]), sc = orderSpeed(state.battlers[c]);
			if (aUp != cUp) {
				if (cUp) {
					std::swap(order[i], order[j]);
				}
			} else if (priority[c] != priority[a]) {
				if (priority[c] > priority[a]) {
					std::swap(order[i], order[j]);
				}
			} else if (sc > sa || (sc == sa && (state.rng.next() & 1) != 0)) {
				std::swap(order[i], order[j]);
			}
		}
	}
	return order;
}

}  // namespace

std::array<std::uint8_t, 4> sortBySpeed(DoubleState &state) {
	std::array<std::uint8_t, 4> order{0, 1, 2, 3};
	for (std::size_t i = 0; i < 4; ++i) {
		for (std::size_t j = i + 1; j < 4; ++j) {
			const std::uint8_t a = order[i], c = order[j];
			const bool aUp = standing(state, a), cUp = standing(state, c);
			const std::uint32_t sa = orderSpeed(state.battlers[a]), sc = orderSpeed(state.battlers[c]);
			if (aUp != cUp) {
				if (cUp) {
					std::swap(order[i], order[j]);
				}
			} else if (sc > sa || (sc == sa && (state.rng.next() & 1) != 0)) {
				std::swap(order[i], order[j]);
			}
		}
	}
	return order;
}

std::uint8_t passDraws(const DoubleState &state) {
	std::uint8_t n = 0;
	for (std::uint8_t b = 0; b < 4; ++b) {
		if (standing(state, b) && standing(state, static_cast<std::uint8_t>(b ^ 1))) {
			++n;
		}
	}
	return n;
}

Result<Choice> chooseEnemy(DoubleState &state, std::uint8_t battler, const Data &data) {
	if (battler % 2 == 0 || battler > 3 || !standing(state, battler)) {
		return fail(std::format("doubles: battler {} is not a standing enemy", battler));
	}
	state.rng.next();  // the foe pick; the choice does not read it
	for (int i = 0; i < 4; ++i) {
		state.rng.next();
	}
	const Battler &self = state.battlers[battler];
	std::array<int, 4> best{-1, -1, -1, -1};
	std::array<std::uint8_t, 4> bestSlot{};
	for (std::uint8_t i = 0; i < 4; ++i) {
		if (i == battler || !standing(state, i)) {
			continue;
		}
		for (int k = 0; k < 4; ++k) {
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
			return fail("doubles: the trainer's battler has no move");
		}
		if (top < 0) {
			// The game keeps each target's best as an unsigned byte (battle.md, Double battles: the AI).
			return fail("doubles: the trainer AI with a best score below 0 is not measured");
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
		return fail("doubles: the trainer's battler has no foe standing");
	}
	const std::uint8_t target = tied[static_cast<std::size_t>(state.rng.next() % count)];
	return Choice{.slot = bestSlot[target], .target = target};
}

Result<Turn> step(DoubleState &live, const TurnInput &input, const Data &data) {
	DoubleState state = live;  // a refusal leaves the battle as it was
	if (state.over) {
		return fail("doubles: the battle is over");
	}
	if (state.replacing != 4) {
		return fail(std::format("doubles: battler {} waits for a member to come in", state.replacing));
	}
	std::uint8_t down = 0;
	for (std::uint8_t b = 0; b < 4; ++b) {
		const Battler &x = state.battlers[b];
		if (!standing(state, b)) {
			++down;
			continue;
		}
		if (x.item != 0) {
			return fail(std::format("doubles: battler {} holds an item, not measured", b));
		}
		if ((x.status & ~(paralysed | poisoned | burned | sleepTurns | freezeBit)) != 0 || (x.status != 0 && (x.ability == ability::quickFeet || x.ability == ability::magicGuard))) {
			return fail(std::format("doubles: battler {} has status {:#x} with ability {}, not played", b, x.status,
			                        x.ability));
		}
		if ((x.condition & ~(confusionTurns | curled | trapTurns | bideLock | bideTurns)) != 0) {
			return fail(std::format("doubles: battler {} has condition {:#x}, not played", b, x.condition));
		}
	}
	if (down > 2) {
		return fail("doubles: three battlers down is not measured");
	}
	Turn turn;
	std::array<Choice, 4> choice{input.player[0], {}, input.player[1], {}};
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		if (const auto locked = bideSlot(state.battlers[b], data)) {
			choice[b] = {.slot = *locked, .target = b};
		}
	}
	for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{3}}) {
		if (const auto locked = bideSlot(state.battlers[e], data); locked && standing(state, e)) {
			choice[e] = {.slot = *locked, .target = e};  // not asked: no AI draw (battle.md, Bide)
			turn.enemy[e / 2] = choice[e];
		} else if (standing(state, e)) {
			auto c = chooseEnemy(state, e, data);
			if (!c) {
				return std::unexpected(c.error());
			}
			choice[e] = *c;
			turn.enemy[e / 2] = *c;
		}
	}
	std::array<const Move *, 4> moves{};
	for (std::uint8_t b = 0; b < 4; ++b) {
		if (standing(state, b)) {
			auto m = checked(state, b, choice[b], data);
			if (!m) {
				return std::unexpected(m.error());
			}
			moves[b] = *m;
		}
	}
	std::array<int, 4> priority{};
	for (std::uint8_t b = 0; b < 4; ++b) {
		priority[b] = moves[b] != nullptr ? moves[b]->priority : 0;
	}
	const auto order = sortForTurn(state, priority);
	for (int i = 0; i < 4; ++i) {
		state.rng.next();  // the turn's opening draws
	}
	for (std::uint8_t who : order) {
		const auto speedOrder = sortBySpeed(state);  // before each place in the order, the speed list again
		if (!standing(state, who)) {
			pass(state);  // a battler down still reaches the move's end (battle.md, Double battles: a whole turn)
			continue;
		}
		Battler &self = state.battlers[who];
		if ((self.condition & confusionTurns) != 0 && self.status != 0) {
			return fail(std::format("doubles: battler {} both confused and with a status is not measured", who));
		}
		if ((self.condition & bideTurns) != 0 && (self.condition & confusionTurns) != 0) {
			return fail(std::format("doubles: Bide's turns of battler {} while confused are not measured", who));
		}
		const bool frozen = (self.status & freezeBit) != 0;
		if (frozen && (self.condition & (confusionTurns | bideTurns)) != 0) {
			return fail(std::format("doubles: battler {} frozen and confused or in Bide is not measured", who));
		}
		if (frozen && staysFrozen(state.rng, self, *moves[who])) {  // before a flinch (battle.md, Freeze)
			turn.frozen[who] = true;
			pass(state);
			continue;
		}
		if (turn.flinched[who]) {  // no PP used; the move's end still passes
			if (self.status != 0 || (self.condition & confusionTurns) != 0) {
				return fail(std::format("doubles: a flinch of battler {} with a status or confusion is not measured", who));
			}
			self.condition &= ~(bideLock | bideTurns);  // a flinch ends Bide (battle.md, Bide)
			pass(state);
			continue;
		}
		if ((self.status & sleepTurns) != 0 && (self.condition & (confusionTurns | bideTurns)) != 0) {
			return fail(std::format("doubles: battler {} asleep and confused or in Bide is not measured", who));
		}
		if (sleeps(self)) {  // no PP used; the move's end still passes (battle.md, Sleep)
			turn.slept[who] = true;
			pass(state);
			continue;
		}
		auto hurt = hurtsItself(state.rng, self, data.types);
		if (!hurt) {
			return std::unexpected(hurt.error());
		}
		turn.hurtItself[who] = *hurt;
		if (*hurt || cannotMove(state.rng, self)) {  // no PP used; the move's end still passes
			turn.fullyParalysed[who] = !*hurt;
			self.condition &= ~(bideLock | bideTurns);  // full paralysis ends Bide (battle.md, Bide)
			pass(state);
			continue;
		}
		// The PP comes off the first slot holding the move, not always the slot chosen (battle.md, Double battles).
		const auto spent = std::find(self.moves.begin(), self.moves.end(), self.moves[choice[who].slot]);
		const bool biding = moves[who]->effect == effect::bide && (self.condition & bideTurns) != 0;  // no PP on its later turns
		if (!biding) {
			self.pp[static_cast<std::size_t>(spent - self.moves.begin())] -= 1;
		}
		const auto change = statChange(*moves[who]);
		const std::uint16_t e = moves[who]->effect;
		const bool other =
		    e == effect::putToSleep || e == effect::confuse || e == effect::paralyse || e == effect::levelDamage || e == effect::sonicBoom || e == effect::multiHit;
		if (e == effect::luckyChant) {
			playChant(state, who, choice[who], turn);
			continue;
		}
		if (e == effect::lockOn) {
			playLock(state, who, choice[who], turn);
			continue;
		}
		if (e == effect::teleport) {
			// It fails in a trainer's battle: no draw, the pass at the end (battle.md, Teleport).
			turn.actions.push_back(Action{.battler = who, .slot = choice[who].slot, .target = who,
			                              .move = self.moves[choice[who].slot]});
			pass(state);
			continue;
		}
		auto played = e == effect::bide ? playBide(state, who, choice[who], biding, turn)
		              : other ? playOther(state, who, choice[who], *moves[who], data, turn)
		              : change ? playStat(state, who, choice[who], *moves[who], *change, speedOrder, turn)
		                       : playDamage(state, who, choice[who], *moves[who], data, speedOrder, turn);
		if (!played) {
			return std::unexpected(played.error());
		}
		const bool playerDown = !standing(state, 0) && !standing(state, 2);
		const bool enemyDown = !standing(state, 1) && !standing(state, 3);
		if (playerDown && state.reserves > 0 && !enemyDown) {
			return fail("doubles: both player battlers down with a member left is not measured");
		}
		if (playerDown || enemyDown) {
			state.over = true;  // what the game draws after the last faint is not known
			state.turns += 1;
			live = state;
			return turn;
		}
	}
	// Poison and burn, with no draw (battle.md, Burn and poison).
	for (std::uint8_t b = 0; b < 4; ++b) {
		Battler &x = state.battlers[b];
		const std::uint16_t lost = residual(x);
		if (lost >= x.hp && lost > 0) {
			return fail(std::format("doubles: battler {} fainting from poison or a burn is not measured", b));
		}
		x.hp = static_cast<std::uint16_t>(x.hp - lost);
		turn.residual[b] = lost;
		auto squeezed = squeeze(x);
		if (!squeezed) {
			return std::unexpected(squeezed.error());
		}
		if (*squeezed >= x.hp && *squeezed > 0) {
			return fail(std::format("doubles: battler {} fainting from a effect::trap is not measured", b));
		}
		x.hp = static_cast<std::uint16_t>(x.hp - *squeezed);
		turn.squeezed[b] = *squeezed;
		if ((x.condition & trapTurns) == 0) {
			state.trapper[b] = 4;
		}
	}
	for (std::uint8_t &left : state.chant) {
		if (left != 0) {
			--left;  // battle.md, Lucky Chant
		}
	}
	for (std::size_t b = 0; b < 4; ++b) {
		if (state.locked[b] != 0 && --state.locked[b] == 0) {
			state.lockedBy[b] = 4;  // battle.md, Lock-On
		}
	}
	// The turn's end (battle.md, Double battles: a whole turn): two sorts, the closing pass, a sort.
	(void)sortBySpeed(state);
	(void)sortBySpeed(state);
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		if (!standing(state, b) && state.reserves > 0) {
			// The game sorts twice more and waits for the member (battle.md, Double battles: a replacement).
			(void)sortBySpeed(state);
			(void)sortBySpeed(state);
			state.replacing = b;
			state.turns += 1;
			live = state;
			return turn;
		}
	}
	pass(state);
	(void)sortBySpeed(state);
	state.turns += 1;
	live = state;
	return turn;
}

Result<void> replace(DoubleState &state, std::uint8_t battler, const Battler &member) {
	if (state.replacing != battler || battler > 3) {
		return fail(std::format("doubles: battler {} does not wait for a member", battler));
	}
	if (member.hp == 0) {
		return fail("doubles: the member sent in has fainted");
	}
	state.battlers[battler] = member;
	let(state, battler);
	state.trapper[battler] = 4;
	for (std::size_t b = 0; b < 4; ++b) {
		if (b == battler || state.lockedBy[b] == battler) {
			state.locked[b] = 0;  // a lock on or by the one leaving ends (battle.md, Lock-On)
			state.lockedBy[b] = 4;
		}
	}
	state.reserves -= 1;
	state.replacing = 4;
	pass(state);  // the turn's closing pass
	(void)sortBySpeed(state);
	return {};
}

namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'B', 'D'};
constexpr std::uint32_t kVersion = 9;
constexpr std::size_t kSize = 4 + 4 + 4 * battlerBytes + 4 + 4 + 1 + 4 + 4 + 1 + 1 + 1 + 4 + 4 * 2 + 4 + 2 + 4 + 4 + 4;

void put(std::vector<std::uint8_t> &out, std::uint32_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

std::uint32_t get(std::span<const std::uint8_t> in, std::size_t &at, int bytes) {
	std::uint32_t v = 0;
	for (int i = 0; i < bytes; ++i) {
		v |= std::uint32_t{in[at++]} << (8 * i);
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

}  // namespace

std::vector<std::uint8_t> save(const DoubleState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	out.reserve(kSize);
	put(out, kVersion, 4);
	for (const Battler &b : s.battlers) {
		saveBattler(out, b);
	}
	put(out, s.rng.state, 4);
	put(out, s.aiFlags, 4);
	put(out, s.criticals ? 1 : 0, 1);
	put(out, s.turns, 4);
	put(out, s.playerId, 4);
	put(out, s.over ? 1 : 0, 1);
	put(out, s.reserves, 1);
	put(out, s.replacing, 1);
	for (std::uint8_t t : s.trapper) {
		put(out, t, 1);
	}
	for (std::uint16_t v : s.stored) {
		put(out, v, 2);
	}
	for (std::uint8_t b : s.struckBy) {
		put(out, b, 1);
	}
	for (std::uint8_t v : s.chant) {
		put(out, v, 1);
	}
	for (std::size_t b = 0; b < 4; ++b) {
		put(out, s.locked[b], 1);
		put(out, s.lockedBy[b], 1);
	}
	put(out, checksum(out), 4);
	return out;
}

Result<DoubleState> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() != kSize || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a double battle state");
	}
	std::size_t at = bytes.size() - 4;
	if (get(bytes, at, 4) != checksum(bytes.first(bytes.size() - 4))) {
		return fail("the double battle state is damaged");
	}
	at = 4;
	if (get(bytes, at, 4) != kVersion) {
		return fail("a double battle state of another version");
	}
	DoubleState s;
	for (Battler &b : s.battlers) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		b = *read;
	}
	s.rng.state = get(bytes, at, 4);
	s.aiFlags = get(bytes, at, 4);
	const auto criticals = get(bytes, at, 1);
	s.criticals = criticals != 0;
	s.turns = get(bytes, at, 4);
	s.playerId = get(bytes, at, 4);
	const auto ended = get(bytes, at, 1);
	s.reserves = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.replacing = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::uint8_t &t : s.trapper) {
		t = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (t > 4) {
			return fail(std::format("the double battle state names battler {} as a trapper", t));
		}
	}
	for (std::uint16_t &v : s.stored) {
		v = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint8_t &b : s.struckBy) {
		b = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (b > 4) {
			return fail(std::format("the double battle state names battler {} as a Bide's last attacker", b));
		}
	}
	for (std::uint8_t &v : s.chant) {
		v = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (v > 5) {
			return fail("the double battle state has a Lucky Chant past 5 turns");
		}
	}
	for (std::size_t b = 0; b < 4; ++b) {
		s.locked[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.lockedBy[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (s.locked[b] > 2 || s.lockedBy[b] > 4 || (s.locked[b] != 0) != (s.lockedBy[b] != 4)) {
			return fail(std::format("the double battle state has a damaged Lock-On on battler {}", b));
		}
	}
	if (criticals > 1 || ended > 1) {
		return fail("the double battle state has a flag that is not 0 or 1");
	}
	if (s.replacing != 0 && s.replacing != 2 && s.replacing != 4) {
		return fail(std::format("the double battle state has battler {} waiting for a member", s.replacing));
	}
	s.over = ended != 0;
	return s;
}

}  // namespace pt::sim::battle::doubles
