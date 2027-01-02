// Move effects: a hit: aiming, accuracy, critical hits, a faint, experience, drain and recoil, chances
// after a hit, and one target of a damaging move (battle.md, A move's draws).

#include "sim/battle/held_acts.h"
#include "sim/battle/effects_internal.h"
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

// The HP a hit of `amount` takes from `target`: at most what it has, and one short of that after Endure took this turn
// from False Swipe or by a Focus item (battle-moves.md, Endure; False Swipe; Held items).
std::uint16_t taken(Context &c, std::uint8_t target, std::uint32_t amount) {
	const std::uint16_t hp = c.state.battlers[target].hp;
	const bool banded = hp > 0 && amount > 0 && bandHolds(c, target);
	if (amount < hp) {
		return static_cast<std::uint16_t>(amount);
	}
	const bool spared = c.turn.endured[target] || c.move.effect == Effect::FalseSwipe;
	return hp > 0 && (spared || hangsOn(c, target, banded)) ? static_cast<std::uint16_t>(hp - 1) : hp;
}

// The foes of `b` in battler order.
std::array<std::uint8_t, 2> foesOf(std::uint8_t b) {
	return b % 2 == 0 ? std::array<std::uint8_t, 2>{1, 3} : std::array<std::uint8_t, 2>{0, 2};
}

// The chosen foe, or when it is down a retarget: the draw's low bit picks a foe, the other when that one is down
// (battle-doubles.md, Double battles).
std::uint8_t aimAt(BattleState &s, std::uint8_t who, std::uint8_t chosen) {
	// Follow Me on the other side draws the move to its user while it stands (battle-moves.md, Follow Me).
	const std::uint8_t follow = s.followed[(who + 1u) % kSides];
	if (follow != kNoBattler && standing(s, follow)) {
		return follow;
	}
	if (standing(s, chosen)) {
		return chosen;
	}
	const auto foes = foesOf(who);
	const std::uint8_t target = foes[s.rng.next() & 1];
	return standing(s, target) ? target : (foes[0] == target ? foes[1] : foes[0]);
}

// The accuracy hook: the draw at `target`; under `who`'s Lock-On a miss still hits (battle-moves.md,
// Lock-On).
// Whether the target's protection stops the move: it protected itself this turn and the move respects it (battle.md,
// Protect and Detect).
bool shielded(const Context &c, std::uint8_t target, const Move &m) {
	return target != c.who && c.turn.shielded[target] && (m.flags & kProtectable) != 0;
}

// Whether Soundproof on `target` blocks the move: a sound move, an attacker without Mold Breaker (battle.md,
// Abilities).
bool soundproofed(const Context &c, std::uint8_t target) {
	const Battler &at = c.state.battlers[target];
	const bool breaks = c.state.battlers[c.who].ability == raw(Ability::MoldBreaker);
	return at.ability == raw(Ability::Soundproof) && !breaks &&
	       std::ranges::contains(kSoundMoves, static_cast<MoveId>(c.id));
}

// Whether No Guard on either battler makes the move hit, the accuracy draw made and not read (battle.md, Abilities).
bool unguarded(const Context &c, std::uint8_t target) {
	return c.state.battlers[c.who].ability == raw(Ability::NoGuard) ||
	       c.state.battlers[target].ability == raw(Ability::NoGuard);
}

// Thunder's accuracy in sun, in place of the move's before the stages (battle-moves.md, Thunder and Blizzard).
constexpr std::uint8_t kThunderSunAccuracy = 50;

// Thunder in rain and Blizzard in hail hit whatever the accuracy draw gave, but not beside Cloud Nine or Air Lock.
bool sureInWeather(const BattleState &s, const Move &m) {
	const Weather w = weatherAt(s);
	return (m.effect == Effect::Thunder && w == Weather::Rain) || (m.effect == Effect::Blizzard && w == Weather::Hail);
}

// The accuracy draw; a target hidden away, a protection, then Soundproof, makes the move miss after it.
Result<bool> aimHits(Context &c, std::uint8_t target, const Move &m, bool again) {
	BattleState &s = c.state;
	const std::uint8_t who = c.who;
	const auto draw = static_cast<std::uint16_t>(s.rng.next());
	c.turn.aimed[who] = true;
	if (aloft(c, target, m)) {
		if (unguarded(c, target)) {
			return fail("battle: No Guard at a hidden battler is not measured");
		}
		c.turn.missed[target] = true;
		return false;
	}
	Move aimed = m;
	if (m.effect == Effect::Thunder && weatherAt(s) == Weather::Sun) {
		aimed.accuracy = kThunderSunAccuracy;
	}
	Result<bool> hit = true;
	if (again || !unguarded(c, target)) {
		Holds holds = holdsOf(s.battlers[who], s.battlers[target], c.data.holds);
		if (holds.user.effect == HoldEffect::ZoomLens && c.turn.pending[target] != 0) {
			holds.user = {};  // it helps only once the target has moved
		}
		hit = hits(s.battlers[who], s.battlers[target], aimed, draw, s.gravity != 0, veiled(s, who, target), holds);
	}
	if (hit && sureInWeather(s, m)) {
		hit = true;
	}
	if (hit && s.locked[target] != 0 && s.lockedBy[target] == who) {
		hit = true;
	}
	c.turn.missed[target] = hit && !*hit;
	if (hit && shielded(c, target, m)) {
		c.turn.missed[target] = false;
		return false;
	}
	if (soundproofed(c, target)) {
		showAbility(s, target);
		return false;  // a miss already made blocks too: one outcome
	}
	return hit;
}

