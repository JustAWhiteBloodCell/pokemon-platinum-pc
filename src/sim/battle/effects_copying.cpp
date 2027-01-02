// Move effects: the handlers of moves that call or copy moves, and of field moves (battle-moves.md).

#include "sim/battle/effects_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// The called move plays as if chosen; one that holds its user goes on with no call and no PP (battle-moves.md, Metronome).
Result<void> playCalled(Context &called, const Move &m, std::uint16_t caller) {
	const std::size_t before = called.turn.actions.size();
	if (auto p = play(called, m); !p) {
		return p;
	}
	for (Action &a : std::span(called.turn.actions).subspan(before)) {
		if (a.battler == called.who) {  // not what another made of it, as by Snatch
			a.calledBy = caller;
		}
	}
	called.state.battlers[called.who].called = called.id;
	called.state.aimedAt[called.who] = called.choice.target;
	return {};
}

// Copycat (battle-moves.md, Copycat): the last move any battler used, unless none was or it is on Metronome's
// list, which fails with no draw and a pass at the end; else that move as if chosen, at a foe drawn when it
// takes one.
Result<void> playCopycat(Context &c) {
	BattleState &s = c.state;
	const std::uint16_t copied = s.battleLast;
	const bool barred = copied == 0 || std::ranges::contains(c.data.uncallable, copied);
	if (barred) {
		Action a = actionOf(c, c.who);
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (auto p = played(copied, c.data); !p) {
		return fail(std::format("battle: Copycat called move {}, which is not played: {}", copied, p.error().message));
	}
	const Move &m = c.data.moves[copied];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]), sportsOn(std::span(s.battlers).first(s.count)));
	const std::uint8_t target = m.target == Target::Chosen ? pickFoe(s, c.who) : c.choice.target;
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = copied};
	return playCalled(calledContext, m, c.id);
}

// Assist (battle-moves-2.md, Assist): the moves of the user's party but itself, a fainted member's too, in the party's
// order, one entry a move slot, without 0 and Metronome's list; with none it fails, else one draw picks one, % the
// count, and it is played as if chosen, a foe drawn as Metronome's is. A party with a member the battle knows nothing of,
// as an egg, is refused.
Result<void> playAssist(Context &c) {
	BattleState &s = c.state;
	const Bench bench = benchOf(s, c.who);
	const bool beside = sharesParty(s, c.who);
	if (s.gravity != 0) {
		return fail("battle: Assist under Gravity is not measured");
	}
	std::vector<std::pair<std::uint8_t, std::array<std::uint16_t, 4>>> others;
	if (beside) {
		others.emplace_back(placeBeside(s, c.who), s.battlers[c.who ^ kSides].moves);
	}
	for (std::size_t i = 0; i < bench.count; ++i) {
		others.emplace_back(bench.place[i], bench.member[i].moves);
	}
	const auto &fallen = s.fallen[fallenParty(s, c.who)];
	for (std::size_t place = 0; place < fallen.size(); ++place) {
		if (fallen[place][0] != 0) {
			others.emplace_back(static_cast<std::uint8_t>(place), fallen[place]);
		}
	}
	if (bench.party > others.size() + 1) {
		return fail("battle: Assist with a party member the battle does not know is not measured");
	}
	std::ranges::sort(others, {}, [](const auto &member) { return member.first; });
	std::vector<std::uint16_t> candidates;
	for (const auto &[place, moves] : others) {
		std::ranges::copy_if(moves, std::back_inserter(candidates),
		                     [&](std::uint16_t move) { return move != 0 && !std::ranges::contains(c.data.uncallable, move); });
	}
	if (candidates.empty()) {
		Action a = actionOf(c, c.who);
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	const std::uint16_t called = candidates[s.rng.next() % candidates.size()];
	if (auto p = played(called, c.data); !p) {
		return fail(std::format("battle: Assist called move {}, which is not played: {}", called, p.error().message));
	}
	const Move &m = c.data.moves[called];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]),
	                          sportsOn(std::span(s.battlers).first(s.count)));
	const std::uint8_t target = m.target == Target::Chosen ? pickFoe(s, c.who) : c.choice.target;
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = called};
	return playCalled(calledContext, m, c.id);
}

