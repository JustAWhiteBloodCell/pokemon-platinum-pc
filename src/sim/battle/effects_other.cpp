// Move effects: the handlers of two-turn, healing, protecting and other moves (battle-moves.md).

#include "sim/battle/effects_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

// Abilities Role Play fails at, and those whose taking is not measured (battle-moves.md, Role Play).
constexpr std::array kUncopied{Ability::WonderGuard, Ability::Multitype};
constexpr std::array kCopyUnmeasured{Ability::Truant, Ability::SlowStart, Ability::Trace, Ability::Forecast};

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// The two-turn moves, and the effect each strikes with on its second turn (battle-moves.md, Bounce; Dig).
struct TwoTurn {
	Effect effect, strike;
	std::uint32_t mark;  // in the move-effect word between the turns
};
constexpr std::array<TwoTurn, 5> kTwoTurnStrikes{{
	{Effect::Bounce, Effect::ParalysisChance, kInAir},
	{Effect::Fly, Effect::PlainDamage, kInAir},  // battle-moves-2.md, Fly
	{Effect::Dig, Effect::PlainDamage, kUnderground},
	{Effect::Dive, Effect::PlainDamage, kUnderwater},
	{Effect::ShadowForce, Effect::PlainDamage, kVanished},  // battle-moves-2.md, Shadow Force
}};

bool hides(const Move &m) {
	return std::ranges::contains(kTwoTurnStrikes, static_cast<Effect>(m.effect), &TwoTurn::effect);
}

// Whether `b` is between the turns of a move that hides it.
bool hiddenAway(const Battler &b, const Data &data) {
	return airborne(b, data) || underground(b, data) || underwater(b, data) || vanished(b, data);
}

// Bounce and Dig (battle-moves.md, Bounce; Dig): on the first turn the user goes up or underground, with two
// passes, and the move is locked; on the second it comes back and strikes, Bounce as a move with a chance to
// paralyse, the others as a plain hit. Shadow Force passes a protection by its flags, and lifts it when it hits
// (battle-moves-2.md, Shadow Force).
Result<void> playBounce(Context &c) {
	Battler &self = c.state.battlers[c.who];
	const auto *row = std::ranges::find(kTwoTurnStrikes, static_cast<Effect>(c.move.effect), &TwoTurn::effect);
	if (row == kTwoTurnStrikes.end()) {
		return fail(std::format("battle: no two-turn strike for effect {}", c.move.effect));
	}
	if (!hiddenAway(self, c.data)) {
		const auto knows = [&](Effect e) {
			return std::ranges::any_of(self.moves, [&](std::uint16_t id) { return id < c.data.moves.size() && c.data.moves[id].effect == e; });
		};
		if (row->mark == kInAir && knows(Effect::Fly) && knows(Effect::Bounce)) {
			return fail("battle: Fly or Bounce by a battler that knows both is not measured");
		}
		self.condition |= kChargeLock;
		self.moveEffects |= row->mark;
		Action a = actionOf(c, c.who);
		c.turn.actions.push_back(a);
		pass(c.state);  // its going up, and the move's end
		pass(c.state);
		return {};
	}
	if (c.state.count == kDoubleCount && !standing(c.state, c.choice.target)) {
		return fail("battle: Bounce or Dig coming back at a fallen target in a double battle is not measured");
	}
	self.condition &= ~kChargeLock;
	self.moveEffects &= ~row->mark;
	Move strike = c.move;
	strike.effect = raw(row->strike);
	Context down{.state = c.state, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	             .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	             .previous = c.previous};
	if (auto r = hitOne(down, aimAt(c.state, c.who, c.choice.target)); !r) {
		return r;
	}
	const std::uint8_t target = c.turn.actions.back().target;
	if (!c.turn.actions.back().hit || unhurt(strike, c.state.battlers[target], c.data.types)) {
		pass(c.state);  // a miss as it comes back, or a target its type cannot touch, passes once more
	} else if (row->effect == Effect::ShadowForce) {
		c.turn.shielded[target] = false;
	}
	pass(c.state);
	return {};
}

