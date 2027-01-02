#include "sim/battle/effects_internal.h"
#include "sim/battle/held_acts.h"
#include "sim/battle/play_on.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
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

bool playedIn(std::uint16_t id, const Data &data, bool doubles) {
	auto found = moveOf(data, id);
	return found && playedIn(**found, doubles);
}

Result<void> pursue(BattleState &state, std::uint8_t who, std::uint8_t slot, std::uint8_t target, const Data &data,
                    Turn &turn) {
	Battler &self = state.battlers[who], &foe = state.battlers[target];
	const std::uint16_t id = self.moves[slot];
	// The PP comes off the first slot holding the move, as for any move.
	const auto spent = static_cast<std::size_t>(std::find(self.moves.begin(), self.moves.end(), id) - self.moves.begin());
	if (id >= data.moves.size() || self.pp[spent] == 0) {
		return fail(std::format("battle: Pursuit from slot {} with no move or PP", slot));
	}
	self.pp[spent] = static_cast<std::uint8_t>(self.pp[spent] - std::min<int>(self.pp[spent], foe.ability == Ability::Pressure ? 2 : 1));
	Move m = data.moves[id];
	m.power = static_cast<std::uint8_t>(std::min<unsigned>(m.power * kPursuitFactor, UINT8_MAX));
	const std::array<std::uint8_t, 4> order{0, 1, 2, 3};
	Context c{.state = state, .who = who, .choice = {.slot = slot, .target = target}, .move = m, .data = data,
	          .speedOrder = order, .turn = turn, .biding = false, .id = id};
	if (unhurt(m, foe, data.types)) {
		return untouchable(c, target);
	}
	Action a = actionOf(c, target);
	a.hit = true;
	if (state.criticals) {
		auto critical = criticalHit(state, who, target, m, data);
		if (!critical) {
			return std::unexpected(critical.error());
		}
		a.critical = *critical;
	}
	const std::uint8_t random = randomFactor(state);
	const Battler struck = braced(state, who, target);
	auto d = damage(striking(state, who), struck, m, data.types, a.critical, random, false, screenedAt(state, target, m),
	                weatherAt(state), gendersOf(self, struck, data), holdsOf(self, struck, data.holds));
	if (!d) {
		return std::unexpected(d.error());
	}
	const bool single = state.count == kSides, walled = struckSubstitute(c, target, a, *d);
	a.damage = walled ? std::uint16_t{0} : taken(c, target, *d);
	if (!single && a.damage == foe.hp && target % kSides != 0) {
		return fail("battle: a knock-out by Pursuit at a switch in a double battle is not measured");
	}
	if (single) {
		pass(state);  // one felled here still has its part in it
	}
	if (!walled) {
		strike(c, target, a.damage);
	}
	if (target % kSides == 0) {
		turn.leftWith[target / kSides] = foe.hp;
	}
	turn.actions.push_back(a);
	return single ? knockedOut(state, target, data, turn) : Result<void>{};
}

// Whether `who`'s move from `slot` is Pursuit at the other, which leaves the single battle now; it is played then. Asleep
// or frozen it does not chase, and its move comes at its place (battle-moves.md, Pursuit).
Result<bool> chases(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn) {
	const Battler &self = state.battlers[who];
	if (slot >= self.moves.size() || self.moves[slot] >= data.moves.size() ||
	    data.moves[self.moves[slot]].effect != Effect::Pursuit || (self.status & (kSleepTurns | kFreezeBit)) != 0) {
		return false;
	}
	const BattleState before = state;
	const Turn turnBefore = turn;
	if (auto r = pursue(state, who, slot, static_cast<std::uint8_t>(1 - who), data, turn); !r) {
		if (!past(data, r.error())) {
			return std::unexpected(r.error());
		}
		state = before;  // a move like any other, at the newcomer
		turn = turnBefore;
		return false;
	}
	return true;
}

