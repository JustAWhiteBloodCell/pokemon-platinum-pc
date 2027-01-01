// Move effects: the damaging moves' handlers (battle-moves.md).

#include "sim/battle/held_acts.h"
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

// A damaging move at its chosen foe, or at each standing battler it reaches in speed order, a battler down by then
// skipped (battle-doubles.md, Double battles: spread moves; Discharge), then the pass at the move's end.
// Snore (battle-moves.md, Snore): a hit with the move's chance to flinch, while its user sleeps; one awake
// fails after the accuracy draw, with a pass.
Result<void> playSnore(Context &c) {
	BattleState &s = c.state;
	if ((s.battlers[c.who].status & kSleepTurns) == 0) {
		const std::uint8_t target = aimAt(s, c.who, c.choice.target);
		Action a = actionOf(c, target);
		if (auto hit = aimHits(c, target, c.move); !hit) {
			return std::unexpected(hit.error());
		}
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	return playDamage(c);
}

Result<void> playDamage(Context &c) {
	// Fake Out works only on the turn its user came in (battle-moves-2.md, Fake Out).
	if (c.move.effect == Effect::FakeOut && c.state.arrived[c.who] != c.state.turns) {
		return playFailed(c);
	}
	if (c.move.target == Target::Chosen) {
		if (auto r = hitOne(c, aimAt(c.state, c.who, c.choice.target)); !r) {
			return r;
		}
	} else {
		const auto e = c.move.effect;
		const bool chance = e == Effect::ParalysisChance || e == Effect::PoisonChance || e == Effect::BurnChance ||
		                    e == Effect::BurnAndThaw || e == Effect::CrossPoison;
		for (std::uint8_t target : c.speedOrder) {
			if (chance && reaches(c.state, c.who, target, c.move) &&
			    c.state.battlers[target].ability == Ability::Synchronize) {
				return fail("battle: Synchronize on a target of a move that reaches more than one is not measured");
			}
		}
		for (std::uint8_t target : c.speedOrder) {
			if (reaches(c.state, c.who, target, c.move)) {
				if (auto r = hitOne(c, target); !r) {
					return r;
				}
			}
		}
	}
	passAfterHit(c);
	return {};
}

// Natural Gift (battle-moves.md, Natural Gift): with no berry held it fails with a pass and no draw; with one it
// strikes as a damaging move of the berry's power and type, and a hit uses the berry up.
Result<void> playNaturalGift(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Klutz || (self.moveEffects & kEmbargoed) != 0) {
		return fail("battle: Natural Gift with Klutz or under Embargo is not measured");
	}
	const Move m = gifted(c.move, self, c.data.gifts);
	if (m.power == c.move.power && m.type == c.move.type) {
		const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
		Action a = actionOf(c, target);
		if (auto hit = aimHits(c, target, c.move); !hit) {
			return std::unexpected(hit.error());
		}
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(c.state);
		return {};
	}
	if (((self.moveEffects & kCharged) != 0 && m.type == Type::Electric) || sportsOn(c.state.battlers) != 0) {
		return fail("battle: Natural Gift beside Charge or a Sport is not measured");
	}
	Context g{.state = c.state, .who = c.who, .choice = c.choice, .move = m, .data = c.data,
	          .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id, .previous = c.previous};
	const std::size_t before = c.turn.actions.size();
	auto r = playDamage(g);
	const bool hit = std::ranges::any_of(c.turn.actions.begin() + static_cast<std::ptrdiff_t>(before),
	                                     c.turn.actions.end(), [](const Action &a) { return a.hit; });
	if (r && hit) {
		c.state.usedItem[c.who] = self.item;
		self.item = 0;
	}
	return r;
}