// SolarBeam (battle-moves.md, SolarBeam): in sun it strikes at once; else on the first turn it charges, with
// two passes and no draw, and the move is locked; on the second it strikes as a plain hit, with a pass at the
// end. Rain, sand or hail, where its damage is halved, and a double battle are refused.
Result<void> playSolarBeam(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (s.weather != Weather::None && s.weather != Weather::Sun) {
		return fail("battle: SolarBeam in rain, sand or hail is not measured");
	}
	const bool charged = (self.condition & kChargeLock) != 0;
	if (!charged && s.weather != Weather::Sun) {
		self.condition |= kChargeLock;
		c.turn.actions.push_back(actionOf(c, c.who));
		pass(s);  // its charge, and the move's end
		pass(s);
		return {};
	}
	self.condition &= ~kChargeLock;
	Move strike = c.move;
	strike.effect = raw(Effect::PlainDamage);
	Context beam{.state = s, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	             .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	             .previous = c.previous};
	if (auto r = hitOne(beam, aimAt(s, c.who, c.choice.target)); !r) {
		return r;
	}
	pass(s);
	return {};
}

// Last Resort (battle-moves.md, Last Resort): with two moves or more, all but one of them used since the user
// came in (itself not counted), a plain hit; else it fails after the accuracy draw, as a move that fails.
Result<void> playLastResort(Context &c) {
	if (lastResortReady(c.state.battlers[c.who], usedCount(c.state.usedMoves[c.who]))) {
		return playDamage(c);
	}
	return playFailed(c);
}