std::uint16_t heldHeal(BattleState &state, std::uint8_t who, const Data &data) {
	Battler &b = state.battlers[who];
	if (b.hp == 0 || b.hp > b.maxHp / kBerryShare) {
		return 0;
	}
	const auto [effect, parameter] = heldBy(b, data.holds);
	std::uint32_t heal = 0;
	switch (effect) {
	case HoldEffect::HealFlat:
		heal = parameter;
		break;
	case HoldEffect::HealShare:
		heal = std::max<std::uint32_t>(std::uint32_t{b.maxHp} * parameter / kHealPercent, 1);
		break;
	default:
		return 0;
	}
	const auto gained = static_cast<std::uint16_t>(std::min<std::uint32_t>(heal, b.maxHp - b.hp));
	b.hp = static_cast<std::uint16_t>(b.hp + gained);
	state.usedItem[who] = b.item;
	b.item = 0;
	return gained;
}

// Levitate's hold against Ground moves is played as a type that cannot be touched (battle.md, A type it cannot touch;
// battle-doubles.md, Ground moves); against Mold Breaker a Ground move that can reach a battler with it is refused.
Result<void> levitating(const BattleState &state, std::uint8_t who, const Move &m) {
	if (m.type != Type::Ground || m.kind == MoveKind::Status || state.battlers[who].ability != Ability::MoldBreaker) {
		return {};
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (b != who && standing(state, b) && state.battlers[b].ability == Ability::Levitate) {
			return fail("battle: a Ground move by Mold Breaker beside Levitate is not measured");
		}
	}
	return {};
}
// The bit of a move's flags that lets Mirror Move copy it (battle-moves.md, Mirror Move).
constexpr std::uint8_t kMirrorFlag = 0x10;

// After a move with the mirror flag: each battler it was aimed at, hit or missed, keeps it as the last move at it
// (battle-moves.md, Mirror Move).
void noteMirrored(BattleState &state, const Turn &turn, std::size_t from, const Data &data) {
	for (std::size_t i = from; i < turn.actions.size(); ++i) {
		const Action &a = turn.actions[i];
		const bool mirrorable = a.move < data.moves.size() && (data.moves[a.move].flags & kMirrorFlag) != 0;
		if (mirrorable && a.target < state.count && a.target != a.battler) {
			state.mirrored[a.target] = a.move;
		}
	}
}


// What Gravity changes that the engine does not play is refused: a barred move used, and a Ground move of several
// strikes beside a battler that is Flying or has Levitate, which Gravity brings down (battle-moves.md, Gravity).
Result<void> underGravity(const BattleState &state, std::uint8_t who, std::uint16_t id, const Move &m) {
	if (state.gravity == 0) {
		return {};
	}
	if (std::ranges::contains(kGrounded, id)) {
		return fail(std::format("battle: move {} under Gravity is not measured", id));
	}
	const auto aloft = [&](std::uint8_t b) {
		const Battler &x = state.battlers[b];
		return standing(state, b) && (std::ranges::contains(x.types, raw(Type::Flying)) || x.ability == Ability::Levitate);
	};
	bool any = false;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		any = any || (b != who && aloft(b));
	}
	const bool strikes = m.effect == Effect::DoubleHit || m.effect == Effect::MultiHit || m.effect == Effect::TripleKick;
	if (m.type == Type::Ground && strikes && any) {
		return fail("battle: a Ground move of several strikes at a battler Gravity brings down is not measured");
	}
	return {};
}

// Struggle (battle-moves.md, Struggle): a hit with no accuracy draw and no type, so no type factor and no
// same-type bonus, with its cost after it (`struggleCost`).
Result<void> playStruggle(Context &c) {
	Move hit = c.move;
	hit.type = raw(Type::Typeless);
	hit.effect = raw(Effect::Struggle);
	Context struck{.state = c.state, .who = c.who, .choice = c.choice, .move = hit, .data = c.data,
	               .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	               .previous = c.previous};
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (auto r = hitOne(struck, target); !r) {
		return r;
	}
	pass(c.state);
	return {};
}

