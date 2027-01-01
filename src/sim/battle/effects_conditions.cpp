// Move effects: the handlers of moves that change stats or set a lasting condition (battle-moves.md).

#include "sim/battle/effects_internal.h"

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

// Captivate's test at a foe it hit, before the stage changes (battle-moves.md, Captivate): the foe must be of
// the user's other gender.
Result<bool> captivates(const Context &c, const Battler &foe) {
	const Battler &self = c.state.battlers[c.who];
	return keptOff(self, foe, c.move, c.data.types, weatherAt(c.state)) == Outcome::Lands && attracted(self, foe, c.data);
}

// The stat moves with a test at each foe they hit; false: the move fails there.
using StatGate = Result<bool> (*)(const Context &, const Battler &foe);
constexpr std::array<std::pair<Effect, StatGate>, 1> kStatGates{{{Effect::Captivate, captivates}}};

Result<bool> passesGate(const Context &c, const Battler &foe) {
	for (const auto &[effect, gate] : kStatGates) {
		if (c.move.effect == effect) {
			return gate(c, foe);
		}
	}
	return true;
}

// A stat-stage move on the user, the chosen foe, or each standing foe in speed order (battle.md, Stat-stage moves;
// Double battles: stat-stage moves): an accuracy draw for each foe, a pass after each that lands, a pass after the
// move.
// The marks a stat-stage move leaves on its user, whether or not the stage moves (battle.md: Battlers; Minimize).
struct StatMark {
	Effect effect;
	std::uint32_t Battler::*word;
	std::uint32_t bit;
};
constexpr std::array<StatMark, 2> kStatMarks{{
	{Effect::DefenseCurl, &Battler::condition, kCurled},
	{Effect::Minimize, &Battler::moveEffects, kMinimized},
}};

Result<void> changeStats(Context &c, const StatChange change) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	for (const StatMark &mark : kStatMarks) {
		if (c.move.effect == mark.effect) {
			self.*mark.word |= mark.bit;
		}
	}
	std::array<std::uint8_t, 4> targets{};
	std::size_t count = 0;
	if (change.self) {
		targets[count++] = c.who;
	} else if (c.move.target == Target::Chosen) {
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
		bool misted = false;
		bool gated = false;  // the move's own test at the foe failed (Captivate), or a substitute stands before it
		if (!change.self && aloft(c, targets[i], c.move)) {
			if (unguarded(c, targets[i])) {
				return fail("battle: No Guard at a battler in the air or underground is not measured");
			}
			s.rng.next();  // in the air or underground: the accuracy draw, then a miss (battle-moves.md, Bounce)
			c.turn.missed[targets[i]] = true;
			a.hit = false;
		} else if (!change.self) {
			auto hit = aimHits(c, targets[i], c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			if (a.hit) {
				auto passed = passesGate(c, whose);
				if (!passed) {
					return std::unexpected(passed.error());
				}
				// A foe's drop on a side under Mist is kept, as by an ability, before the abilities are read: the
				// move still lands, with the same draws (battle-moves.md, Mist).
				// An ability that keeps the stage is read before the substitute (battle-moves-3.md, What a substitute keeps off).
				const bool kept = change.amount < 0 && keptByAbility(whose, change.stage);
				gated = !*passed || (!kept && behindSubstitute(s, c.who, targets[i]));
				misted = change.amount < 0 && s.mist[targets[i] % kSides] != 0;
			}
		}
		// Both stages at the limit: the move fails, with a miss's draws (battle.md: Calm Mind; Tickle).
		const std::uint8_t limit = change.amount > 0 ? kMaxStage : kMinStage;
		const bool failed = gated || (change.also != Hp && whose.stages[change.stage] == limit &&
		                              whose.stages[change.also] == limit);
		if (a.hit && !failed) {
			// Each stage on its own: one at the limit does not stop the other (battle.md, Stat-stage moves).
			a.outcome = misted ? Outcome::Misted : Outcome::Lands;
			for (const Stage st : {change.stage, change.also}) {
				if (st == Hp || misted) {
					continue;
				}
				// one kept by its ability: the move still lands, with the same draws after
				const bool kept = !change.self && change.amount < 0 && keptByAbility(whose, st);
				// Of two stages only a first that would fall is told to stay (battle-view.md, Stat changes).
				const bool told = change.also == Hp || (st == change.stage && change.amount < 0);
				if ((kept || !moveStage(s, a, targets[i], st, change.amount)) && told) {
					a.stages.push_back({kept ? StageNote::Kind::Kept : StageNote::Kind::Limit, targets[i], st, change.amount});
				}
			}
			pass(s);
		} else if (gated) {
			const Outcome kept = keptOff(s.battlers[c.who], whose, c.move, c.data.types, weatherAt(s));
			a.outcome = kept != Outcome::Lands ? kept : Outcome::Fails;
		} else if (a.hit) {
			a.stages.push_back({StageNote::Kind::BothLimit, targets[i], change.stage, change.amount});
		}
		c.turn.actions.push_back(a);
	}
	pass(s);
	return {};
}

