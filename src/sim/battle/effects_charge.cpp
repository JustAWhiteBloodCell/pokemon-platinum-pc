// Move effects: the moves of two turns, that hide their user or charge (battle-moves.md).

#include "sim/battle/effects_internal.h"
#include "sim/battle/held_acts.h"

#include <algorithm>
#include <array>
#include <format>
#include <utility>

namespace pt::sim::battle {
namespace {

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
	if (!hiddenAway(self, c.data) && !chargesAtOnce(c)) {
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

// The moves that charge in sight, and the effect each strikes with (battle-moves-3.md, SolarBeam; Razor Wind, Skull Bash and
// Sky Attack).
struct Charging {
	Effect effect, strike;
	bool sunny = false, raises = false;  // no charge in sun; a stage of Defence with the charge
};
constexpr std::array<Charging, 4> kCharging{{
	{.effect = Effect::SolarBeam, .strike = Effect::SolarBeam, .sunny = true},
	{.effect = Effect::RazorWind, .strike = Effect::HighCritical},
	{.effect = Effect::SkullBash, .strike = Effect::PlainDamage, .raises = true},
	{.effect = Effect::SkyAttack, .strike = Effect::SkyAttack},
}};

bool chargesInSight(const Move &m) {
	return std::ranges::contains(kCharging, static_cast<Effect>(m.effect), &Charging::effect);
}

// On the first turn the move charges, with two passes, and is locked; on the second, or at once in the sun it asks
// for or by a Power Herb, it strikes as a plain hit, with a pass at the end. Rain, sand and hail halve SolarBeam's damage
// (damage.cpp).
Result<void> playCharging(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const auto *row = std::ranges::find(kCharging, static_cast<Effect>(c.move.effect), &Charging::effect);
	if (row == kCharging.end()) {
		return fail(std::format("battle: no charge for effect {}", c.move.effect));
	}
	const auto raise = [&](Action &a) {
		if (row->raises) {
			(void)moveStage(s, a, c.who, Defence, 1);
		}
	};
	const bool charged = (self.condition & kChargeLock) != 0;
	if (!charged && !(row->sunny && s.weather == Weather::Sun)) {
		const bool atOnce = chargesAtOnce(c);
		if (atOnce) {
			raise(c.turn.actions.back());
		} else {
			self.condition |= kChargeLock;
			c.turn.actions.push_back(actionOf(c, c.who));
			raise(c.turn.actions.back());
			if (row->raises) {
				(void)s.rng.next();  // its rise is rolled for, though it never fails; a Power Herb's is not
			}
			pass(s);  // its charge, and the move's end
			pass(s);
			return {};
		}
	}
	self.condition &= ~kChargeLock;
	Move strike = c.move;
	strike.effect = raw(row->strike);
	Context released{.state = s, .who = c.who, .choice = c.choice, .move = strike, .data = c.data,
	                 .speedOrder = c.speedOrder, .turn = c.turn, .biding = c.biding, .id = c.id,
	                 .previous = c.previous};
	if (strike.target == Target::BothFoes) {
		return playDamage(released);
	}
	if (auto r = hitOne(released, aimAt(s, c.who, c.choice.target)); !r) {
		return r;
	}
	pass(s);
	return {};
}

}  // namespace pt::sim::battle