// The damage hook's critical hit: the draw at the stage of Focus Energy and the move, which Lucky Chant on
// the target's side ignores (battle.md, Critical hits; battle-moves-2.md, Focus Energy; Slash; Lucky Chant). A
// move of effect 43 adds its stage again at each target after the first (`reached`). Super Luck adds
// one; Battle Armor and Shell Armor on the target stop the hit after its draw, and Mold Breaker reads past them.
constexpr std::array kLikelier{Effect::CrossPoison, Effect::BlazeKick, Effect::SkyAttack};
Result<bool> criticalHit(BattleState &s, std::uint8_t who, std::uint8_t target, const Move &move, const Data &data,
                         std::uint8_t reached) {
	const auto by = static_cast<Ability>(s.battlers[who].ability), at = static_cast<Ability>(s.battlers[target].ability);
	const bool armoured = (at == Ability::BattleArmor || at == Ability::ShellArmor) && by != Ability::MoldBreaker;
	const bool focused = (s.battlers[who].condition & kFocused) != 0;
	const std::size_t stage = (focused ? kFocusedCriticalStages : 0u) + (by == Ability::SuperLuck ? kLuckyCriticalStages : 0u) +
	                          (move.effect == Effect::HighCritical ? kHighCriticalStages * (reached + 1u) : 0u) +
	                          (std::ranges::contains(kLikelier, static_cast<Effect>(move.effect)) ? kHighCriticalStages : 0u) +
	                          heldCriticalStages(heldBy(s.battlers[who], data.holds), s.battlers[who].species);
	const std::uint32_t odds = kCriticalOdds[std::min(stage, kCriticalOdds.size() - 1)];
	return s.rng.next() % odds == 0 && s.chant[target % 2] == 0 && !armoured;
}

std::uint8_t randomFactor(BattleState &s) {
	return static_cast<std::uint8_t>(kRandomTop - s.rng.next() % kRandomSpan);
}

// A foe's experience, shared between the player's standing battlers (battle-doubles.md, Double battles:
// experience).
Result<void> knockedOut(BattleState &s, std::uint8_t target, const Data &data, Turn &turn) {
	Battler &foe = s.battlers[target];
	if (foe.hp != 0) {
		return {};
	}
	s.coined = s.coined || (target % kSides == 1 && holdsCoin(s, data));
	if (target % 2 == 0 && !(s.multi && target == 2)) {
		// The foe measured is a fixed one: battler 1, or in a double battle battler 3 when its level is higher;
		// one already fallen counts too (battle.md, Friendship).
		const std::uint8_t above = s.count == 4 && s.battlers[3].level > s.battlers[1].level ? 3 : 1;
		const bool far = s.battlers[above].level >= foe.level + kFaintGap;
		turn.faintFriendship[target] = befriended(foe.friendship, far ? kFaintAboveFriendship : kFaintFriendship);
	}
	foe.stages.fill(kNeutralStage);
	forgetEffects(foe);
	let(s, target);
	s.trapper[target] = kNoBattler;
	// A single battle's experience is given as the battle ends.
	return target % 2 == 1 && s.count == 4 ? giveExperience(s, foe, data, turn) : Result<void>{};
}

Result<void> giveExperience(BattleState &s, const Battler &foe, const Data &data, Turn &turn) {
	// In a multi battle battler 2 is the partner's, which gains nothing (battle-doubles.md, Multi battles).
	const bool partnerGains = !s.multi && standing(s, 2);
	GainTerms terms{.out = static_cast<std::uint8_t>(standing(s, 0) + (partnerGains ? 1 : 0)), .holders = turn.benchHolders, .place = s.place};
	for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		const bool holds = standing(s, b) && (b == 0 || partnerGains) && holdOf(s.battlers[b].item, data) == HoldEffect::ExpShare;
		terms.holders = static_cast<std::uint8_t>(terms.holders + (holds ? 1 : 0));
	}
	turn.shared.push_back({.foe = foe, .out = terms.out, .holders = terms.holders});
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		Battler &winner = s.battlers[b];
		if (!standing(s, b) || (b == 2 && !partnerGains) || !gains(winner, true, data)) {
			continue;
		}
		terms.traded = winner.trainerId != s.playerId;
		auto gained = gain(winner, foe, s.kind, data, terms);
		if (!gained) {
			return std::unexpected(gained.error());
		}
		turn.gains.push_back({.battler = b, .gain = std::move(*gained), .member = b == 0 ? s.playerMember : s.partnerMember});
	}
	return {};
}