namespace {

// Pressure's extra PP for `who`'s move (battle.md, Abilities): by the move's target field, one for each foe
// standing with Pressure at a move at both foes or the foes' side, or at Imprison; one for each other battler
// standing with it at a move at all others or the field; none at the user, its side or partner; else one when
// the foe it aims at (`target`) has it. A move that picks its own target beside Pressure, and two battlers with it,
// are refused.
Result<unsigned> pressured(const BattleState &state, std::uint8_t who, const Move &m, std::uint8_t target) {
	const auto holds = [&](std::uint8_t b) {
		return b != who && standing(state, b) && state.battlers[b].ability == Ability::Pressure;
	};
	unsigned foes = 0, others = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		foes += holds(b) && b % kSides != who % kSides ? 1u : 0u;
		others += holds(b) ? 1u : 0u;
	}
	if (others == 0) {
		return 0u;
	}
	if (others > 1) {
		return fail("battle: two battlers with Pressure in a double battle is not measured");
	}
	const auto t = static_cast<Target>(m.target);
	if (m.effect == Effect::Imprison || t == Target::BothFoes || t == Target::FoeSide) {
		return foes;
	}
	if (t == Target::AllOthers || t == Target::Field) {
		return others;
	}
	if (t == Target::User || t == Target::UserSide || t == Target::Ally || t == Target::UserOrAlly || m.effect == Effect::Snatch) {
		return 0u;
	}
	if (t == Target::Varies) {
		return fail("battle: a move that picks its own target beside Pressure is not measured");
	}
	const std::uint8_t aimed = state.count == kDoubleCount ? target : static_cast<std::uint8_t>(who ^ 1);
	return aimed % kSides != who % kSides && holds(aimed) ? 1u : 0u;
}

// The record of the last move aimed at each target of the move (battle-moves-2.md, Conversion 2): written as the
// move lands, with its type (Normal under Normalize), and cleared as it misses, has no effect (a damaging move at a
// type it cannot touch) or fails; a move at
// its user, a side or the field clears the record of the battler its action names.
void noteAimed(BattleState &s, std::uint8_t who, const Move &used, std::uint16_t id, std::span<const Action> actions,
               const Data &data) {
	const bool aimed = used.target < raw(Target::User);
	for (const Action &a : actions) {
		if (a.battler != who || a.target >= s.battlers.size()) {
			continue;
		}
		const bool none = used.kind != raw(MoveKind::Status) && unhurt(used, s.battlers[a.target], data.types);
		const bool write = aimed && a.hit && !none;
		s.aimedBy[a.target] = write ? id : std::uint16_t{0};
		s.aimedType[a.target] =
			!write ? std::uint8_t{0} : s.battlers[who].ability == Ability::Normalize ? raw(Type::Normal) : used.type;
	}
}

// Lightning Rod in a double battle (battle-doubles.md, Lightning Rod): an Electric move aimed at one battler goes to
// the first in turn order, other than its user, that stands with the ability, unless the user has Normalize or Mold
// Breaker, and the AI is shown the ability. Storm Drain does the same with a Water move. No draw. Beside Follow Me on the other side it is not measured.
Result<void> drawnToRod(BattleState &s, std::uint8_t who, const Move &m, const std::array<std::uint8_t, 4> &order,
                        Choice &choice) {
	const std::uint8_t self = s.battlers[who].ability;
	const std::uint8_t follow = s.followed[(who + 1u) % kSides];
	const std::uint8_t rod = m.type == Type::Electric ? raw(Ability::LightningRod)
	                         : m.type == Type::Water  ? raw(Ability::StormDrain)
	                                                  : 0;
	if (s.count < kDoubleCount || rod == 0 || self == Ability::Normalize || self == Ability::MoldBreaker ||
	    (m.target != Target::Chosen && m.target != Target::RandomFoe)) {
		return {};
	}
	const auto *holder = std::ranges::find_if(order, [&](std::uint8_t b) {
		return b != who && b < s.count && standing(s, b) && s.battlers[b].ability == rod;
	});
	if (holder == order.end()) {
		return {};
	}
	if (m.target == Target::RandomFoe || !standing(s, choice.target) || (follow != kNoBattler && standing(s, follow))) {
		return fail("battle: Lightning Rod or Storm Drain beside a move at a random foe or a fallen target, or Follow "
		            "Me, is not measured");
	}
	if (choice.target != *holder) {
		choice.target = *holder;
		showAbility(s, *holder);
	}
	return {};
}

