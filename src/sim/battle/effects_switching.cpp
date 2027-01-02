// Move effects: the handlers of moves that switch battlers: Roar, Baton Pass, U-turn and Teleport (battle-
// moves.md).

#include "sim/battle/effects_internal.h"
#include "sim/battle/turn_internal.h"
#include "sim/mailbox.h"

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

// Roar's switch in a single battle, at either side (battle-moves.md, Roar and Whirlwind): with the user below
// the target's level, a draw whose low byte times the two levels' sum, over 256, plus 1, must pass a quarter
// of the target's level, or the move fails. Then draws pick a place in the target's party, % its size, again
// until a reserve's; that reserve comes in, with its ability pass. One that comes in before
// the target's own move does not act.
constexpr std::uint32_t kLevelByte = 0xFF, kLevelShift = 8, kLevelQuarter = 4;

// Roar's level test: a user at the target's level or above passes with no draw.
bool levelPasses(BattleState &s, const Battler &user, const Battler &foe) {
	if (user.level >= foe.level) {
		return true;
	}
	const std::uint32_t roll = s.rng.next() & kLevelByte;
	return (roll * (user.level + foe.level) >> kLevelShift) + 1 > foe.level / kLevelQuarter;
}

// Who came in for `battler` by the turn's action `acted`: the member of party place `place`.
void cameIn(Context &c, std::uint8_t battler, std::size_t acted, std::uint8_t place) {
	(battler % kSides == 1 ? c.turn.forcedIn : c.turn.playerForcedIn) = place;
	c.turn.actions[acted].brought = place;
}