// Magnitude (battle-moves.md, Magnitude): one draw picks the power for every target, then the move plays as
// Earthquake.
Result<void> playMagnitude(Context &c) {
	const std::uint32_t roll = c.state.rng.next() % kMagnitudeSpan;
	const auto *band = std::ranges::find_if(kMagnitudeBands, [&](const auto &b) { return roll < b.first; });
	Move rolled = c.move;
	rolled.power = band->second;
	Context rolledContext{.state = c.state, .who = c.who, .choice = c.choice, .move = rolled, .data = c.data,
	                      .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                      .previous = c.previous};
	constexpr std::uint16_t kLeastMagnitude = 4;
	const std::size_t before = c.turn.actions.size();
	auto played = playDamage(rolledContext);
	for (std::size_t i = before; i < c.turn.actions.size(); ++i) {
		c.turn.actions[i].told = static_cast<std::uint16_t>(kLeastMagnitude + (band - kMagnitudeBands.begin()));
	}
	return played;
}

// Present's bands (battle-moves-2.md, Present): a draw's low byte below each bound gives that power; at or past the
// last, a heal of the target by a quarter of its maximum HP.
constexpr std::uint32_t kPresentByte = 0xFF;
constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 3> kPresentBands{{{102, 40}, {178, 80}, {204, 120}}};
constexpr std::uint32_t kPresentHealShare = 4;

// Present (battle-moves-2.md, Present): one draw before the accuracy draw picks a power, and the move plays as a hit
// of that power; or it heals the target, after the accuracy draw, with no critical or damage draws.
Result<void> playPresent(Context &c) {
	const std::uint32_t roll = c.state.rng.next() & kPresentByte;
	const auto *band = std::ranges::find_if(kPresentBands, [&](const auto &b) { return roll < b.first; });
	if (band != kPresentBands.end()) {
		Move rolled = c.move;
		rolled.power = band->second;
		Context rolledContext{.state = c.state, .who = c.who, .choice = c.choice, .move = rolled, .data = c.data,
		                      .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
		                      .previous = c.previous};
		return playDamage(rolledContext);
	}
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Battler &foe = c.state.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (a.hit && foe.hp < foe.maxHp) {
		const std::uint32_t heal = std::max<std::uint32_t>(foe.maxHp / kPresentHealShare, 1);
		if ((foe.moveEffects & kHealBlocked) == 0) {  // battle-moves-2.md, Heal Block
			foe.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(foe.hp + heal, foe.maxHp));
		}
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Tri Attack (battle-moves.md, Tri Attack): one draw, before the accuracy draw, picks the chance it carries; then it
// plays as a hit with that chance.
constexpr std::array kTriAttackChances{Effect::BurnChance, Effect::FreezeChance, Effect::ParalysisChance};

Result<void> playTriAttack(Context &c) {
	Move picked = c.move;
	picked.effect = static_cast<std::uint16_t>(kTriAttackChances[c.state.rng.next() % kTriAttackChances.size()]);
	Context pickedContext{.state = c.state, .who = c.who, .choice = c.choice, .move = picked, .data = c.data,
	                      .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                      .previous = c.previous};
	return playDamage(pickedContext);
}

// Rage (battle-moves.md, Rage): plain damage; a hit leaves the mark on the user, a miss clears it.
Result<void> playRage(Context &c) {
	if (auto r = playDamage(c); !r) {
		return r;
	}
	std::uint32_t &condition = c.state.battlers[c.who].condition;
	condition = c.turn.actions.back().hit ? condition | kRaging : condition & ~kRaging;
	return {};
}

// Rollout and Ice Ball (battle-moves.md, Rollout): the first use locks the user for five; each doubles the
// base power once for every use before it, and once more after Defense Curl. A miss ends the chain, and so
// does the fifth use.
Result<void> playRollout(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if ((self.condition & kRollLock) == 0) {
		self.condition |= kRollLock;
		s.rolls[c.who] = kRolloutUses;
	}
	const std::uint8_t left = --s.rolls[c.who];
	Move rolled = c.move;
	rolled.power = static_cast<std::uint16_t>(rolled.power << (kRolloutUses - 1 - left));
	if ((self.condition & kCurled) != 0) {
		rolled.power = static_cast<std::uint16_t>(rolled.power * kCurlFactor);
	}
	Context rolledContext{.state = s, .who = c.who, .choice = c.choice, .move = rolled, .data = c.data,
	                      .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                      .previous = c.previous};
	if (auto done = playDamage(rolledContext); !done) {
		return done;
	}
	if (left == 0 || !c.turn.actions.back().hit) {
		self.condition &= ~kRollLock;
		s.rolls[c.who] = 0;
	}
	return {};
}

// Self-Destruct and Explosion (battle-moves.md, Self-Destruct): the user's HP goes to 0 before the first
// target, every other battler is struck as by Earthquake at half defence, and the user faints after.
Result<void> playSelfdestruct(Context &c) {
	BattleState &s = c.state;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if (standing(s, b) && s.battlers[b].ability == Ability::Damp) {
			return fail("battle: Self-Destruct beside Damp is not measured");
		}
	}
	s.battlers[c.who].hp = 0;
	if (auto r = playDamage(c); !r) {
		return r;
	}
	return spent(c);
}