// Reckless raises the power of the moves with recoil by a fifth, truncated (battle-moves.md, Recoil).
Move reckless(const Move &move, const Battler &user) {
	Move used = move;
	if (user.ability == Ability::Reckless &&
	    (used.effect == Effect::Recoil || used.effect == Effect::RecoilThird || used.effect == Effect::HeadSmash ||
	     used.effect == Effect::FlareBlitz)) {
		used.power = static_cast<std::uint8_t>(used.power * kRecklessTenths / kFactorUnit);
	}
	return used;
}

// A move at one foe in a double battle, with both foes down before it: the retarget's draw, and the move does nothing,
// with its closing pass alone (battle-doubles.md, Two single trainers).
bool noFoeLeft(const BattleState &s, std::uint8_t who, const Move &m, std::uint8_t target) {
	return s.count == kDoubleCount && m.target == Target::Chosen && !standing(s, target) &&
	       std::ranges::none_of(foesOf(who), [&](std::uint8_t b) { return standing(s, b); });
}

}  // namespace

Result<void> act(BattleState &state, std::uint8_t who, Choice choice, const Data &data,
                 const std::array<std::uint8_t, 4> &speedOrder, Turn &turn) {
	Battler &self = state.battlers[who];
	const bool struggling = choice.slot == kStruggleSlot;
	if (struggling && state.encored[who] != 0) {
		if (auto r = unmeasured(data, "battle: Struggle under Encore is not measured"); !r) {
			return r;
		}
	}
	if (state.encored[who] != 0 && !struggling) {
		choice.slot = state.encoreSlot[who];  // Encore, even one that landed this turn, holds the slot (battle.md)
	}
	const bool called = heldByCalled(self);
	if (!called) {
		self.called = 0;
	}
	const std::uint16_t id = moveIn(self, choice.slot);
	if (auto p = struggling ? moveOf(data, id).transform([](const Move *) {}) : played(id, data); !p) {
		return p;
	}
	if (imprisoned(state, who, id)) {
		return fail(std::format("battle: battler {}'s move {}, blocked by Imprison after it was chosen, is not measured",
		                        who, id));
	}
	const Move &m = data.moves[id];
	if (auto l = levitating(state, who, m); !l) {
		return l;
	}
	if (auto g = underGravity(state, who, id, m); !g) {
		return g;
	}
	// A move at a random foe draws it as the action starts, before the checks that may stop the move (battle-moves.md,
	// Petal Dance). Struggle does too, though its record names one chosen foe (battle-moves.md, Struggle).
	if (state.count == kDoubleCount && (struggling || m.target == Target::RandomFoe)) {
		choice.target = pickFoe(state, who);
	}
	const bool away = hiddenAway(self, data);
	auto moves = beforeMove(state, who, id, data, turn);
	if (!moves) {
		return std::unexpected(moves.error());
	}
	const bool rolling = (m.effect == Effect::Rollout && (self.condition & kRollLock) != 0) ||
	                     (m.effect == Effect::Uproar && (self.condition & kUproarTurns) != 0) ||
	                     (m.effect == Effect::Rampage && (self.condition & kRampageTurns) != 0);
	// Kept from moving, Petal Dance's lock and an uproar end at the turn's end (`rampageStep`, `uproarStep`).
	if (!*moves && rolling && m.effect == Effect::Rollout) {
		return fail(std::format("battle: battler {} kept from moving in Rollout's chain is not measured", who));
	}
	// Full paralysis or a hit on itself in confusion brings a hidden battler back, with one more pass, its lock gone with
	// Bide's bit (battle-doubles.md, Bounce and Dig; battle-moves-2.md, Fly); any other stop is not measured.
	if (!*moves && away && !turn.fullyParalysed[who] && !turn.hurtItself[who]) {
		return fail(std::format("battle: battler {} kept from coming back from Bounce, Dig or Dive is not measured", who));
	}
	if (!*moves && away) {
		comeBack(self);
		pass(state);  // its coming back
	}
	if (!*moves) {
		state.used[who] = 0;  // no move ran: the last move is cleared (battle-moves.md, Spite)
		state.furyCuts[who] = 0;  // and Fury Cutter's count (battle-moves-2.md, Fury Cutter)
		pass(state);  // the move's end still passes
		return {};
	}
	// An encored battler aims at a foe drawn as it moves (battle-moves.md, Encore).
	if (state.encored[who] != 0 && m.target == Target::Chosen) {
		choice.target = pickFoe(state, who);
	}
	// The PP comes off the first slot holding the move (battle-doubles.md, Double battles).
	const auto spent = static_cast<std::size_t>(std::find(self.moves.begin(), self.moves.end(), id) - self.moves.begin());
	// No PP on Bide's later turns or in Rollout's chain (battle-moves.md, Bide; Rollout).
	const bool biding = m.effect == Effect::Bide && (self.condition & kBideTurns) != 0;
	// No PP as Bounce comes down, or Dig or Dive comes up (battle-moves.md, Bounce; Dig).
	const bool comingBack = hides(m) && hiddenAway(self, data);
	const bool landing = comingBack || (chargesInSight(m) && (self.condition & kChargeLock) != 0);
	// A wild foe's Teleport ends the battle with its PP shown unspent (battle.md, Teleport).
	const bool fleeing = m.effect == Effect::Teleport && state.kind == Kind::Wild && who == 1;
	if (!biding && !rolling && !struggling && !landing && !fleeing && !called) {  // Struggle spends no PP (battle-moves.md, Struggle)
		if (self.pp[spent] == 0) {
			if (state.count != kDoubleCount) {
				return fail(std::format("battle: move {} chosen from slot {} while slot {} holds it without PP is not "
				                        "measured", id, choice.slot, spent));
			}
			state.used[who] = 0;
			pass(state);  // Spite took the last PP since the choice: the move does not run (battle-moves.md, Spite)
			return {};
		}
		auto extra = pressured(state, who, m, choice.target);
		if (!extra) {
			return std::unexpected(extra.error());
		}
		const unsigned cost = std::min<unsigned>(self.pp[spent], 1u + *extra);  // PP stops at 0
		self.pp[spent] = static_cast<std::uint8_t>(self.pp[spent] - cost);
	}
	noteUsed(state.usedMoves[who], id, m);
	const std::uint16_t previous = state.used[who];
	state.used[who] = id;
	const std::uint32_t times = self.counters & kAgainTimes;
	countAgain(self, heldBy(self, data.holds), id, previous);
	const Move used = sported(charged(reckless(hidden(m, self), self), self),
	                          sportsOn(std::span(state.battlers).first(state.count)));
	if (auto r = drawnToRod(state, who, used, speedOrder, choice); !r) {
		return r;
	}
	Context c{.state = state, .who = who, .choice = choice, .move = used, .data = data, .speedOrder = speedOrder,
	          .turn = turn, .biding = biding, .id = id,
	          .previous = previous};
	const std::size_t before = turn.actions.size();
	const std::array<Battler, 4> unmoved = state.battlers;
	turn.missed = {};
	turn.aimed[who] = false;
	Result<void> r;
	if (!struggling && noFoeLeft(state, who, m, choice.target)) {
		state.rng.next();
		pass(state);
	} else {
		r = struggling ? playStruggle(c) : play(c, m);
	}
	noteOutcomes(c, unmoved, std::span(turn.actions).subspan(std::min(before, turn.actions.size())));
	noteMirrored(state, turn, before, data);
	if (id == previous && std::ranges::contains(turn.missed, true)) {
		self.counters = (self.counters & ~kAgainTimes) | times;  // a miss does not count for a Metronome
	}
	if (turn.aimed[who]) {
		state.battlers[who].counters &= ~kAimed;  // a Micle Berry helped this move
	}
	noteAimed(state, who, used, id, std::span(turn.actions).subspan(std::min(before, turn.actions.size())), data);
	if (!struggling) {
		state.chosen[who] = choiceItem(heldBy(self, data.holds).effect) ? id : std::uint16_t{0};
	}
	state.battleLast = id;  // after the move: Copycat reads the one before it (battle-moves.md, Copycat)
	// Fury Cutter's count: one more after a hit, 0 after a miss, its own or another damaging move's; another move's
	// hit leaves it (battle-moves-2.md, Fury Cutter).
	const auto mine = std::span(turn.actions).subspan(std::min(before, turn.actions.size()));
	const bool hit = std::ranges::any_of(mine, [&](const Action &a) { return a.battler == who && a.hit; });
	if (m.effect == Effect::FuryCutter) {
		const int cuts = hit ? std::min(state.furyCuts[who] + 1, int{kFuryMost}) : 0;
		state.furyCuts[who] = static_cast<std::uint8_t>(cuts);
	} else if (m.power > 0 && !hit && std::ranges::any_of(mine, [&](const Action &a) { return a.battler == who; })) {
		state.furyCuts[who] = 0;
	}
	return r;
}