// Roost (battle-moves.md, Roost): no draw; the user heals half its maximum HP, at least 1, a pass if it heals
// and one at the end; it fails at full HP. After a heal its Flying type is gone until the step ends: the other
// type stands alone, and a battler of Flying alone has no type.
Result<void> playRoost(Context &c) {
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = self.hp < self.maxHp;
	if (a.hit) {
		const std::uint32_t heal = std::max<std::uint32_t>(self.maxHp / kSunlessHealShare, 1u);
		self.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(self.hp + heal, self.maxHp));
		std::optional<std::array<std::uint8_t, 2>> &kept = c.state.roosted[c.who];
		if (!kept && std::ranges::contains(self.types, raw(Type::Flying))) {
			kept = self.types;
			for (std::size_t i = 0; i < self.types.size(); ++i) {
				const std::uint8_t other = (*kept)[1 - i];
				if (self.types[i] == raw(Type::Flying)) {
					self.types[i] = other == raw(Type::Flying) ? raw(Type::Typeless) : other;
				}
			}
		}
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Acupressure (battle-moves.md, Acupressure): at the user, or its partner where chosen and standing. The
// stages below +6, Attack to evasion in order, are listed; with none it fails with no draw. Else one draw
// picks one, which rises 2 (at most to +6), with a pass. A pass at the end.
Result<void> playAcupressure(Context &c) {
	BattleState &s = c.state;
	const auto partner = static_cast<std::uint8_t>(c.who ^ 2u);
	const bool atPartner = s.count == kDoubleCount && c.choice.target == partner && standing(s, partner);
	const std::uint8_t target = atPartner ? partner : c.who;
	Battler &whose = s.battlers[target];
	std::array<Stage, 7> open{};
	std::size_t count = 0;
	for (const Stage st : {Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion}) {
		if (whose.stages[st] < kMaxStage) {
			open[count++] = st;
		}
	}
	Action a = actionOf(c, target);
	a.hit = count != 0;
	if (a.hit) {
		std::uint8_t &stage = whose.stages[open[s.rng.next() % count]];
		stage = static_cast<std::uint8_t>(std::min<int>(stage + kAcupressureRise, kMaxStage));
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Refresh (battle-moves.md, Refresh): no draw; with the user poisoned, badly poisoned, burned or paralysed it
// clears the status word, with a pass, and fails otherwise, asleep or frozen too. A pass at the end.
Result<void> playRefresh(Context &c) {
	Battler &self = c.state.battlers[c.who];
	constexpr std::uint32_t kCured = kPoisoned | kBadlyPoisoned | kBurned | kParalysed;
	Action a = actionOf(c, c.who);
	a.hit = (self.status & kCured) != 0;
	if (a.hit) {
		self.status = 0;  // the whole word, the Toxic counter with it
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Embargo (battle-moves.md, Embargo): the accuracy draw; it fails at a target already under it or with
// Multitype; else five turns. No draw of its own.
Result<void> playEmbargo(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && (foe.counters & kEmbargoTurns) == 0 && foe.ability != Ability::Multitype;
	if (a.hit) {
		foe.moveEffects |= kEmbargoed;
		foe.counters |= kEmbargoStart;
		a.inflicted = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Pain Split (battle-moves.md, Pain Split): no draw; unless a protection stops it, the user and the target
// each get the average of their HP, rounded down, with a pass; then a pass, hit or not.
Result<void> playPainSplit(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	Action a = actionOf(c, target);
	a.hit = !shielded(c, target, c.move);  // accuracy 0: no accuracy draw
	if (a.hit) {
		const auto average = static_cast<std::uint16_t>((self.hp + foe.hp) / 2);
		self.hp = std::min(average, self.maxHp);
		foe.hp = std::min(average, foe.maxHp);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Substitute (battle-moves.md, Substitute): no draw; it fails with one up, or with HP no more than the cost, a
// quarter of the maximum (at least 1); else the user pays it and the substitute has it as its HP.
Result<void> playSubstitute(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if ((self.condition & kTrapTurns) != 0) {
		return fail("battle: Substitute by a battler in a hold is not measured");
	}
	constexpr std::uint16_t kSubstituteShare = 4;
	const auto cost = static_cast<std::uint16_t>(std::max(self.maxHp / kSubstituteShare, 1));
	Action a = actionOf(c, c.who);
	a.hit = (self.condition & kSubstitute) == 0 && self.hp > cost;
	if (a.hit) {
		self.hp = static_cast<std::uint16_t>(self.hp - cost);
		self.condition |= kSubstitute;
		s.substitute[c.who] = cost;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

bool behindSubstitute(const BattleState &s, std::uint8_t who, std::uint8_t target) {
	return target != who && target < s.count && (s.battlers[target].condition & kSubstitute) != 0;
}

// Fling with no held item (battle-moves.md, Fling): it fails after the accuracy draw, as Feint does. The
// engine refuses a battler holding an item it does not play, so Fling never has one to throw.
Result<void> playFling(Context &c) {
	if (c.state.battlers[c.who].item != 0) {
		return fail("battle: Fling with a held item is not measured");
	}
	return playFailed(c);
}

// Recycle (battle-moves.md, Recycle): no draw; it fails while the user holds an item or has used none up;
// else the item it used up comes back, with a pass, and the record is cleared. A pass at the end.
Result<void> playRecycle(Context &c) {
	Battler &self = c.state.battlers[c.who];
	std::uint16_t &used = c.state.usedItem[c.who];
	Action a = actionOf(c, c.who);
	a.hit = self.item == 0 && used != 0;
	if (a.hit) {
		self.item = used;
		used = 0;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// A move with no accuracy to draw for that misses a hidden battler, with the pass at the end (battle-moves-2.md, What
// misses a hidden battler).
Result<void> playMissed(Context &c) {
	Action a = actionOf(c, aimAt(c.state, c.who, c.choice.target));
	a.hit = false;
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// A move that fails after the accuracy draw, with the pass at the end (battle-moves-2.md, Feint).
Result<void> playFailed(Context &c) {
	(void)c.state.rng.next();  // the accuracy draw; it fails either way
	return playMissed(c);
}

// Feint works only at a target that protected itself this turn: it lifts the protection, then deals plain damage;
// elsewhere it fails (battle-moves-2.md, Feint).
Result<void> playFeint(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (!c.turn.shielded[target]) {
		return playFailed(c);
	}
	c.turn.shielded[target] = false;
	return playDamage(c);
}

// Protect and Detect (battle-moves.md, Protect and Detect): the counter is cleared unless the user's last
// move was one of the chain; then one 16-bit draw, which must not pass the counter's top, and the user must
// not be the last to act.
// Success marks the user for the turn and counts up, with a pass; failure clears the counter. A pass at the end.
Result<void> playProtect(Context &c) {
	BattleState &s = c.state;
	std::uint8_t &uses = s.protects[c.who];
	if (!std::ranges::contains(kProtectChain, static_cast<MoveId>(c.previous))) {
		uses = 0;
	}
	if (c.turn.left[c.who] == 0) {
		return fail("battle: Protect outside a turn of moves is not measured");
	}
	const auto draw = static_cast<std::uint16_t>(s.rng.next());
	Action a = actionOf(c, c.who);
	a.hit = draw <= kProtectOdds[uses] && c.turn.left[c.who] > 1;
	if (a.hit) {
		(c.move.effect == Effect::Endure ? c.turn.endured : c.turn.shielded)[c.who] = true;
		uses = static_cast<std::uint8_t>(std::min<std::size_t>(uses + 1u, kProtectOdds.size() - 1));
		pass(s);
	} else {
		uses = 0;
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Curse's stages for a user that is not a Ghost, in the game's order; each at its limit stays
// (battle-moves.md, Curse).
constexpr std::array<std::pair<Stage, std::int8_t>, 3> kCurseStages{{{Speed, -1}, {Attack, 1}, {Defence, 1}}};

// Curse (battle-moves.md, Curse), no accuracy draw. A Ghost user pays half its maximum HP to curse the
// target, which fails at a target already cursed or protected; any other user's stages change, with no
// failure. A pass if it takes, and one at the end.
Result<void> playCurse(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (!ghostly(self)) {
		Action a = actionOf(c, c.who);
		a.hit = true;
		for (const auto &[stage, by] : kCurseStages) {
			std::uint8_t &at = self.stages[stage];
			at = static_cast<std::uint8_t>(std::clamp<int>(at + by, kMinStage, kMaxStage));
		}
		pass(s);
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	a.hit = !c.turn.shielded[target] && (foe.condition & kCursed) == 0;
	if (a.hit) {
		const auto cost = static_cast<std::uint16_t>(std::max(self.maxHp / kCurseCostShare, 1));
		if (cost >= self.hp) {
			return fail("battle: a Ghost's Curse that knocks out its user is not measured");
		}
		foe.condition |= kCursed;
		self.hp = static_cast<std::uint16_t>(self.hp - cost);
		a.recoiled = cost;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Spite (battle-moves.md, Spite): after the accuracy draw, the target's last move, in the first slot that
// holds it, loses 4 PP or what it has left; it fails when the target has no last move, no longer holds it, or
// has no PP left for it.
// A pass if it takes, and one at the end.
Result<void> playSpite(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint16_t last = s.used[target];
	const auto slot = static_cast<std::size_t>(std::ranges::find(foe.moves, last) - foe.moves.begin());
	a.hit = *hit && last != 0 && slot < foe.moves.size() && foe.pp[slot] != 0;
	if (a.hit) {
		foe.pp[slot] = static_cast<std::uint8_t>(foe.pp[slot] - std::min(foe.pp[slot], kSpitePp));
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Taunt (battle-moves.md, Taunt): after the accuracy draw it fails at a target already taunted; else one draw
// sets the target's turns, 3 to 5, with a pass. A pass at the end.
Result<void> playTaunt(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && s.taunted[target] == 0;
	if (a.hit) {
		s.taunted[target] = static_cast<std::uint8_t>(kTauntLeast + s.rng.next() % kTauntSpread);
		a.inflicted = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Torment (battle-moves.md, Torment): after the accuracy draw it fails at a target already tormented; else the
// target is marked, with no draw of its own. A pass at the end.
Result<void> playTorment(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && (s.battlers[target].condition & kTormented) == 0;
	if (a.hit) {
		s.battlers[target].condition |= kTormented;
		a.inflicted = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Attract (battle-moves.md, Attract): the accuracy draw; a target of the user's other gender, not already
// infatuated, is infatuated with the user. No draw of its own.
Result<void> playAttract(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	if (foe.ability == raw(Ability::Oblivious)) {
		return fail("battle: Attract at Oblivious is not measured");
	}
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && (foe.condition & kInfatuation) == 0 && attracted(s.battlers[c.who], foe, c.data);
	if (a.hit) {
		foe.condition |= kInfatuatedBy << c.who;
		a.inflicted = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Destiny Bond (battle-moves.md, Destiny Bond): the user is bonded, with no draw of its own and no failure, and a
// pass for the bond as for a status that lands; the bond acts in fainted() and ends at the user's next action
// (beforeMove).
Result<void> playDestinyBond(Context &c) {
	BattleState &s = c.state;
	s.battlers[c.who].condition |= kDestinyBond;
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(s);
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Sucker Punch (battle-moves.md, Sucker Punch): damage when its target has yet to use a move with power this
// turn; else it fails after the accuracy draw, as Feint does.
Result<void> playSuckerPunch(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (c.state.battlers[target].ability == raw(Ability::Truant)) {
		return fail("battle: Sucker Punch at a Truant battler is not measured");
	}
	const std::uint16_t coming = c.turn.pending[target];
	if (coming != 0 && coming < c.data.moves.size() && c.data.moves[coming].power > 0) {
		return playDamage(c);
	}
	return playFailed(c);
}

// A recharge move (battle-moves.md, Recharge): plain damage; a hit that lands marks the user, a miss or no
// effect does not.
Result<void> playRecharge(Context &c) {
	const std::size_t before = c.turn.actions.size();
	if (auto r = playDamage(c); !r) {
		return r;
	}
	const bool landed = std::any_of(c.turn.actions.begin() + static_cast<std::ptrdiff_t>(before), c.turn.actions.end(),
	                                [&](const Action &a) { return a.battler == c.who && a.hit && a.damage > 0; });
	if (landed) {
		c.state.battlers[c.who].condition |= kRecharging;
	}
	return {};
}

// Swagger (battle-moves.md, Swagger): after the accuracy draw, the target's Attack two stages up unless at
// the top, then confusion unless confused; it fails at the top and confused.
Result<void> playSwagger(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const bool top = foe.stages[Attack] == kMaxStage, confused = (foe.condition & kConfusionTurns) != 0;
	a.hit = *hit && !(top && confused);
	if (a.hit) {
		if (!top) {
			foe.stages[Attack] = static_cast<std::uint8_t>(std::min<int>(foe.stages[Attack] + kSwaggerStages, kMaxStage));
		}
		if (!confused && !guarded(s, target)) {
			if (auto r = confuseTarget(s.rng, foe); !r) {
				return std::unexpected(r.error());
			}
			a.inflicted = a.confusedTarget = true;
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Gravity (battle-moves.md, Gravity): no draw; five turns, failing while they run. Gravity beside a battler
// under Magnet Rise is refused: what it clears is not measured.
Result<void> playGravity(Context &c) {
	BattleState &s = c.state;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if ((s.battlers[b].moveEffects & kMagnetRisen) != 0 || hiddenAway(s.battlers[b], c.data)) {
			return fail("battle: Gravity beside Magnet Rise or a battler in the air or underground is not measured");
		}
	}
	Action a = actionOf(c, c.who);
	a.hit = s.gravity == 0;
	if (a.hit) {
		s.gravity = kGravityTurns;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Mimic (battle-moves.md, Mimic): no draw and only the pass at the end; the target's last used move takes
// Mimic's slot for the battle, with at most 5 PP.
// It fails with no last move, one the user knows, or one on the list. Single battles, whose party keeps only the PP,
// are refused.
Result<void> playMimic(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const std::uint16_t copied = s.used[target];
	Action a = actionOf(c, target);
	const auto slot = static_cast<std::size_t>(std::ranges::find(self.moves, c.id) - self.moves.begin());
	a.hit = copied != 0 && copied < c.data.moves.size() && slot < self.moves.size() &&
	        !std::ranges::contains(kUnmimicable, copied) && !std::ranges::contains(self.moves, copied);
	if (a.hit) {
		self.moves[slot] = copied;
		self.pp[slot] = std::min(c.data.moves[copied].pp, kMimicPp);
		self.counters |= kMimickedFirst << slot;
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Sketch (battle-moves.md, Sketch): no draw; the target's last used move takes Sketch's slot for good, with
// the move's full PP and a pass, and the pass at the end. It fails with no last move, one the user knows,
// or Struggle, Sketch or Chatter. The player's, whose party keeps it after the battle, is not measured.
Result<void> playSketch(Context &c) {
	BattleState &s = c.state;
	if (c.who % 2 == 0) {
		return fail("battle: Sketch by the player's side is not measured");
	}
	Battler &self = s.battlers[c.who];
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const std::uint16_t copied = s.used[target];
	Action a = actionOf(c, target);
	const auto slot = static_cast<std::size_t>(std::ranges::find(self.moves, c.id) - self.moves.begin());
	a.hit = copied != 0 && copied < c.data.moves.size() && slot < self.moves.size() &&
	        !std::ranges::contains(kUnsketchable, copied) && !std::ranges::contains(self.moves, copied);
	if (a.hit) {
		self.moves[slot] = copied;
		self.pp[slot] = c.data.moves[copied].pp;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Splash (battle.md, Splash): nothing happens; no draw, a pass as for a move that takes, and the pass at the end.
Result<void> playSplash(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Charge (battle-moves.md, Charge): no draw and no failure; the mark and its two turns, again at each use,
// then sp. def +1 with a pass, none at the limit, and the pass at the end.
Result<void> playCharge(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	self.moveEffects |= kCharged;
	s.charged[c.who] = kChargeTurns;
	Action a = actionOf(c, c.who);
	a.hit = true;
	if (std::uint8_t &stage = self.stages[SpDefence]; stage != kMaxStage) {
		++stage;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Encore (battle-moves.md, Encore): after the accuracy draw it fails at a target already encored, one that
// has not moved, or whose last move is gone, out of PP or of a barred effect; else one draw sets its count,
// with a pass.
Result<void> playEncore(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint16_t last = s.used[target];
	const auto slot = static_cast<std::uint8_t>(std::ranges::find(foe.moves, last) - foe.moves.begin());
	const bool barred = last >= c.data.moves.size() || std::ranges::any_of(kEncoreBarred, [&](MoveId id) {
		return raw(id) < c.data.moves.size() && c.data.moves[raw(id)].effect == c.data.moves[last].effect;
	});
	a.hit = *hit && s.encored[target] == 0 && last != 0 && slot < foe.moves.size() && foe.pp[slot] != 0 && !barred;
	if (a.hit) {
		s.encored[target] = last;
		s.encoreSlot[target] = slot;
		s.encoreLeft[target] = static_cast<std::uint8_t>(kEncoreLeast + s.rng.next() % kEncoreSpread);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Disable (battle-moves.md, Disable): after the accuracy draw it fails at a target with a move already
// disabled, or whose last move is none, gone or out of PP; else one draw sets the count, 3 to 6, with a pass.
// A pass at the end.
Result<void> playDisable(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint16_t last = s.used[target];
	const auto slot = static_cast<std::size_t>(std::ranges::find(foe.moves, last) - foe.moves.begin());
	a.hit = *hit && s.disabled[target] == 0 && last != 0 && slot < foe.moves.size() && foe.pp[slot] != 0;
	if (a.hit) {
		s.disabled[target] = last;
		s.disableLeft[target] = static_cast<std::uint8_t>(kDisableLeast + s.rng.next() % kDisableSpread);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Helping Hand (battle-moves.md, Helping Hand): no draw; it fails outside a double battle, at a partner down
// or that has had its turn, or when the user or the partner is already helped. Else the partner is helped
// this turn, with a pass. A pass at the end.
Result<void> playHelpingHand(Context &c) {
	BattleState &s = c.state;
	const auto partner = static_cast<std::uint8_t>(c.who ^ 2u);
	Action a = actionOf(c, partner);
	a.hit = s.count == kDoubleCount && standing(s, partner) && c.turn.pending[partner] != 0 &&
	        !c.turn.helped[c.who] && !c.turn.helped[partner];
	if (a.hit) {
		c.turn.helped[partner] = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Worry Seed (battle-moves-2.md, Worry Seed): after the accuracy draw it fails at Truant, Multitype or a
// Griseous Orb; else the target's ability becomes Insomnia, with a pass. A pass at the end. A sleeping target
// is refused: its waking is not measured.
Result<void> playWorrySeed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && foe.ability != Ability::Truant && foe.ability != Ability::Multitype &&
	        foe.item != kGriseousOrb;
	if (a.hit) {
		if ((foe.status & kSleepBits) != 0) {
			return fail("battle: Worry Seed at a sleeping battler is not measured");
		}
		foe.ability = raw(Ability::Insomnia);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Role Play (battle-moves.md, Role Play): no draw. It fails for a user with Multitype or a Griseous Orb, or
// at a target with Wonder Guard, Multitype or no ability; else the user takes the target's ability, with a
// pass. A pass at the end. Taking Truant, Slow Start, Trace or Forecast, or a double battle, is refused.
Result<void> playRolePlay(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &self = s.battlers[c.who];
	const Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	a.hit = self.ability != raw(Ability::Multitype) && self.item != kGriseousOrb &&
	        !std::ranges::contains(kUncopied, static_cast<Ability>(foe.ability)) && foe.ability != 0;
	if (a.hit) {
		if (std::ranges::contains(kCopyUnmeasured, static_cast<Ability>(foe.ability))) {
			return fail(std::format("battle: Role Play taking ability {} is not measured", foe.ability));
		}
		self.ability = foe.ability;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Leech Seed (battle-moves.md, Leech Seed): after the accuracy draw it fails at a Grass target or one already
// seeded; else the target gets the mark and the user's battler. A pass if it takes, and one at the end.
Result<void> playLeechSeed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const bool grass = foe.types[0] == Type::Grass || foe.types[1] == Type::Grass;
	a.hit = *hit && !grass && (foe.moveEffects & kSeeded) == 0;
	if (a.hit) {
		foe.moveEffects |= kSeeded | c.who;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

}  // namespace pt::sim::battle