// Damage dealt to `target`, with the hooks after it: Bide's store (battle-moves.md, Bide) and the hit Counter
// and Mirror Coat answer (battle-moves.md, Counter and Mirror Coat).
void strike(Context &c, std::uint8_t target, std::uint16_t dealt) {
	BattleState &s = c.state;
	Battler &foe = s.battlers[target];
	foe.hp = static_cast<std::uint16_t>(foe.hp - dealt);
	if (dealt != 0 && c.move.kind != raw(MoveKind::Status)) {
		c.turn.struck[target][c.move.kind] = {.damage = dealt, .from = c.who};
		c.turn.lastStruck[target] = {.damage = dealt, .from = c.who};
	}
	if ((foe.condition & kBideTurns) != 0) {
		s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + dealt);
		s.struckBy[target] = c.who;
	}
	// A raging battler still standing gains an attack stage, with no draw (battle-moves.md, Rage).
	if ((foe.condition & kRaging) != 0 && foe.hp > 0 && foe.stages[Attack] != kMaxStage) {
		++foe.stages[Attack];
	}
}

// A faint in `c.who`'s action; a bonded foe takes the user down with it, and Aftermath may, the user's own faint after
// its (battle-moves.md, Destiny Bond; battle.md, Aftermath).
Result<void> fainted(Context &c, std::uint8_t target) {
	Battler &foe = c.state.battlers[target], &self = c.state.battlers[c.who];
	const bool stood = self.hp > 0;
	const bool bonded = foe.hp == 0 && (foe.condition & kDestinyBond) != 0 && target % 2 != c.who % 2 && stood;
	const bool grudged = stood && grudges(c, target);
	burst(c, target);
	if (auto r = knockedOut(c.state, target, c.data, c.turn); !r) {
		return r;
	}
	emptied(c, grudged);
	if (bonded) {
		c.turn.bonded[c.who] = true;
		self.hp = 0;
	}
	if (!stood || self.hp > 0) {
		return {};
	}
	return knockedOut(c.state, c.who, c.data, c.turn);
}

// The pass after a hit. In a double battle the one a Destiny Bond takes down still counts as standing in it
// (battle-moves.md, Destiny Bond); a single battle's is faintEnds.
void passAfterHit(Context &c) {
	Battler &self = c.state.battlers[c.who];
	const bool taken = c.turn.bonded[c.who] && c.state.count == kDoubleCount;
	self.hp = taken ? 1 : self.hp;
	pass(c.state);
	self.hp = taken ? 0 : self.hp;
}

Action actionOf(const Context &c, std::uint8_t target) {
	return Action{.battler = c.who, .slot = c.choice.slot, .target = target, .move = c.id};
}

std::unexpected<Error> untouchable(const Context &c, std::uint8_t target) {
	return fail(std::format("battle: move {} on battler {}, which its type cannot touch, is not measured", c.id,
	                        target));
}

using AfterHit = Result<void> (*)(Context &, std::uint8_t target, Action &);

// Drain: the user gains half the HP the target lost (battle.md, Drain).
// Whether Safeguard covers `target`'s side (battle-moves.md, Safeguard).
bool guarded(const BattleState &s, std::uint8_t target) {
	return s.safeguard[target % kSides] != 0;
}

// The secondary chances Safeguard stops after their draw (battle-moves.md, Safeguard).
constexpr std::array kStatusChances{Effect::ParalysisChance, Effect::ConfusionChance, Effect::PoisonChance,
                                    Effect::BurnChance,      Effect::BurnAndThaw,     Effect::FreezeChance,
                                    Effect::IceFang,         Effect::FireFang,        Effect::ThunderFang,
                                    Effect::PoisonFang,      Effect::CrossPoison,     Effect::FlareBlitz, Effect::BlazeKick};

Result<void> drainAfter(Context &c, std::uint8_t target, Action &a) {
	Battler &self = c.state.battlers[c.who];
	if (a.damage == 0) {
		return {};
	}
	const Hold hold = heldBy(self, c.data.holds);
	if (c.state.battlers[target].ability == Ability::LiquidOoze) {
		// It hurts the user by as much as it would have fed it (battle.md, Liquid Ooze).
		a.oozed = self.ability != Ability::MagicGuard;
		const std::uint32_t half = rootedHeal(hold, std::max<std::uint32_t>(1, a.damage / kDrainShare));
		a.recoiled = !a.oozed ? std::uint16_t{0} : static_cast<std::uint16_t>(std::min<std::uint32_t>(half, self.hp));
		self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
		return {};
	}
	a.drained = drained(self, hold, a.damage);
	self.hp = static_cast<std::uint16_t>(self.hp + a.drained);
	return {};
}