// The strikes of a multi-hit move: Double Hit's two with no draw, a Skill Link user's five with no draw, else 2-5
// from one or two draws (battle.md, Multi-hit moves; Abilities; battle-moves.md, Double Hit).
std::uint32_t strikes(Context &c) {
	if (c.move.effect == Effect::DoubleHit) {
		return kDoubleHitStrikes;
	}
	if (c.state.battlers[c.who].ability == raw(Ability::SkillLink)) {
		return kSkillLinkStrikes;
	}
	const std::uint32_t first = c.state.rng.next() % kMultiHitSpan;
	return first < kMultiHitFewest ? first + kMultiHitFewest : c.state.rng.next() % kMultiHitSpan + kMultiHitFewest;
}

// A multi-hit move (battle.md, Multi-hit moves): the count from one or two draws, then for each strike a critical
// and random factor, the accuracy draw at the first, and a pass after each strike while the target stands.
Result<void> playMultiHit(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	const bool untouchedFoe = unhurt(c.move, foe, c.data.types);
	const std::uint32_t count = strikes(c);
	for (std::uint32_t i = 0; i < count && foe.hp > 0; ++i) {
		auto drawn = s.criticals ? criticalHit(s, c.who, target, c.move, c.data) : Result<bool>(false);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		const bool critical = *drawn;
		const std::uint8_t random = randomFactor(s);
		if (i == 0) {
			auto hit = aimHits(c, target, c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			// At a type it cannot touch the first strike's draws are made, and nothing more (battle.md, A type
			// it cannot touch).
			if (!a.hit || untouchedFoe) {
				break;
			}
		}
		const Battler hit = braced(s, c.who, target);
		auto d = damage(striking(s, c.who), hit, c.move, c.data.types, critical, random, false,
		                screenedAt(c.state, target, c.move), weatherAt(c.state), gendersOf(self, hit, c.data),
		                holdsOf(self, hit, c.data.holds));
		if (!d) {
			return std::unexpected(d.error());
		}
		a.critical = a.critical || critical;
		if (struckSubstitute(c, target, a, *d)) {
			a.blows.push_back({.critical = critical, .decoy = std::exchange(a.decoy, Decoy::None)});
			a.strikes += 1;
			pass(s);
			continue;
		}
		const std::uint16_t dealt = taken(c, target, resisted(c, target, c.move, *d));
		strike(c, target, dealt);
		a.damage = static_cast<std::uint16_t>(a.damage + dealt);
		a.blows.push_back({.damage = dealt, .critical = critical});
		a.strikes += 1;
		// The holder's touch acts after each strike (battle.md, The touch at a move of several strikes).
		Action one = a;
		one.damage = dealt;
		if (auto r = touched(c, target, one); !r) {
			return r;
		}
		kingsRock(c, target, one);
		if (i + 1 < count && foe.hp > 0 && (self.status & kSleepTurns) != 0) {
			return fail("battle: a user put to sleep between its strikes is not measured");
		}
		if (self.hp == 0) {
			return fail("battle: a user that falls to Rough Skin at one of its strikes is not measured");
		}
		if (foe.hp > 0) {
			pass(s);
		} else if (auto r = fainted(c, target); !r) {
			return r;
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Beat Up's strikers in party order (battle-moves.md, Beat Up): the user at its own place, status or not, and
// each other member standing with no status.
constexpr std::uint8_t kSecondFoe = 3;  // the second trainer's battler

std::vector<Striker> beatUpStrikers(const BattleState &s, std::uint8_t who) {
	const Battler &self = s.battlers[who];
	const bool mine = who % kSides == 0;
	// Of two trainers a foe strikes with its own trainer's party, its lead at place 0 (battle-doubles.md, Beat Up).
	const bool second = twoFoes(s) && who == kSecondFoe;
	const bool leadFirst = s.multi || (twoFoes(s) && !mine);
	std::vector<Striker> out{{.place = leadFirst ? std::uint8_t{0} : mine ? s.playerMember : s.enemyMember,
	                          .species = self.species, .level = self.level}};
	const std::size_t count = mine     ? s.playerReserves
	                          : second ? s.secondReserves
	                                   : (s.kind == Kind::Trainer ? s.reserves : 0);
	for (std::size_t i = 0; i < count; ++i) {
		const Battler &b = mine ? s.playerBench[i] : second ? s.secondReserve[i] : s.reserve[i];
		if (b.hp > 0 && b.status == 0) {
			const std::uint8_t place =
				mine ? s.playerBenchMember[i] : second ? s.secondReserveMember[i] : s.reserveMember[i];
			out.push_back({.place = place, .species = b.species, .level = b.level});
		}
	}
	std::ranges::sort(out, {}, &Striker::place);
	return out;
}

// Beat Up (battle-moves.md, Beat Up): a strike for each striker, each with a critical and a random factor's
// draw, the accuracy draw at the first. A strike's damage is the striker's base Attack and level against the
// target's base Defence, doubled on a critical hit, then times the random factor, at least 1: no stages, type
// chart, STAB, items or abilities. A pass after each strike while the target stands, and one at the end.
Result<void> playBeatUp(Context &c) {
	BattleState &s = c.state;
	if (s.count == kDoubleCount && (!twoFoes(s) || c.who % kSides == 0 || s.arrived[c.who] != 0)) {
		return fail("battle: Beat Up in a double battle but by a multi battle's foe lead is not measured");
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	if (foe.species >= c.data.species.size() || c.data.species[foe.species].baseStats[kBaseDefence] == 0) {
		return fail("battle: Beat Up at a species with no base Defence");
	}
	const std::uint32_t defence = c.data.species[foe.species].baseStats[kBaseDefence];
	Action a = actionOf(c, target);
	const auto strikers = beatUpStrikers(s, c.who);
	for (std::size_t i = 0; i < strikers.size() && foe.hp > 0; ++i) {
		const Striker &by = strikers[i];
		if (by.species >= c.data.species.size()) {
			return fail("battle: a Beat Up striker of an unknown species");
		}
		auto drawn = s.criticals ? criticalHit(s, c.who, target, c.move, c.data) : Result<bool>(false);
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		const std::uint8_t random = randomFactor(s);
		if (i == 0) {
			auto hit = aimHits(c, target, c.move);
			if (!hit) {
				return std::unexpected(hit.error());
			}
			a.hit = *hit;
			if (!a.hit) {
				break;
			}
		}
		const std::uint32_t attack = c.data.species[by.species].baseStats[kBaseAttack];
		const std::uint32_t levelTerm = kLevelScale * by.level / kLevelShare + kLevelBase;
		std::uint32_t amount = attack * kBeatUpPower * levelTerm / defence / kBeatUpShare + kBeatUpLeast;
		amount *= *drawn ? static_cast<std::uint32_t>(kCriticalFactor) : 1u;
		amount = std::max<std::uint32_t>(amount * random / kRandomTop, 1);
		if (struckSubstitute(c, target, a, static_cast<std::uint16_t>(amount))) {
			a.blows.push_back({.critical = *drawn, .decoy = std::exchange(a.decoy, Decoy::None)});
			a.strikes += 1;
			pass(s);
			continue;
		}
		if (auto r = touchUnmeasured(c, target); !r) {
			return r;
		}
		const std::uint16_t dealt = taken(c, target, amount);
		strike(c, target, dealt);
		a.damage = static_cast<std::uint16_t>(a.damage + dealt);
		a.critical = a.critical || *drawn;
		a.blows.push_back({.damage = dealt, .critical = *drawn});
		a.strikes += 1;
		if (foe.hp > 0) {
			pass(s);
		} else if (auto r = fainted(c, target); !r) {
			return r;
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Each fixed-damage effect's amount at `target` (battle.md, Fixed damage; battle-moves.md, Endeavor, Psywave);
// 0: the move fails. `drawn` is the draw made before the accuracy test, Psywave's only.
using FixedAmount = std::uint16_t (*)(const Context &, std::uint8_t target, std::uint16_t drawn);
constexpr std::array<std::pair<Effect, FixedAmount>, 6> kFixedAmounts{{
	{Effect::Psywave,
	 [](const Context &c, std::uint8_t, std::uint16_t drawn) {
		 const std::uint32_t tenths = drawn % kPsywaveSpan + kPsywaveLeast;
		 return static_cast<std::uint16_t>(std::max<std::uint32_t>(1, c.state.battlers[c.who].level * tenths / kPsywaveShare));
	 }},
	{Effect::SonicBoom, [](const Context &, std::uint8_t, std::uint16_t) { return kSonicBoomDamage; }},
	{Effect::DragonRage, [](const Context &, std::uint8_t, std::uint16_t) { return kDragonRageDamage; }},
	{Effect::SuperFang,
	 [](const Context &c, std::uint8_t target, std::uint16_t) {
		 return static_cast<std::uint16_t>(std::max(1, c.state.battlers[target].hp / 2));
	 }},
	{Effect::LevelDamage, [](const Context &c, std::uint8_t, std::uint16_t) { return std::uint16_t{c.state.battlers[c.who].level}; }},
	{Effect::Endeavor,
	 [](const Context &c, std::uint8_t target, std::uint16_t) {
		 const std::uint16_t own = c.state.battlers[c.who].hp, theirs = c.state.battlers[target].hp;
		 return static_cast<std::uint16_t>(theirs > own ? theirs - own : 0);
	 }},
}};

// A fixed amount as damage: the user's level, Psywave's draw from it, or Sonic Boom's or Dragon Rage's (battle.md,
// Fixed damage; battle-moves.md, Psywave): one accuracy draw, a pass after a hit.
Result<void> playFixed(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	const std::uint16_t drawn = c.move.effect == Effect::Psywave ? s.rng.next() : 0;
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (unhurt(c.move, foe, c.data.types)) {
		c.turn.actions.push_back(a);  // no effect, and no pass after it, as a damaging move's (battle.md, Fixed damage)
		pass(s);
		return {};
	}
	const auto *amount = std::ranges::find_if(kFixedAmounts, [&](const auto &row) { return c.move.effect == row.first; });
	const std::uint16_t fixed = amount->second(c, target, drawn);
	a.hit = a.hit && fixed != 0;  // Endeavor fails at a target with no more HP than its user
	if (a.hit) {
		if (!struckSubstitute(c, target, a, fixed)) {
			a.damage = taken(c, target, fixed);
			strike(c, target, a.damage);
			if (auto r = answered(c, target, a); !r) {
				return r;
			}
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Horn Drill and the one-hit knock-outs (battle-moves.md, Horn Drill): one draw, a hit when it is below the move's
// accuracy plus the user's level less the target's and the user is at least the target's level; a hit takes all
// the target's HP. No critical hit or random factor. In a double battle the same at the chosen target
// (battle-doubles.md, Horn Drill). A pass after a hit and one at the end. Sturdy stops it and No Guard makes it sure,
// both with no draw. Lock-On is refused.
Result<void> playOneHit(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &self = s.battlers[c.who];
	Battler &foe = s.battlers[target];
	if (s.locked[target] != 0 && s.lockedBy[target] == c.who) {
		return fail("battle: a one-hit knock-out with Lock-On is not measured");
	}
	Action a = actionOf(c, target);
	if (foe.ability == Ability::Sturdy && self.ability != Ability::MoldBreaker) {
		a.outcome = Outcome::Kept;  // with no draw
		showAbility(s, target);
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const bool sure = self.ability == Ability::NoGuard || foe.ability == Ability::NoGuard;  // no draw either
	const std::uint32_t draw = sure ? 0 : s.rng.next() % kPercent;
	const bool higher = self.level >= foe.level;
	a.hit = higher && draw < std::uint32_t{c.move.accuracy} + self.level - foe.level && !shielded(c, target, c.move);
	c.turn.missed[target] = higher && !a.hit;
	if (unhurt(c.move, foe, c.data.types)) {
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (a.hit && struckSubstitute(c, target, a, foe.maxHp)) {
		pass(s);
	} else if (a.hit) {
		if (auto r = touchUnmeasured(c, target); !r) {
			return r;
		}
		a.damage = taken(c, target, foe.hp);
		strike(c, target, a.damage);
		if (auto r = fainted(c, target); !r) {
			return r;
		}
		pass(s);  // the hit's, as for any damaging move
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Counter and Mirror Coat (battle-moves.md, Counter and Mirror Coat): twice the last physical (special) hit
// the user took this turn, at the foe that dealt it, with no critical or random factor. One accuracy draw;
// with no such hit or with its dealer down it fails as a miss; a pass after a hit. Metal Burst answers the last
// hit of either class at 15/10 (battle-moves-2.md, Metal Burst).
constexpr std::uint32_t kBurstTop = 15, kBurstShare = 10;
Result<void> playCounter(Context &c) {
	BattleState &s = c.state;
	const bool burst = c.move.effect == Effect::MetalBurst;
	const MoveKind answers = c.move.effect == Effect::Counter ? MoveKind::Physical : MoveKind::Special;
	const Turn::Struck hit = burst ? c.turn.lastStruck[c.who] : c.turn.struck[c.who][raw(answers)];
	if (burst && hit.damage != 0 && hit.from != kNoBattler && s.battlers[hit.from].hp == 0) {
		return fail("battle: Metal Burst with the battler that hit it down is not measured");
	}
	// In a double battle the hitter is the target (battle-doubles.md, Counter and Mirror Coat).
	if (s.count == kDoubleCount && (burst || s.followed[0] != kNoBattler || s.followed[1] != kNoBattler)) {
		return fail("battle: Metal Burst, or Counter or Mirror Coat beside Follow Me, in a double battle is not "
		            "measured");
	}
	const bool dealt = hit.damage != 0 && hit.from != kNoBattler && hit.from % 2 != c.who % 2 &&
	                   s.battlers[hit.from].hp != 0;
	const std::uint8_t target = dealt ? hit.from : aimAt(s, c.who, c.choice.target);
	Action a = actionOf(c, target);
	Battler &foe = s.battlers[target];
	if (unhurt(c.move, foe, c.data.types) || foe.ability == Ability::WonderGuard) {
		return fail("battle: Counter, Mirror Coat or Metal Burst at a type it cannot touch, or at Wonder Guard, is "
		            "not measured");
	}
	auto aimed = aimHits(c, target, c.move);
	if (!aimed) {
		return std::unexpected(aimed.error());
	}
	a.hit = *aimed && dealt;
	if (a.hit) {
		const std::uint32_t back = burst ? hit.damage * kBurstTop / kBurstShare : 2u * hit.damage;
		if (!struckSubstitute(c, target, a, static_cast<std::uint16_t>(std::min<std::uint32_t>(back, UINT16_MAX)))) {
			a.damage = taken(c, target, back);
			strike(c, target, a.damage);
			if (auto r = answered(c, target, a); !r) {
				return r;
			}
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Sleep, Thunder Wave and confusion (battle.md, Sleep; Paralysis; Confusion): one accuracy draw, the status if it
// takes, a pass when it took.
Result<void> statusAt(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit;
	if (a.hit && behindSubstitute(s, c.who, target)) {
		a.outcome = Outcome::Fails;  // after the accuracy draw, with no other (battle-moves-3.md, Substitute)
	} else if (a.hit && guarded(s, target)) {
		// Safeguard stops it after the accuracy draw, with no other draw (battle-moves.md, Safeguard).
	} else if (absorb(c, target, a)) {
	} else if (a.hit) {
		if (c.move.effect == Effect::Confuse) {
			if ((foe.condition & kConfusionTurns) == 0) {
				a.inflicted = a.confusedTarget = confuseTarget(s.rng, s.battlers[c.who], foe);
			}
		} else if (c.move.effect == Effect::PutToSleep && foe.status == 0 && keptAwake(s, foe)) {
			a.outcome = (foe.condition & kUproarTurns) != 0 ? Outcome::Sleepless : Outcome::KeptUp;  // battle-moves-3.md, Uproar
		} else {
			auto landed = inflict(s.rng, s.battlers[c.who], foe, c.move, c.data.types, weatherAt(s));
			if (!landed) {
				return std::unexpected(landed.error());
			}
			a.inflicted = a.statusTarget = *landed;
			if (*landed) {
				const std::uint32_t ownStatus = s.battlers[c.who].status;
				synchronized(s.battlers[c.who], foe, c.move, weatherAt(s));
				if (s.battlers[c.who].status != ownStatus) {
					showAbility(s, target);
				}
			}
		}
		if (a.inflicted) {
			pass(s);
		} else if (const Outcome kept = keptOff(s.battlers[c.who], foe, c.move, c.data.types, weatherAt(s)); kept != Outcome::Lands) {
			a.outcome = kept;
			if (kept != Outcome::Unaffected) {
				showAbility(s, target);
			}
		}
	}
	c.turn.actions.push_back(a);
	return {};
}

Result<void> playStatus(Context &c) {
	if (auto r = statusAt(c, aimAt(c.state, c.who, c.choice.target)); !r) {
		return r;
	}
	pass(c.state);
	return {};
}

// Teeter Dance (battle-moves-2.md, Teeter Dance): Confuse Ray at every other battler, the partner too, in the turn's order.
Result<void> playTeeterDance(Context &c) {
	Move each = c.move;
	each.effect = raw(Effect::Confuse);
	Context one{.state = c.state, .who = c.who, .choice = c.choice, .move = each, .data = c.data,
	            .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	            .previous = c.previous};
	for (const std::uint8_t target : c.speedOrder) {
		if (reaches(c.state, c.who, target, c.move)) {
			if (auto r = statusAt(one, target); !r) {
				return r;
			}
		}
	}
	pass(c.state);
	return {};
}

// Dream Eater (battle-moves-2.md, Dream Eater): Absorb's hit and drain at a sleeping target; at one awake it fails
// after the accuracy draw, as Feint does.
Result<void> playDreamEater(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	const bool eats = (c.state.battlers[target].status & kSleepBits) != 0 && !behindSubstitute(c.state, c.who, target);
	return eats ? playDamage(c) : playFailed(c);
}

}  // namespace pt::sim::battle