Result<void> playStat(Context &c) {
	return changeStats(c, *statChange(c.move));
}

// Memento (battle-moves.md, Memento): the user's HP goes to 0 before the accuracy draw, then the target's
// Attack and Special Attack fall by two as a stat move's, failing with both at the limit; the user faints
// after, whether or not it lands.
Result<void> playMemento(Context &c) {
	c.state.battlers[c.who].hp = 0;
	if (auto r = changeStats(c, StatChange{Attack, kMementoDrop, false, SpAttack}); !r) {
		return r;
	}
	return spent(c);
}

// Bide (battle-moves.md, Bide): the lock, a turn of storing, then twice the damage taken at the last battler
// that dealt it, or a foe drawn when that one is down. No draw of its own; a pass on each turn as for a move
// that lands, and at the end.
Result<void> playBide(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = true;
	if (!c.biding) {
		self.condition |= kBideLock | kBideStart;
		s.stored[c.who] = 0;
		s.struckBy[c.who] = kNoBattler;
	} else if (((self.condition -= kBideTurn) & kBideTurns) != 0) {
		a.bides = Action::Bides::Stores;
	} else {
		a.bides = Action::Bides::Frees;
		self.condition &= ~kBideLock;
		if (s.stored[c.who] == 0 || s.struckBy[c.who] == kNoBattler) {
			a.hit = false;
		} else {
			const std::uint8_t target = aimAt(s, c.who, s.struckBy[c.who]);
			Battler &foe = s.battlers[target];
			if (foe.types[0] == Type::Ghost || foe.types[1] == Type::Ghost || !standing(s, target)) {
				return fail("battle: Bide's release at a Ghost type or with both foes down is not measured");
			}
			a.target = target;
			if (behindSubstitute(s, c.who, target)) {
				return fail("battle: Bide's release at a substitute is not measured");
			}
			a.damage = taken(c, target, 2u * s.stored[c.who]);
			if (a.damage == foe.hp && s.count == 4) {
				return fail("battle: a faint from Bide in a double battle is not measured");
			}
			strike(c, target, a.damage);
			if (auto r = answered(c, target, a); !r) {
				return r;
			}
		}
	}
	if (a.hit) {
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Lock-On: no draw (its accuracy is 0), the lock on the target, a pass and one at the end (battle-moves.md,
// Lock-On).
Result<void> playLock(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = true;
	c.state.locked[target] = kLockTurns;
	c.state.lockedBy[target] = c.who;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Foresight: no draw and no failure; the target is identified, so the chart's rows after its mark are skipped
// against it. A pass for its message and one at the end (battle-moves-2.md, Foresight).
Result<void> playForesight(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = true;
	c.state.battlers[target].condition |= kIdentified;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Miracle Eye: no draw and no failure, a second use too; the target's move-effect word is marked. A pass for its
// message and one at the end, as Foresight's (battle-moves-2.md, Miracle Eye).
Result<void> playMiracleEye(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = true;
	c.state.battlers[target].moveEffects |= kMiracleEyed;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Magic Coat: no draw; it fails when its user is the last to act this turn, else marks the user for the rest of the
// turn, with a pass. A pass at the end (battle-moves-2.md, Magic Coat).
Result<void> playMagicCoat(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = c.turn.left[c.who] > 1;
	if (a.hit) {
		c.turn.coated[c.who] = true;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Yawn (battle-moves.md, Yawn): no draw; it fails at a target with a status or already drowsy, else the target
// is drowsy, with a pass, and falls asleep at the end of the next turn. A pass at the end. Insomnia and Vital
// Spirit keep it off, and Leaf Guard in sun. Safeguard and an uproar are refused.
Result<void> playYawn(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	if (s.safeguard[target % kSides] != 0 ||
	    std::ranges::any_of(s.battlers, [](const Battler &x) { return (x.condition & kUproarTurns) != 0; })) {
		return fail("battle: Yawn at Safeguard or in an uproar is not measured");
	}
	Action a = actionOf(c, target);
	a.outcome = keptOff(s.battlers[c.who], foe, c.move, c.data.types, weatherAt(s));
	if (a.outcome != Outcome::Lands) {
		showAbility(s, target);
	}
	a.hit = a.outcome == Outcome::Lands && foe.status == 0 && (foe.moveEffects & kDrowsy) == 0;
	if (a.hit) {
		foe.moveEffects |= kDrowsyStart;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Perish Song (battle-moves.md, Perish Song): no draw. Every standing battler, the user too, without a count or
// Soundproof gets one of 3 and the mark; with none, it fails. Then the pass when it takes and one at the end, as
// Yawn. The user with Mold Breaker beside Soundproof is refused.
Result<void> playPerishSong(Context &c) {
	BattleState &s = c.state;
	Action a = actionOf(c, c.who);
	for (std::size_t b = 0; b < std::min<std::size_t>(s.count, s.perish.size()); ++b) {
		Battler &x = s.battlers[b];
		if (x.ability == Ability::Soundproof && s.battlers[c.who].ability == Ability::MoldBreaker) {
			return fail("battle: Perish Song by Mold Breaker at Soundproof is not measured");
		}
		if (x.hp == 0 || (x.moveEffects & kPerishing) != 0 || x.ability == Ability::Soundproof) {
			continue;
		}
		x.moveEffects |= kPerishing;
		s.perish[b] = kPerishStart;
		a.hit = true;
	}
	if (a.hit) {
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Mean Look: no draw; the target is held, so it cannot run or switch; it fails at a target already held (battle.md,
// Mean Look).
Result<void> playMeanLook(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Battler &foe = c.state.battlers[target];
	Action a = actionOf(c, target);
	a.hit = (foe.condition & kHeld) == 0;
	if (a.hit) {
		foe.condition |= kHeld;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Future Sight at its use (battle-moves.md, Future Sight): while one is due on the target's slot it fails
// after an accuracy draw; else one draw, the random factor, gives the damage it will deal, and the slot's
// countdown starts.
Result<void> playFutureSight(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Action a = actionOf(c, target);
	a.hit = s.foreseen[target] == 0;
	if (!a.hit) {
		(void)s.rng.next();  // the accuracy draw; it fails either way
	} else {
		if (screenedAt(s, target, c.move) != Screened::None) {
			return fail("battle: Future Sight at a side with a screen is not measured");
		}
		auto d = foreseenDamage(s.battlers[c.who], s.battlers[target], c.move, randomFactor(s));
		if (!d) {
			return std::unexpected(d.error());
		}
		s.foreseen[target] = kForeseeTurns;
		s.foreseenBy[target] = c.who;
		s.foreseenMove[target] = a.move;
		s.foreseenDamage[target] = *d;
		s.foreseeing[target % 2] = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Imprison (battle-moves.md, Imprison): no draw. Both foes take a mark whether it works or not; it fails when
// the user has Imprison's mark already, or when no battler on the other side knows one of the user's moves.
Result<void> playImprison(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const auto sharesMove = [&](const Battler &foe) {
		return std::ranges::any_of(foe.moves, [&](std::uint16_t m) {
			return m != 0 && std::ranges::find(self.moves, m) != self.moves.end();
		});
	};
	bool shared = false;
	for (std::size_t b = (c.who + 1u) % 2; b < s.count; b += 2) {
		s.battlers[b].moveEffects |= kImprisonSeen;
		shared = shared || sharesMove(s.battlers[b]);
	}
	Action a = actionOf(c, c.who);
	a.hit = (self.moveEffects & kImprisoning) == 0 && shared;
	if (a.hit) {
		self.moveEffects |= kImprisoning;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}


// The foe a move without a chosen target strikes (battle-moves.md, Metronome): the other side's Follow Me
// user while it stands; else with both foes standing one draw, whose low bit picks the foe; else the standing
// one.
std::uint8_t pickFoe(BattleState &s, std::uint8_t who) {
	const std::uint8_t follow = s.followed[(who + 1u) % kSides];
	if (follow != kNoBattler && standing(s, follow)) {
		return follow;
	}
	const auto foes = foesOf(who);
	if (standing(s, foes[0]) && standing(s, foes[1])) {
		return foes[(s.rng.next() & 1) ^ 1u];
	}
	return standing(s, foes[0]) ? foes[0] : foes[1];
}

// Uproar (battle-moves.md, Uproar): the foe drawn as it starts, as `pickFoe`, then plain damage at it; its
// first hit's chance sets the uproar's turns (`secondary`). Beside Follow Me, and a later miss, it is
// refused.
Result<void> playUproar(Context &c) {
	BattleState &s = c.state;
	if (s.followed[(c.who + 1u) % kSides] != kNoBattler) {
		return fail("battle: Uproar beside Follow Me is not measured");
	}
	const std::uint8_t foe = s.count == kDoubleCount ? c.choice.target : pickFoe(s, c.who);  // drawn in `act`
	const bool started = (s.battlers[c.who].condition & kUproarTurns) != 0;
	Move aimedMove = c.move;
	aimedMove.target = raw(Target::Chosen);
	Context aimed{.state = s, .who = c.who, .choice = {c.choice.slot, foe}, .move = aimedMove, .data = c.data,
	              .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	              .previous = c.previous};
	if (auto done = playDamage(aimed); !done) {
		return done;
	}
	if (started && !c.turn.actions.back().hit) {
		return fail("battle: Uproar missing during the uproar is not measured");
	}
	return {};
}

// Petal Dance (battle-moves.md, Petal Dance): plain damage at the one foe of a single battle, or in a double battle at
// a foe drawn each turn as Uproar's is; its first hit's chance sets the turns (`secondary`).
Result<void> playRampage(Context &c) {
	BattleState &s = c.state;
	if (s.count == kDoubleCount && s.followed[(c.who + 1u) % kSides] != kNoBattler) {
		return fail("battle: Petal Dance beside Follow Me is not measured");
	}
	Move aimedMove = c.move;
	aimedMove.target = raw(Target::Chosen);
	const auto foe = s.count == kDoubleCount ? c.choice.target : static_cast<std::uint8_t>(c.who ^ 1);  // `act` drew it
	Context aimed{.state = c.state, .who = c.who, .choice = {c.choice.slot, foe}, .move = aimedMove,
	              .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	              .previous = c.previous};
	return playDamage(aimed);
}

// Metronome (battle-moves.md, Metronome): one draw a pick, move (value mod 467) + 1, again while the user
// knows it or it is on the ROM's list; then the called move plays as if chosen, at a foe it picks when it
// takes one.
Result<void> playMetronome(Context &c) {
	BattleState &s = c.state;
	const Battler &self = s.battlers[c.who];
	std::uint16_t called = 0;
	for (std::uint32_t tries = 0; called == 0; ++tries) {
		if (tries == kMetronomeTries) {
			return fail("battle: Metronome found no move to call");
		}
		const auto pick = static_cast<std::uint16_t>(s.rng.next() % kMetronomeSpan + 1);
		const bool known = std::ranges::find(self.moves, pick) != self.moves.end();
		const bool barred = std::ranges::find(c.data.uncallable, pick) != c.data.uncallable.end();
		// Gravity bars a pick as it bars a move (battle-moves.md, Metronome).
		const bool held = s.gravity != 0 && std::ranges::contains(kGrounded, pick);
		called = known || barred || held ? 0 : pick;
	}
	if (auto p = played(called, c.data); !p) {
		return fail(std::format("battle: Metronome called move {}, which is not played: {}", called, p.error().message));
	}
	const Move &m = c.data.moves[called];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]), sportsOn(std::span(s.battlers).first(s.count)));
	std::uint8_t target = c.choice.target;
	if (m.target == Target::Chosen) {
		target = pickFoe(s, c.who);
	}
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = called};
	return playCalled(calledContext, m);
}


// Stockpile (battle-moves.md, Stockpile, Spit Up and Swallow): at a count of 3 it fails; else the count rises
// with a pass, and Defense and Sp. Def each rise a stage where not at the limit, with no pass, the stages it
// added counted.
Result<void> playStockpile(Context &c) {
	BattleState &s = c.state;
	Action a = actionOf(c, c.who);
	a.hit = s.stockpile[c.who] < kStockpileMost;
	if (a.hit) {
		a.told = ++s.stockpile[c.who];
		pass(s);
		for (const auto &[stat, added] : {std::pair{Defence, &s.piledDefence[c.who]},
		                                  std::pair{SpDefence, &s.piledSpDefence[c.who]}}) {
			*added = static_cast<std::uint8_t>(*added + (moveStage(s, a, c.who, stat, 1) ? 1 : 0));
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// The count goes and the stages it added come off, each at least 0 (battle-moves.md, Stockpile, Spit Up and
// Swallow).
void unpile(BattleState &s, std::uint8_t who) {
	Battler &self = s.battlers[who];
	self.stages[Defence] = static_cast<std::uint8_t>(std::max(self.stages[Defence] - s.piledDefence[who], 0));
	self.stages[SpDefence] = static_cast<std::uint8_t>(std::max(self.stages[SpDefence] - s.piledSpDefence[who], 0));
	s.stockpile[who] = s.piledDefence[who] = s.piledSpDefence[who] = 0;
}

// Spit Up: at a count of 0 it fails after the accuracy draw; else 100 power for each count, the count and its stages
// gone before the hit.
Result<void> playSpitUp(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t count = s.stockpile[c.who];
	if (count == 0) {
		return playFailed(c);
	}
	unpile(s, c.who);
	Move spat = c.move;
	spat.power = static_cast<std::uint16_t>(kSpitPower * count);
	Context spatContext{.state = s, .who = c.who, .choice = c.choice, .move = spat, .data = c.data,
	                    .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                    .previous = c.previous};
	return playDamage(spatContext);
}

// Swallow: at a count of 0 it fails; else the count and its stages go, and it heals the maximum HP shifted right by
// 3 less the count (at least 1), failing at full HP.
Result<void> playSwallow(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const std::uint8_t count = s.stockpile[c.who];
	Action a = actionOf(c, c.who);
	a.hit = count != 0;
	if (a.hit) {
		unpile(s, c.who);
		const auto heal = static_cast<std::uint16_t>(std::max(self.maxHp >> (kStockpileMost - count), 1));
		a.hit = self.hp < self.maxHp;
		if (a.hit) {
			a.drained = healed(self, heal);
			pass(s);
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

}  // namespace pt::sim::battle