// Recoil: the user loses a share of the HP the target lost, at least 1, also when the target faints; none with Rock
// Head or Magic Guard (battle-moves.md, Recoil).
Result<void> recoil(Context &c, Action &a, std::uint16_t share) {
	Battler &self = c.state.battlers[c.who];
	if (a.damage == 0 || self.ability == Ability::RockHead || self.ability == Ability::MagicGuard) {
		return {};
	}
	a.recoiled = std::min(std::max<std::uint16_t>(1, a.damage / share), self.hp);
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	return {};
}

Result<void> quarterRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilShare);
}

Result<void> thirdRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilThirdShare);
}

Result<void> halfRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilHalfShare);
}

// Close Combat's defence, then special defence, and Superpower's attack, then defence, of the user's own: one stage down
// with no draw, also when the target faints; a stage at its floor stays (battle-moves.md, Close Combat; battle-moves-2.md, Superpower).
Result<void> lowerOwnTwo(Context &c, std::uint8_t, Action &a) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Simple) {
		return fail(std::format("battle: move {} with Simple is not measured", c.id));
	}
	const bool power = c.move.effect == Effect::Superpower;
	for (const Stage stage : {power ? Attack : Defence, power ? Defence : SpDefence}) {
		moveStage(c.state, a, c.who, stage, -1);
	}
	return {};
}

// Hammer Arm: the user's speed one stage down with no draw, also when the target faints; at its floor it stays
// (battle-moves.md, Hammer Arm).
Result<void> lowerOwnSpeed(Context &c, std::uint8_t, Action &a) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Simple) {
		return fail("battle: Hammer Arm with Simple is not measured");
	}
	moveStage(c.state, a, c.who, Speed, -1);
	return {};
}

// Rapid Spin: after the hit, the user's bind and Leech Seed end, and its side's Spikes, Toxic Spikes and Stealth Rock
// (battle-moves.md, Rapid Spin).
Result<void> spinAfter(Context &c, std::uint8_t, Action &a) {
	BattleState &s = c.state;
	const std::size_t side = c.who % kSides;
	Battler &self = s.battlers[c.who];
	if ((self.condition & kTrapTurns) != 0) {
		a.blown.push_back({s.trapMove[c.who], s.trapper[c.who]});
	}
	if ((self.moveEffects & kSeeded) != 0) {
		a.blown.push_back({raw(MoveId::LeechSeed)});
	}
	if (std::exchange(s.spikes[side], std::uint8_t{0}) != 0) {
		a.blown.push_back({raw(MoveId::Spikes)});
	}
	if (std::exchange(s.toxicSpikes[side], std::uint8_t{0}) != 0) {
		a.blown.push_back({raw(MoveId::ToxicSpikes)});
	}
	if (std::exchange(s.rocks[side], false)) {
		a.blown.push_back({raw(MoveId::StealthRock)});
	}
	self.condition &= ~kTrapTurns;
	s.trapper[c.who] = kNoBattler;
	self.moveEffects &= ~(kSeeded | kSeeder);
	return {};
}

// What a damaging hit does to its user, by the move's effect.
// Wake-Up Slap wakes a target it leaves standing (battle-moves.md, Wake-Up Slap).
Result<void> wakeAfter(Context &c, std::uint8_t target, Action &a) {
	Battler &foe = c.state.battlers[target];
	if (foe.hp > 0 && a.decoy == Action::Decoy::None) {
		a.woken = (foe.status & kSleepTurns) != 0;
		foe.status &= ~kSleepTurns;
	}
	return {};
}

// Struggle's cost: a quarter of the user's maximum HP, at least 1, before the hit's pass (battle-moves.md, Struggle).
Result<void> struggleCost(Context &c, std::uint8_t, Action &a) {
	Battler &self = c.state.battlers[c.who];
	a.recoiled = std::min(std::max<std::uint16_t>(1, self.maxHp / kStruggleShare), self.hp);
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	return {};
}