// Mirror Move (battle-moves.md, Mirror Move): the last move with the mirror flag aimed at the user. With
// none, or one whose effect is on Encore's list, it fails with a pass; else the move is played as if chosen,
// a foe drawn as Metronome's is. A battler that came in during the battle, where the game's draws for a move
// used at it before are not measured, is refused.
Result<void> playMirrorMove(Context &c) {
	BattleState &s = c.state;
	if (s.arrived[c.who] != 0) {
		return fail("battle: Mirror Move by a battler that came in during the battle is not measured");
	}
	const std::uint16_t called = s.mirrored[c.who];
	const bool barred = called == 0 || called >= c.data.moves.size() ||
	                    std::ranges::any_of(kEncoreBarred, [&](MoveId id) {
		                    return raw(id) < c.data.moves.size() &&
		                           c.data.moves[raw(id)].effect == c.data.moves[called].effect;
	                    });
	if (barred) {
		Action a = actionOf(c, c.who);
		a.hit = false;
		c.turn.actions.push_back(a);
		pass(s);
		return {};
	}
	if (auto p = played(called, c.data); !p) {
		return fail(std::format("battle: Mirror Move called move {}, which is not played: {}", called,
		                        p.error().message));
	}
	const Move &m = c.data.moves[called];
	const Move used = sported(charged(hidden(m, s.battlers[c.who]), s.battlers[c.who]),
	                          sportsOn(std::span(s.battlers).first(s.count)));
	const std::uint8_t target = m.target == Target::Chosen ? pickFoe(s, c.who) : c.choice.target;
	Context calledContext{.state = s, .who = c.who, .choice = Choice{c.choice.slot, target, c.choice.passTo},
	                      .move = used, .data = c.data, .speedOrder = c.speedOrder, .turn = c.turn, .biding = false,
	                      .id = called};
	return playCalled(calledContext, m, c.id);
}