// Future Sight at a turn's end (battle-moves.md, Future Sight): each slot's countdown falls, and at 0 the
// move lands on whoever stands there: one accuracy draw for whoever is in the user's slot, down or not, then the
// stored damage, whatever the types. It misses a hidden battler. On a slot with nobody standing it is lost, with no
// draw.
Result<void> foreseenLanding(BattleState &s, const Data &data, Turn &turn) {
	std::uint8_t landed = 0;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if (s.foreseen[b] == 0) {
			continue;
		}
		Battler &foe = s.battlers[b];
		const std::uint8_t by = s.foreseenBy[b];
		if (--s.foreseen[b] != 0) {
			continue;
		}
		if (foe.hp == 0) {
			s.foreseeing[b % 2] = false;
			continue;
		}
		if (++landed > 1) {
			return fail("battle: two Future Sights landing at one turn's end are not measured");
		}
		s.foreseeing[b % 2] = false;
		if (turn.shielded[b]) {
			return fail("battle: Future Sight landing on a protected battler is not measured");
		}
		auto m = moveOf(data, s.foreseenMove[b]);
		if (!m) {
			return std::unexpected(m.error());
		}
		Action a{.battler = by, .slot = 0, .target = b, .move = s.foreseenMove[b]};
		a.foreseen = true;
		auto hit = hits(s.battlers[by], foe, **m, static_cast<std::uint16_t>(s.rng.next()), s.gravity != 0,
		                veiled(s, by, b), holdsOf(s.battlers[by], foe, data.holds));
		if (!hit) {
			return std::unexpected(hit.error());
		}
		const bool away = hiddenAway(foe, data);  // it misses (battle-moves-2.md, What misses a hidden battler)
		if (away && (foe.ability == raw(Ability::NoGuard) || s.battlers[by].ability == raw(Ability::NoGuard))) {
			return fail("battle: No Guard at a hidden battler is not measured");
		}
		a.hit = *hit && !away;
		if (a.hit && (foe.condition & kSubstitute) != 0) {
			a.decoy = hitSubstitute(s, b, s.foreseenDamage[b]);
		} else if (a.hit) {
			a.damage = std::min(s.foreseenDamage[b], foe.hp);
			foe.hp = static_cast<std::uint16_t>(foe.hp - a.damage);
		}
		turn.ends.push_back({.kind = Turn::EndStep::Kind::Foreseen, .battler = b, .hp = foe.hp,
							 .count = static_cast<std::uint8_t>(turn.actions.size())});
		turn.actions.push_back(a);
	}
	return {};
}

}  // namespace pt::sim::battle