const std::array<std::pair<Effect, AfterHit>, 14> kAfterHits{{
	{Effect::Struggle, struggleCost},
	{Effect::RapidSpin, spinAfter},
	{Effect::WakeUpSlap, wakeAfter},
	{Effect::Drain, drainAfter},
	{Effect::DreamEater, drainAfter},  // battle-moves-2.md, Dream Eater
	{Effect::Recoil, quarterRecoil},
	{Effect::RecoilThird, thirdRecoil},
	{Effect::FlareBlitz, thirdRecoil},  // battle-moves-2.md, Flare Blitz and Head Smash
	{Effect::HeadSmash, halfRecoil},
	{Effect::LowerOwnDefences, lowerOwnTwo},
	{Effect::Superpower, lowerOwnTwo},
	{Effect::HammerArm, lowerOwnSpeed},
	{Effect::KnockOff, takeItem},  // battle-moves-3.md, Knock Off
	{Effect::BugBite, takeItem},   // battle-moves-3.md, Bug Bite and Pluck
}};

Result<void> afterHit(Context &c, std::uint8_t target, Action &a) {
	for (const auto &[e, after] : kAfterHits) {
		if (e == c.move.effect) {
			return after(c, target, a);
		}
	}
	return {};
}

// Thunder's and Blizzard's chances are the paralysis and the freeze chance's (battle-moves.md, Thunder and Blizzard).
Effect chanceOf(Effect e) {
	if (e == Effect::Thunder) {
		return Effect::ParalysisChance;
	}
	return e == Effect::Blizzard ? Effect::FreezeChance : e;
}

// The chance after a damaging hit, by the move's effect (battle.md: Paralysis, Confusion, Burn and poison, Stat drops
// by chance, Wrap and Bind, Freeze, Flinching), then the after-hit hook of a Fire hit on a frozen target.
Result<void> secondary(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	const auto e = chanceOf(static_cast<Effect>(m.effect));
	const std::uint32_t ownStatus = self.status;
	const auto take = [](Result<bool> r, bool &into) -> Result<void> {
		if (!r) {
			return std::unexpected(r.error());
		}
		into = *r;
		return {};
	};
	Result<void> r{};
	// A substitute that took the hit keeps off what the chance would give, but not its draw (battle-moves-3.md, Substitute).
	const bool walled = a.decoy != Action::Decoy::None;
	if ((guarded(s, target) || walled) && std::ranges::find(kStatusChances, e) != kStatusChances.end()) {
		// the chance's draw is made; Safeguard or the substitute stops what it would give (battle-moves.md, Safeguard)
		s.rng.next();
	} else if (e == Effect::ParalysisChance || e == Effect::ThunderFang) {
		r = take(chanceToParalyse(s.rng, self, foe, m, weatherAt(s)), a.paralysedTarget);
	} else if (e == Effect::ConfusionChance) {
		r = take(chanceToConfuse(s.rng, self, foe, m), a.confusedTarget);
	} else if (e == Effect::PoisonChance || e == Effect::BurnChance || e == Effect::BurnAndThaw ||
	           e == Effect::FireFang || e == Effect::PoisonFang || e == Effect::CrossPoison || e == Effect::BlazeKick || e == Effect::FlareBlitz) {
		Lcg peek = s.rng;
		if ((foe.status & kFreezeBit) != 0 && chancePasses(peek, self, m)) {
			return fail("battle: a burn chance passed on a frozen target is not measured: which comes first, the burn "
			            "or the thaw");
		}
		r = take(chanceToBurnOrPoison(s.rng, self, foe, m, weatherAt(s)), a.statusTarget);
	} else if (lowersByChance(m)) {
		r = take(chanceToLower(s.rng, self, foe, m, walled || s.mist[target % kSides] != 0), a.lowered);
		if (a.lowered) {
			a.stages.push_back({.battler = target, .stage = loweredBy(m), .amount = -1});
		}
	} else if (e == Effect::Trap || e == Effect::Whirlpool) {
		if (!walled && (foe.condition & kTrapTurns) == 0) {
			hold(s.rng, foe, heldBy(self, c.data.holds).effect == HoldEffect::GripClaw);
			if ((foe.condition & kTrapTurns) != 0) {
				s.trapper[target] = c.who;
				s.trapMove[target] = c.id;
				a.holds = true;
			}
		}
	} else if ((e == Effect::IceFang || e == Effect::FreezeChance) && weatherAt(s) == Weather::Sun) {
		s.rng.next();  // the chance's draw, and no freeze in sun (battle-moves.md, Sunny Day)
	} else if (e == Effect::IceFang || e == Effect::FreezeChance) {
		r = take(chanceToFreeze(s.rng, self, foe, m), a.statusTarget);
	} else if (e == Effect::Chatter && self.species == kChatot && foe.hp > 0) {
		// A foe Chatot's confusion chance, a draw % 100 at most the chance (battle-moves.md, Chatter).
		Move chattered = m;
		chattered.effectChance = kFoeChatterChance + 1;
		r = take(chanceToConfuse(s.rng, self, foe, chattered), a.confusedTarget);
	} else if (e == Effect::Rampage && (self.condition & kRampageTurns) == 0) {
		// Petal Dance's turns, a draw % 2 + 2, set by its first hit (battle-moves.md, Petal Dance).
		self.condition |= (s.rng.next() % kRampageSpread + kRampageLeast) << kRampageShift;
	} else if (e == Effect::Uproar && (self.condition & kUproarTurns) == 0) {
		// The uproar's turns, a draw % 4 + 3, set by its first hit (battle-moves.md, Uproar).
		self.condition |= (s.rng.next() % kUproarSpread + kUproarLeast) << kUproarShift;
		a.uproars = true;
	} else if (const RaiseChance *raise = raiseChanceOf(m)) {
		const auto before = self.stages;
		r = take(chanceToRaise(s.rng, self, foe, m, *raise), a.raisedSelf);
		for (const Stage st : std::span(raise->stages).first(raise->count)) {
			if (self.stages[st] != before[st]) {
				a.stages.push_back({.battler = c.who, .stage = st, .amount = static_cast<std::int8_t>(raise->amount)});
			}
		}
	}
	if (!r) {
		return r;
	}
	if (e == Effect::FlinchChance || e == Effect::Stomp || e == Effect::Twister || e == Effect::IceFang ||
	    e == Effect::FireFang || e == Effect::ThunderFang || e == Effect::FakeOut || e == Effect::Snore ||
	    e == Effect::SkyAttack) {
		const bool flinched = chanceToFlinch(s.rng, self, foe, m) && !walled;
		c.turn.flinched[target] = c.turn.flinched[target] || flinched;
	}
	if ((self.status != ownStatus && foe.ability == Ability::Synchronize) ||
	    (e == Effect::FakeOut && foe.ability == Ability::InnerFocus && foe.hp > 0)) {
		showAbility(s, target);
	}
	if (m.type == Type::Fire && !walled && a.damage > 0 && foe.hp > 0 && (foe.status & kFreezeBit) != 0) {
		if (self.ability == Ability::Normalize) {
			return fail("battle: a Fire move with Normalize on a frozen target is not measured");
		}
		foe.status &= ~kFreezeBit;  // battle.md, Freeze
		a.thawed = true;
	}
	return {};
}