// Follow Me (battle-moves.md, Follow Me): no draw and no failure; the user's side takes it as its Follow Me
// user, the last one this turn, for the rest of the turn.
Result<void> playFollowMe(Context &c) {
	c.state.followed[c.who % kSides] = c.who;
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// The mark each self-marking move sets in its user's move-effect word (battle.md: Mud Sport; Water Sport;
// Aqua Ring; battle-moves.md, Ingrain).
constexpr std::array<std::pair<Effect, std::uint32_t>, 4> kMarks{{
	{Effect::MudSport, kMudSport},
	{Effect::WaterSport, kWaterSport},
	{Effect::AquaRing, kAquaRing},
	{Effect::Ingrain, kRooted},
}};

// Mud Sport, Water Sport and Aqua Ring (battle-moves.md, Mud Sport; Water Sport; Aqua Ring): no draw; it
// fails while its user carries the move's mark, else the mark is set.
Result<void> playMark(Context &c) {
	const auto found = std::ranges::find(kMarks, static_cast<Effect>(c.move.effect), &std::pair<Effect, std::uint32_t>::first);
	if (found == kMarks.end()) {
		return fail(std::format("battle: effect {} sets no mark", c.move.effect));
	}
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = (self.moveEffects & found->second) == 0;
	if (a.hit) {
		self.moveEffects |= found->second;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Magnet Rise (battle-moves.md, Magnet Rise): no draw; it fails while its turns run, or with Levitate; else
// five turns.
Result<void> playMagnetRise(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if ((self.moveEffects & kRooted) != 0) {
		return fail("battle: Magnet Rise by a battler rooted by Ingrain is not measured");
	}
	Action a = actionOf(c, c.who);
	a.hit = (self.counters & kRiseTurns) == 0 && self.ability != Ability::Levitate;
	if (a.hit) {
		self.moveEffects |= kMagnetRisen;
		self.counters |= kRiseStart;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Haze: no draw and no failure; every battler's stages back to neutral and Focus Energy cleared
// (battle-moves.md, Haze).
Result<void> playHaze(Context &c) {
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		c.state.battlers[b].stages.fill(kNeutralStage);
		c.state.battlers[b].condition &= ~kFocused;
	}
	Action a = actionOf(c, c.who);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Psych Up: no draw and no failure; the user takes the target's eight stages, and Focus Energy if the target
// has it (its own is kept). A pass for its message and one at the end (battle-moves.md, Psych Up).
Result<void> playPsychUp(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Battler &self = c.state.battlers[c.who];
	const Battler &foe = c.state.battlers[target];
	self.stages = foe.stages;
	self.condition |= foe.condition & kFocused;
	Action a = actionOf(c, target);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Power Swap and Guard Swap: no draw and no failure; the user and the target swap their Attack and Special Attack
// stages, or their Defence and Special Defence. A pass for its message and one at the end (battle-moves.md, Power
// Swap and Guard Swap).
Result<void> playSwap(Context &c) {
	const std::uint8_t target = aimAt(c.state, c.who, c.choice.target);
	Battler &self = c.state.battlers[c.who];
	Battler &foe = c.state.battlers[target];
	const auto stages =
	    c.move.effect == raw(Effect::PowerSwap) ? std::array{Attack, SpAttack} : std::array{Defence, SpDefence};
	for (const Stage k : stages) {
		std::swap(self.stages[k], foe.stages[k]);
	}
	Action a = actionOf(c, target);
	a.hit = true;
	pass(c.state);
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Belly Drum: no draw; it fails at Attack +6 or at half the maximum HP or less, else the user's Attack goes to +6 and
// it loses half its maximum HP. A pass if it takes and one at the end (battle-moves.md, Belly Drum).
Result<void> playBellyDrum(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::MagicGuard) {
		return fail("battle: Belly Drum with Magic Guard is not measured");
	}
	const auto half = static_cast<std::uint16_t>(self.maxHp / 2);
	Action a = actionOf(c, c.who);
	a.hit = self.stages[Attack] != kMaxStage && self.hp > half;
	if (a.hit) {
		self.stages[Attack] = kMaxStage;
		self.hp = static_cast<std::uint16_t>(self.hp - half);
		a.recoiled = half;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Focus Energy: no draw, a pass if it takes and one at the end; it fails while the user has it
// (battle-moves-2.md, Focus Energy).
Result<void> playFocus(Context &c) {
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = (self.condition & kFocused) == 0;
	if (a.hit) {
		self.condition |= kFocused;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Lucky Chant: no draw, a pass if it takes and one at the end; it fails while the side has it
// (battle-moves.md, Lucky Chant).
// Safeguard (battle-moves.md, Safeguard): no draw; five turns on the user's side, a pass if it takes and one
// at the end, as Lucky Chant; it fails while the side has it.
Result<void> playSafeguard(Context &c) {
	std::uint8_t &left = c.state.safeguard[c.who % kSides];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kSafeguardTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Wish (battle-moves.md, Wish): no draw; it fails while the user's place has one; a pass if it takes and one at
// the end, as Safeguard.
Result<void> playWish(Context &c) {
	std::uint8_t &left = c.state.wish[c.who];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kWishTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Camouflage (battle-moves.md, Camouflage): both the user's types become the one the battle's terrain gives; it fails
// for Multitype or when the user has that type already. No draws. A battle whose terrain is not known is refused.
Result<void> playCamouflage(Context &c) {
	if (c.state.terrain == kNoTerrain) {
		return fail("battle: Camouflage where the battle's terrain is not known");
	}
	Battler &user = c.state.battlers[c.who];
	const std::uint8_t type =
		c.data.camouflage[std::min<std::size_t>(c.state.terrain, kCamouflageTerrains - 1)];
	Action a = actionOf(c, c.who);
	a.hit = user.ability != Ability::Multitype && user.types[0] != type && user.types[1] != type;
	if (a.hit) {
		user.types = {type, type};
		user.moveEffects |= kTypeChanged;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Mist (battle-moves.md, Mist): as Safeguard, five turns on the user's side; it fails while the side has it.
Result<void> playMist(Context &c) {
	std::uint8_t &left = c.state.mist[c.who % kSides];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kMistTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Chatter (battle-moves.md, Chatter): plain damage, with no draw but by a foe Chatot (`secondary`). The
// player's Chatot is refused: its odds come from the cry the player recorded, which the engine does not keep.
Result<void> playChatter(Context &c) {
	if (c.state.battlers[c.who].species == kChatot && c.who % kSides == 0) {
		return fail("battle: Chatter by the player's Chatot is not measured");
	}
	return playDamage(c);
}

// Sandstorm, Sunny Day, Rain Dance and Hail (battle-moves.md, Sandstorm; Sunny Day; Rain Dance and Hail): no
// draw; five turn ends, or eight by its rock, of the move's weather in place of any other, a pass if it takes and one at the end; it
// fails while that weather is up, Cloud Nine or not.
Result<void> playWeather(Context &c) {
	BattleState &s = c.state;
	const Weather set = weatherSetBy(c.move.effect);
	Action a = actionOf(c, c.who);
	a.hit = s.weather != set;
	if (a.hit) {
		s.weather = set;
		s.weatherLeft = weatherTurns(heldBy(s.battlers[c.who], c.data.holds), set);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

namespace {

// Conversion 2's tries at the type table, each a draw modulo the table's raw rows, its two marks counted
// (battle-moves-2.md, Conversion 2).
constexpr std::uint32_t kConversionTries = 1000;
constexpr std::uint32_t kConversionRows = 112;
constexpr std::uint8_t kResistedMost = 5;  // a factor in tenths: resisted or no effect
// The effects of the two-turn moves, whose user still charging fails Conversion 2; and the moves whose type the
// engine does not keep as they are recorded (Struggle, Weather Ball, Judgment). Both are refused.
constexpr std::array<std::uint16_t, 10> kTwoTurnEffects{26, 39, 75, 145, 151, 155, 255, 256, 263, 272};
constexpr std::array<std::uint16_t, 3> kRetypedMoves{165, 311, 449};

// The type table's row at raw index `i`: the rows before the split mark, the mark, the rows after it, then the end
// mark. The marks' attacking types match no type.
std::optional<formats::move::TypeRow> rawRow(const formats::move::TypeTable &t, std::uint32_t i) {
	if (i < t.split) {
		return t.rows[i];
	}
	if (i > t.split && i - 1 < t.rows.size()) {
		return t.rows[i - 1];
	}
	return std::nullopt;
}

}  // namespace

// Conversion 2 (battle-moves-2.md, Conversion 2): it fails with Multitype or with no move aimed at the user on
// record. Else up to 1000 draws, each a row of the type table: the first row of the recorded type that it resists
// or is immune to, at a type the user does not have, gives the user that type. After 1000 misses, the first such row
// in table order, with no draw. A pass if it takes and one at the end.
Result<void> playConversion2(Context &c) {
	BattleState &s = c.state;
	Battler &user = s.battlers[c.who];
	const std::uint16_t last = s.aimedBy[c.who];
	if (last >= c.data.moves.size()) {
		return fail("battle: Conversion 2 after a hit by an unknown move");
	}
	const Move &by = c.data.moves[last];
	if (last != 0 && (std::ranges::contains(kTwoTurnEffects, by.effect) || std::ranges::contains(kRetypedMoves, last) ||
	                  by.effect == Effect::NaturalGift)) {
		return fail("battle: Conversion 2 after a two-turn move or a move of a changed type is not measured");
	}
	const auto fits = [&](const std::optional<formats::move::TypeRow> &row) {
		return row && row->attacker == s.aimedType[c.who] && row->factor <= kResistedMost && row->defender != user.types[0] &&
		       row->defender != user.types[1];
	};
	Action a = actionOf(c, c.who);
	std::optional<std::uint8_t> type;
	if (user.ability != Ability::Multitype && last != 0) {
		for (std::uint32_t i = 0; i < kConversionTries && !type; ++i) {
			const auto row = rawRow(c.data.types, s.rng.next() % kConversionRows);
			type = fits(row) ? std::optional(row->defender) : std::nullopt;
		}
		for (std::uint32_t i = 0; i < kConversionRows && !type; ++i) {
			const auto row = rawRow(c.data.types, i);
			type = fits(row) ? std::optional(row->defender) : std::nullopt;
		}
	}
	a.hit = type.has_value();
	if (a.hit) {
		user.types = {*type, *type};
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Stealth Rock (battle-moves.md, Stealth Rock): in a double battle, the foe pick's draw first, taken or not;
// rocks on the foes' side, a pass if it takes and one at the end, as Safeguard; it fails while they lie
// there.
Result<void> playStealthRock(Context &c) {
	bool &rocks = c.state.rocks[(c.who + 1u) % kSides];
	if (c.state.count == kDoubleCount) {
		c.state.rng.next();  // the foe it is aimed at, which changes nothing it does
	}
	Action a = actionOf(c, c.who);
	a.hit = !rocks;
	if (a.hit) {
		rocks = true;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

namespace {

// A layer on the foes' side: in a double battle the foe pick's draw, as Stealth Rock; a pass if it takes and one at the end; it
// fails at `most` layers.
Result<void> layOne(Context &c, std::uint8_t &layers, std::uint8_t most) {
	if (c.state.count == kDoubleCount) {
		c.state.rng.next();  // the foe it is aimed at, which changes nothing it does
	}
	Action a = actionOf(c, c.who);
	a.hit = layers < most;
	if (a.hit) {
		++layers;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

}  // namespace

// battle-moves-3.md, Toxic Spikes
Result<void> playToxicSpikes(Context &c) {
	return layOne(c, c.state.toxicSpikes[(c.who + 1u) % kSides], kToxicSpikesMost);
}

// battle-moves-4.md, Spikes
Result<void> playSpikes(Context &c) {
	return layOne(c, c.state.spikes[(c.who + 1u) % kSides], kSpikesMost);
}

// Tailwind (battle-moves.md, Tailwind): no draw; three turn ends on the user's side, a pass if it takes and
// one at the end, as Safeguard; it fails while the side has it.
Result<void> playTailwind(Context &c) {
	std::uint8_t &left = c.state.tailwind[c.who % kSides];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = kTailwindTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

Result<void> playChant(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = c.state.chant[c.who % 2] == 0;
	if (a.hit) {
		c.state.chant[c.who % 2] = kChantTurns;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Reflect and Light Screen: no draw, a pass if it takes and one at the end, as Lucky Chant; it fails while the side has
// it (battle-moves.md, Reflect and Light Screen).
Result<void> playScreen(Context &c) {
	const Screen screen = c.move.effect == Effect::Reflect ? kReflect : kLightScreen;
	std::uint8_t &left = c.state.screens[c.who % kSides][screen];
	Action a = actionOf(c, c.who);
	a.hit = left == 0;
	if (a.hit) {
		left = screenTurns(heldBy(c.state.battlers[c.who], c.data.holds));
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Morning Sun, Synthesis and Moonlight, and Recover's moves: no draw; the user heals half its maximum HP, a
// pass if it heals and one at the end; it fails at full HP (battle-moves.md, Morning Sun). Morning Sun's
// moves in sand, rain or hail heal a quarter, at least 1 (battle-moves.md, Sandstorm; Rain Dance and Hail),
// and in sun 20/30, at least 1 (battle-moves.md, Sunny Day).
Result<void> playMorningSun(Context &c) {
	Battler &self = c.state.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = self.hp < self.maxHp;
	if (a.hit) {
		const Weather w = c.move.effect == Effect::MorningSun ? weatherAt(c.state) : Weather::None;
		const std::uint32_t heal =
			w == Weather::None  ? std::uint32_t{self.maxHp} / kSunlessHealShare
			: w == Weather::Sun ? std::max<std::uint32_t>(self.maxHp * kSunHealTop / kSunHealShare, 1u)
			                    : std::max<std::uint32_t>(self.maxHp / kWeatherHealShare, 1u);
		a.drained = healed(self, heal);
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Rest (battle-moves.md, Rest): no draw. At full HP it fails; otherwise the user's other status is cleared,
// its sleep counter set to kRestSleep and its HP to the maximum. Insomnia, Vital Spirit, an uproar and a user
// already asleep are refused.
Result<void> playRest(Context &c) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Insomnia || self.ability == Ability::VitalSpirit) {
		return fail(std::format("battle: Rest with ability {} is not measured", self.ability));
	}
	if ((self.status & kSleepTurns) != 0) {
		return fail("battle: Rest by a battler asleep is not measured");
	}
	Action a = actionOf(c, c.who);
	const bool awake = keptAwake(c.state, self);  // battle-moves-3.md, Uproar
	a.hit = self.hp < self.maxHp && !awake;
	if (a.hit) {
		self.status = kRestSleep;
		self.hp = self.maxHp;
		pass(c.state);
	} else if (awake) {
		a.outcome = (self.condition & kUproarTurns) != 0 ? Outcome::Sleepless : Outcome::KeptUp;
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

}  // namespace pt::sim::battle