Result<void> roarOut(Context &c, Action &a, std::uint8_t target) {
	BattleState &s = c.state;
	const Battler &user = s.battlers[c.who], &foe = s.battlers[target];
	Bench bench = benchOf(s, target);
	if (bench.party <= bench.count || bench.party > bench.member.size() + 1) {
		return fail("battle: Roar's switch with no party size is not measured");
	}
	if (!levelPasses(s, user, foe)) {
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const auto reserved = std::span(bench.place).first(bench.count);
	auto found = reserved.end();
	while (found == reserved.end()) {
		const auto place = static_cast<std::uint8_t>(s.rng.next() % bench.party);
		found = std::ranges::find(reserved, place);
	}
	a.hit = true;
	const std::size_t acted = c.turn.actions.size();
	c.turn.actions.push_back(a);
	c.turn.driven[target] = c.turn.pending[target] != 0;  // it does not act
	c.turn.pending[target] = 0;
	swapIn(s, target, static_cast<std::size_t>(found - reserved.begin()), c.data);
	if (auto r = landOn(s, target, c.data); !r) {
		return r;
	}
	arrivalPass(s, c.data);  // the newcomer's: a pass, a draw for each battler
	cameIn(c, target, acted, bench.out);
	pass(s);
	return {};
}

// Roar and Whirlwind (battle-moves.md, Roar and Whirlwind): after the accuracy draw, it fails at a target
// with Suction Cups or Ingrain. A single wild battle ends after the level test. In a trainer battle it fails
// unless the target's side has more members able to fight than battlers out (in a double both of its places
// count, a fainted partner's too), and forces a switch (`roarOut`). A double battle's switch at the
// trainer's side or with no party seated, a wild double battle and a multi battle's split parties are
// refused.
Result<void> playRoar(Context &c) {
	BattleState &s = c.state;
	if (twoFoes(s) || (s.kind == Kind::Wild && s.count == kDoubleCount)) {
		return fail("battle: Roar against two trainers or a wild double battle is not measured");
	}
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	const Battler &foe = s.battlers[target];
	if (foe.ability == Ability::Soundproof) {
		return fail("battle: Roar at Soundproof is not measured");
	}
	Action a = actionOf(c, target);
	auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::uint8_t partner = target ^ kSides;
	const int places = s.count == kDoubleCount ? kSides : 1;
	const int out = int(standing(s, target)) + (s.count == kDoubleCount ? int(standing(s, partner)) : 0);
	const int reserves = target % kSides == 0 ? s.playerReserves : s.reserves;
	const bool kept = foe.ability == Ability::SuctionCups || (foe.moveEffects & kRooted) != 0;
	if (*hit && !kept && s.kind == Kind::Wild) {
		// A wild battle ends after the level test, whichever side used it: nothing comes in
		// (battle-moves.md, Roar and Whirlwind).
		a.hit = levelPasses(s, s.battlers[c.who], foe);
		c.turn.actions.push_back(a);
		s.over = s.ran = a.hit;
		if (!a.hit) {
			pass(s);  // an end has no pass, as a run's
		}
		return {};
	}
	if (*hit && !kept && out + reserves > places) {
		if (s.count == kDoubleCount && (target % kSides == 1 || s.playerParty == 0)) {
			return fail("battle: Roar's switch in a double battle at the trainer, or with no party, is not "
			            "measured");
		}
		return roarOut(c, a, target);
	}
	if (*hit && foe.ability == Ability::SuctionCups) {
		showAbility(s, target);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Which of the bench Baton Pass or U-turn brings in: the trainer's pick as after a faint (no draw), or the
// member of the party place the player chose with the move.
Result<std::size_t> passedTo(Context &c, const Bench &bench) {
	BattleState &s = c.state;
	const std::span<const Battler> members(bench.member.data(), bench.count);
	if (c.who % kSides == 1) {
		// In a double battle the picker draws once, its low bit the foe it weighs the members against: battler 2,
		// else 0; a fainted one gives the other, with no new draw (battle-moves.md, Baton Pass).
		std::uint8_t opponent = 0;
		if (s.count == kDoubleCount) {
			opponent = (s.rng.next() & 1) != 0 ? kSides : 0;
			if (s.battlers[opponent].hp == 0) {
				opponent = static_cast<std::uint8_t>(kSides - opponent);
			}
		}
		return bench.count == 1 ? Result<std::size_t>{0} :
		                          nextMember(members, s.battlers[c.who], s.battlers[opponent], c.data);
	}
	if (c.who == kSides && s.multi) {
		return fail("battle: Baton Pass, U-turn or Healing Wish by the partner is not measured");
	}
	const auto places = std::span(bench.place).first(bench.count);
	// The pick is made before the turn, and the other battler may have taken it since: then the first able to fight comes in.
	if (const auto able = std::ranges::find_if(members, [](const Battler &b) { return b.hp != 0; });
	    s.count == kDoubleCount && able != members.end() && (!c.choice.passTo || !std::ranges::contains(places, *c.choice.passTo))) {
		return static_cast<std::size_t>(able - members.begin());
	}
	const auto at = c.choice.passTo ? std::ranges::find(places, *c.choice.passTo) : places.end();
	if (at == places.end() || members[static_cast<std::size_t>(at - places.begin())].hp == 0) {
		return fail("battle: the player's Baton Pass or U-turn needs a member able to fight chosen");
	}
	return static_cast<std::size_t>(at - places.begin());
}

// Baton Pass (battle-moves.md, Baton Pass): no draw of its own. It fails with no member on the user's side
// to come in. Otherwise the user goes back, the member its trainer picks (`passedTo`) comes in, and the
// stages and the kept bits of the condition and move-effect words pass to it; then the newcomer's ability
// pass. One by the second foe of a double battle is refused.
constexpr std::uint8_t kSecondFoe = 3;  // a double battle's battler 3

Result<void> playBatonPass(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t side = c.who;
	Bench bench = benchOf(s, side);
	Action a = actionOf(c, side);
	a.hit = std::ranges::any_of(std::span(bench.member).first(bench.count),
	                            [](const Battler &b) { return b.hp != 0; });
	if (!a.hit) {
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (side == kSecondFoe) {
		return fail("battle: Baton Pass by the second foe is not measured");
	}
	auto picked = passedTo(c, bench);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	const Battler leaving = s.battlers[side];
	const std::uint8_t perish = s.perish[side];
	const std::size_t acted = c.turn.actions.size();
	c.turn.actions.push_back(a);
	swapIn(s, side, *picked, c.data);
	Battler &in = s.battlers[side];
	in.stages = leaving.stages;
	in.condition = leaving.condition & kPassedCondition;
	in.moveEffects = leaving.moveEffects & kPassedMoveEffects;
	if ((in.moveEffects & kAbilityOut) != 0 && in.ability != Ability::Multitype) {
		giveAbility(s, side, 0);  // battle-moves-4.md, Gastro Acid
	}
	s.perish[side] = perish;  // with its mark, Perish Song's count (battle-moves.md, Perish Song)
	if (auto r = landOn(s, side, c.data); !r) {
		return r;
	}
	arrivalPass(s, c.data);  // the newcomer's
	cameIn(c, side, acted, bench.out);
	pass(s);
	return {};
}

// Healing Wish (battle-moves-4.md, Healing Wish): no draw of its own. It fails with no member on the user's side to come in.
// Otherwise the user falls, and the member its trainer picks as Baton Pass's comes in with no status and its HP whole.
Result<void> playHealingWish(Context &c) {
	BattleState &s = c.state;
	if (s.count == kDoubleCount && c.who % kSides == 1) {
		return fail("battle: a foe's Healing Wish in a double battle is not measured");
	}
	Bench bench = benchOf(s, c.who);
	Action a = actionOf(c, c.who);
	a.hit = std::ranges::any_of(std::span(bench.member).first(bench.count), [](const Battler &b) { return b.hp != 0; });
	if (!a.hit) {
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	auto picked = passedTo(c, bench);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	Battler &self = s.battlers[c.who];
	self.hp = 0;
	const std::size_t acted = c.turn.actions.size();
	c.turn.actions.push_back(a);
	if (auto r = knockedOut(s, c.who, c.data, c.turn); !r) {
		return r;
	}
	self.friendship = std::exchange(c.turn.faintFriendship[c.who], std::nullopt).value_or(self.friendship);
	c.turn.gaveItself[c.who] = self;
	if (c.who == 1 && c.turn.foeFell) {
		if (auto r = c.turn.foeFell(s, c.turn); !r) {  // its experience, before the next comes in
			return r;
		}
	}
	c.turn.wishGains = c.turn.gains.size();
	swapIn(s, c.who, *picked, c.data);
	// The one that fell is no member to come in again.
	const auto members = std::span(bench.member).first(bench.count);
	const auto fell = static_cast<std::size_t>(std::ranges::find(members, std::uint16_t{0}, &Battler::hp) - members.begin());
	for (std::size_t i = fell; i + 1 < bench.count; ++i) {
		bench.member[i] = bench.member[i + 1];
		bench.place[i] = bench.place[i + 1];
	}
	bench.count -= 1;
	if (auto r = landOn(s, c.who, c.data, true); !r) {
		return r;
	}
	if (self.hp != 0) {  // after what lies on its side, which may fell it
		self.status = 0;
		self.hp = self.maxHp;
	}
	arrivalPass(s, c.data);  // the newcomer's
	cameIn(c, c.who, acted, bench.out);
	pass(s);
	return {};
}

// Thief and Covet (battle-moves-2.md, Thief and Covet): a plain hit, no draw of its own. The foes' side never takes an
// item in a story battle; the player's side, holding none, would take its target's, which is refused.
Result<void> playThief(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	if (c.who % kSides == 0 && c.state.battlers[c.who].item == 0 && c.state.battlers[target].item != 0) {
		return fail("battle: Thief or Covet by the player's side at a target with an item is not measured");
	}
	Move strike = c.move;
	strike.effect = raw(Effect::PlainDamage);
	Context hit{.state = c.state, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	            .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	            .previous = c.previous};
	return playDamage(hit);
}

// Trick and Switcheroo (battle-moves-2.md, Trick and Switcheroo): the accuracy draw alone. The foes' side never swaps in a story battle.
Result<void> playTrick(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	Action a = actionOf(c, target);
	const auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	const std::array both{&self, &foe};
	const bool fixed = std::ranges::any_of(both, [](const Battler *b) {
		return b->ability == Ability::Multitype || b->item == kGriseousOrb || mailbox::kindOf(b->item).has_value();
	});
	const auto knocked = [&](std::uint8_t b) { return (s.knocked[b % kSides] >> benchOf(s, b).out & 1) != 0; };
	a.hit = *hit && !behindSubstitute(s, c.who, target) && !fixed && !knocked(c.who) && c.who % kSides == 0 && (self.item != 0 || foe.item != 0);
	// Refused now, as the battle would be at the next turn.
	const auto acts = [](const Battler &b) { return b.ability == Ability::Unburden; };
	if (a.hit && (acts(self) || acts(foe))) {
		return fail("battle: Trick with an ability that acts by the held item is not measured");
	}
	if (a.hit && foe.ability == Ability::StickyHold && self.ability != Ability::MoldBreaker) {
		a.hit = false;
		a.outcome = Outcome::MoveIneffective;
		pass(s);  // it lands, though nothing moves
	}
	if (a.hit) {
		std::swap(self.item, foe.item);
		a.swapped = {self.item, foe.item};
		a.inflicted = true;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// U-turn (battle-moves.md, U-turn): a hit with no chance draw; then, with the user standing and a member of its side
// able to fight, the user goes back and the member its trainer picks as after a faint comes in, or the member the
// player chose with the move, with no pass of its own; also when the hit knocks the target out, whose faint is shown after the
// switch, but for a wild foe's, which ends the battle. In a double battle only the first foe's is played.
Result<void> playUTurn(Context &c) {
	BattleState &s = c.state;
	Move strike = c.move;
	strike.effect = raw(Effect::PlainDamage);
	Context hit{.state = c.state, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	            .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	            .previous = c.previous};
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	if (auto r = hitOne(hit, target); !r) {
		return r;
	}
	const Bench bench = benchOf(s, c.who);
	const bool able = std::ranges::any_of(std::span(bench.member).first(bench.count),
	                                      [](const Battler &b) { return b.hp != 0; });
	// A wild foe's faint ends the battle with nobody going back.
	const bool won = c.who == 0 && s.kind == Kind::Wild && s.battlers[target].hp == 0;
	if (!c.turn.actions.back().hit || s.battlers[c.who].hp == 0 || !able || won) {
		pass(s);
		return {};
	}
	if (c.who == kSecondFoe) {
		return fail("battle: U-turn by the second foe is not measured");
	}
	const std::size_t acted = c.turn.actions.size() - 1;
	auto picked = passedTo(c, bench);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	swapIn(s, c.who, *picked, c.data);
	cameIn(c, c.who, acted, bench.out);
	if (auto r = landOn(s, c.who, c.data); !r) {
		return r;
	}
	arrivalPass(s, c.data);
	return {};
}

// Teleport fails in a trainer's battle: no draw, the pass at the end. In a wild single battle it ends the battle
// as a run, with no draw (battle.md, Teleport).
Result<void> playTeleport(Context &c) {
	if (c.state.kind != Kind::Trainer) {
		const Battler &self = c.state.battlers[c.who], &foe = c.state.battlers[c.who ^ 1];
		constexpr std::array kTrapping{Ability::ShadowTag, Ability::ArenaTrap, Ability::MagnetPull};
		const bool held = (self.condition & kHeld) != 0 || (self.moveEffects & kRooted) != 0;
		if (c.who == 0 || c.state.count == kDoubleCount || held ||
		    std::ranges::contains(kTrapping, static_cast<Ability>(foe.ability))) {
			return fail("battle: the player's Teleport outside a trainer battle, or a wild one in a double battle, held "
			            "or rooted, or beside a trapping ability, is not measured");
		}
		Action a = actionOf(c, c.who);
		a.hit = true;
		c.turn.actions.push_back(a);
		c.state.over = c.state.ran = true;
		return {};
	}
	Action a = actionOf(c, c.who);
	a.hit = true;
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

void leaveReserve(BattleState &state, std::size_t at) {
	for (std::size_t i = at; i + 1 < state.reserves; ++i) {
		state.reserve[i] = state.reserve[i + 1];
		state.reserveMember[i] = state.reserveMember[i + 1];
	}
	state.reserves -= 1;
	state.reserve[state.reserves] = {};
	state.reserveMember[state.reserves] = 0;
}

void dropFallen(BattleState &state) {
	for (std::size_t i = 0; i < state.reserves; ++i) {
		if (state.reserve[i].hp == 0) {
			if (state.reserveMember[i] < kPartyPlaces) {
				state.fallen[1][state.reserveMember[i]] = state.reserve[i].moves;
			}
			leaveReserve(state, i);
			return;
		}
	}
}

}  // namespace pt::sim::battle