// A move its target takes nothing from: of a type it cannot touch, or a Ground move at a battler with Levitate
// (battle.md, A type it cannot touch).
bool unhurt(const Move &m, const Battler &target, const formats::move::TypeTable &types) {
	return untouched(m, target, types) || (m.type == Type::Ground && target.ability == Ability::Levitate);
}

// The moves that reach a battler in the air, and underground (battle-moves.md, Bounce; Dig).
constexpr std::array kReachAloft{Effect::Gust, Effect::Twister, Effect::Thunder, Effect::SkyUppercut};
constexpr std::array kReachUnderground{Effect::Earthquake, Effect::Magnitude};
constexpr std::array kReachUnderwater{Effect::Surf, Effect::Whirlpool};  // battle-moves-2.md, Dive

// Whether `target` is in the air from Bounce or underground from Dig, out of the move's reach.
bool aloft(const Context &c, std::uint8_t target, const Move &m) {
	const Battler &b = c.state.battlers[target];
	const auto e = static_cast<Effect>(m.effect);
	return (airborne(b, c.data) && !std::ranges::contains(kReachAloft, e)) ||
	       (underground(b, c.data) && !std::ranges::contains(kReachUnderground, e)) ||
	       (underwater(b, c.data) && !std::ranges::contains(kReachUnderwater, e)) ||
	       vanished(b, c.data);  // nothing reaches it (battle-moves-2.md, Shadow Force)
}

// The screen a move meets at `target`: its side's Reflect for a physical move, Light Screen for a special one.
Screened screenedAt(const BattleState &s, std::uint8_t target, const Move &m) {
	if (m.kind == MoveKind::Status) {
		return Screened::None;
	}
	return screensAt(s, target)[m.kind == MoveKind::Physical ? kReflect : kLightScreen];
}

// Jump Kick's crash on a miss: the user loses half the damage the hit would have dealt, at most half the
// target's maximum HP; at a target its type cannot touch, half the target's maximum HP. No pass
// (battle-moves.md, Jump Kick).
Result<void> crashed(Context &c, std::uint8_t target, Action &a, std::uint8_t random) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	if (self.ability == Ability::MagicGuard || self.ability == Ability::Reckless || self.ability == Ability::FlowerGift) {
		return fail("battle: Jump Kick's crash with Magic Guard, Reckless or Flower Gift is not measured");
	}
	if (screenedAt(s, target, c.move) != Screened::None) {
		return fail("battle: Jump Kick's crash at a side with a screen is not measured");
	}
	const std::uint16_t most = foe.maxHp / kCrashShare;
	if (unhurt(c.move, foe, c.data.types)) {
		a.recoiled = most;
	} else {
		auto d = damage(self, foe, c.move, c.data.types, a.critical, random, false, Screened::None,
		                Weather::None, gendersOf(self, foe, c.data), holdsOf(self, foe, c.data.holds));
		if (!d) {
			return std::unexpected(d.error());
		}
		a.recoiled = std::min<std::uint16_t>(*d / kCrashShare, most);
	}
	// A crash may knock its user out (battle-moves.md, Jump Kick).
	a.recoiled = std::min(a.recoiled, self.hp);
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	c.turn.actions.push_back(a);
	return knockedOut(s, c.who, c.data, c.turn);
}

// Whether a move that reaches more than one battler hits `target`: a standing foe, or for Discharge's field any
// standing battler but the user (battle-doubles.md, Double battles: spread moves; Discharge).
bool reaches(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	const bool foe = target % 2 != who % 2;
	return standing(s, target) && target != who && (foe || m.target == Target::AllOthers);
}

// The double battle's 3/4, counted at each hit: for both foes while the target's partner stands; for every
// battler but the user while at least 2 battlers other than the target stand, the user counted
// (battle-doubles.md, Discharge).
bool spreadHit(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	constexpr int kOthersForSpread = 2;
	if (m.target == Target::BothFoes) {
		return standing(s, static_cast<std::uint8_t>(target ^ 2));
	}
	if (m.target != Target::AllOthers) {
		return false;
	}
	int others = 0;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		others += b != target && (b == who || standing(s, b)) ? 1 : 0;
	}
	return others >= kOthersForSpread;
}

// One target of a damaging move: the critical, random factor and accuracy draws, the damage, drain or recoil,
// the chance, and a pass after a hit (battle.md, A move's draws; battle-doubles.md, Double battles: passes).
// A single battle plays a hit on a target its type cannot touch, with no pass after.
// Brick Break's break (battle-moves-2.md, Brick Break): after its accuracy test passes at a standing target, even
// one of a type it cannot touch, and before the damage, the target side's Reflect and Light Screen both end, with
// no draw. A miss leaves them.
void breakScreens(Context &c, std::uint8_t target, const Action &a) {
	BattleState &s = c.state;
	if (!a.hit || s.battlers[target].hp == 0) {
		return;
	}
	s.screens[target % kSides] = {};
}

// The ability that takes a move's type: a Water move with power (Water Absorb, Dry Skin), any Electric move from
// another battler, which Motor Drive turns into Speed, or a Fire move with power or Will-O-Wisp,
// which kindles it (Flash Fire).
// Mold Breaker and Normalize in the user leave the move as it is.
struct Absorber {
	Ability ability;
	Type type;
	bool needsPower;
	bool heals = true;
};
constexpr std::array kAbsorbers{Absorber{Ability::WaterAbsorb, Type::Water, true},
                                Absorber{Ability::DrySkin, Type::Water, true},
                                Absorber{Ability::VoltAbsorb, Type::Electric, false},
                                Absorber{Ability::MotorDrive, Type::Electric, false, false},
                                Absorber{Ability::FlashFire, Type::Fire, true, false}};

bool absorb(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	const Battler &self = s.battlers[c.who];
	Battler &foe = s.battlers[target];
	if (!a.hit || target == c.who || self.ability == Ability::MoldBreaker || self.ability == Ability::Normalize) {
		return false;
	}
	const auto *row = std::ranges::find_if(kAbsorbers, [&](const Absorber &r) {
		return foe.ability == r.ability && c.move.type == raw(r.type) && (!r.needsPower || c.move.power != 0 || c.move.effect == Effect::WillOWisp);
	});
	if (row == kAbsorbers.end()) {
		return false;
	}
	if (row->ability == Ability::MotorDrive) {
		moveStage(s, a, target, Speed, 1);
	}
	const int heal = row->heals ? std::max(foe.maxHp / kAbsorbShare, 1) : 0;
	a.absorbed = static_cast<std::uint16_t>(std::min<int>(heal, foe.maxHp - foe.hp));
	foe.hp = static_cast<std::uint16_t>(foe.hp + a.absorbed);
	a.hit = false;
	a.outcome = Outcome::Absorbed;
	if (row->ability == Ability::FlashFire) {
		a.outcome = foe.kindled ? Outcome::MoveIneffective : Outcome::Kindles;
		foe.kindled = true;
	}
	showAbility(s, target);
	return true;
}

// A hit at a substitute: it takes the damage, up to its HP, and fades at 0; the battler behind it is
// untouched, and no touch follows (battle-moves-3.md, Substitute).
Action::Decoy hitSubstitute(BattleState &s, std::uint8_t target, std::uint16_t damage) {
	std::uint16_t &left = s.substitute[target];
	left = static_cast<std::uint16_t>(left - std::min(left, damage));
	if (left != 0) {
		return Action::Decoy::Hit;
	}
	s.battlers[target].condition &= ~kSubstitute;
	return Action::Decoy::Gone;
}

bool struckSubstitute(Context &c, std::uint8_t target, Action &a, std::uint16_t damage) {
	if (!behindSubstitute(c.state, c.who, target)) {
		return false;
	}
	a.decoy = hitSubstitute(c.state, target, damage);
	return true;
}

Result<void> hitOne(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	Action a = actionOf(c, target);
	if (s.criticals) {
		auto critical = criticalHit(s, c.who, target, m, c.data, c.reached++);
		if (!critical) {
			return std::unexpected(critical.error());
		}
		a.critical = *critical;
	}
	// Spit Up has no random factor and so no draw for it (battle-moves.md, Stockpile, Spit Up and Swallow).
	const std::uint8_t random = m.effect == Effect::SpitUp ? kRandomTop : randomFactor(s);
	c.turn.aimed[c.who] = true;
	if (aloft(c, target, m)) {
		if (unguarded(c, target)) {
			return fail("battle: No Guard at a battler in the air or underground is not measured");
		}
		if (m.accuracy != 0) {  // the accuracy draw is made, and the move misses (battle-moves.md, Bounce)
			s.rng.next();
		}
		c.turn.missed[target] = true;
		a.hit = false;
	} else if (m.effect == Effect::NeverMiss || m.effect == Effect::VitalThrow || m.effect == Effect::Struggle) {
		a.hit = !shielded(c, target, m);  // no accuracy draw (battle-moves.md, Swift; Vital Throw)
	} else {
		auto hit = aimHits(c, target, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
	}
	if (!a.hit && m.effect == Effect::CrashOnMiss) {
		return crashed(c, target, a, random);
	}
	if (absorb(c, target, a)) {
		c.turn.actions.push_back(a);
		return {};
	}
	if (m.effect == Effect::BrickBreak) {
		breakScreens(c, target, a);  // battle-moves-2.md, Brick Break
	}
	if (a.hit && unhurt(m, foe, c.data.types) && m.effect == Effect::CrashOnMiss) {
		return crashed(c, target, a, random);
	}
	if (a.hit && unhurt(m, grounded(foe, m, s.gravity != 0), c.data.types)) {
		if (!untouched(m, foe, c.data.types)) {
			showAbility(s, target);  // Levitate
		}
		c.turn.actions.push_back(a);
		return {};
	}
	if (a.hit) {
		const bool spread = spreadHit(s, c.who, target, m);
		auto struck = poweredAt(c, target);
		if (!struck) {
			return std::unexpected(struck.error());
		}
		const Battler hit = grounded(braced(s, c.who, target), m, s.gravity != 0);
		auto d = damage(striking(s, c.who), hit, *struck, c.data.types, a.critical, random, spread,
		                screenedAt(s, target, *struck), weatherAt(s), gendersOf(self, hit, c.data),
		                holdsOf(self, hit, c.data.holds));
		if (!d) {
			return std::unexpected(d.error());
		}
		if (behindSubstitute(s, c.who, target)) {
			a.damage = std::min<std::uint16_t>(s.substitute[target], *d);  // what a drain or a recoil is a share of
			a.decoy = hitSubstitute(s, target, *d);
			if (auto r = afterHit(c, target, a); !r) {
				return r;
			}
			if (auto r = secondary(c, target, a); !r) {
				return r;
			}
			a.damage = 0;
			if (self.hp == 0) {  // by its recoil, or Struggle's cost
				if (auto r = knockedOut(s, c.who, c.data, c.turn); !r) {
					return r;
				}
			}
			pass(s);
			c.turn.actions.push_back(a);
			return {};
		}
		a.damage = taken(c, target, resisted(c, target, *struck, *d));
		strike(c, target, a.damage);
		// Anger Point: a critical hit its holder survives sets its attack to +6, with no draw (battle.md,
		// Abilities).
		if (a.critical && foe.ability == Ability::AngerPoint && foe.hp > 0) {
			foe.stages[Attack] = kMaxStage;
		}
		if (auto r = afterHit(c, target, a); !r) {
			return r;
		}
		bool spent = a.recoiled != 0 && self.hp == 0;
		if (auto r = secondary(c, target, a); !r) {
			return r;
		}
		const bool stood = self.hp > 0;
		if (auto r = touched(c, target, a); !r) {
			return r;
		}
		spent = spent || (stood && self.hp == 0);
		kingsRock(c, target, a);
		if (auto r = fainted(c, target); !r) {
			return r;
		}
		if (spent) {  // by its recoil, Struggle's cost or Rough Skin: `fainted` leaves a user that was down before it
			if (auto r = knockedOut(s, c.who, c.data, c.turn); !r) {
				return r;
			}
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	return {};
}

}  // namespace pt::sim::battle
