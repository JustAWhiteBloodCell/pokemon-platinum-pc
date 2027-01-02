// What held items do in a turn: as a hit lands, after a move and at the turn's end (battle-moves.md, Held items).

#include "sim/battle/held_acts.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "sim/battle/cures.h"
#include "sim/battle/effects_internal.h"

namespace pt::sim::battle {
namespace {

using enum HoldEffect;
using NoteKind = HeldNote::Kind;

// The berries that halve a hit of their type, by HoldEffect from ResistFire on.
constexpr std::array kResisted{Type::Fire,     Type::Water,  Type::Electric, Type::Grass, Type::Ice,  Type::Fighting,
                               Type::Poison,   Type::Ground, Type::Flying,   Type::Psychic, Type::Bug, Type::Rock,
                               Type::Ghost,    Type::Dragon, Type::Dark,     Type::Steel, Type::Normal};
constexpr std::uint32_t kResistShare = 2;

// The berries eaten low on HP that raise a stat, and those that heal and confuse a holder whose nature dislikes them.
struct Snack {
	HoldEffect effect;
	Stage stage;
};
constexpr std::array kPinchBerries{Snack{RaiseAttack, Attack}, Snack{RaiseDefence, Defence}, Snack{RaiseSpeed, Speed},
                                   Snack{RaiseSpAttack, SpAttack}, Snack{RaiseSpDefence, SpDefence}};
constexpr std::array kTasteBerries{Snack{HealSpicy, Attack}, Snack{HealDry, SpAttack}, Snack{HealSweet, Speed},
                                   Snack{HealBitter, SpDefence}, Snack{HealSour, Defence}};
constexpr int kAnyStatRise = 2;
constexpr std::uint32_t kTasteShare = 2;  // eaten at half the HP or less

// A nature lowers the stat of its number % 5, in this order, and raises the one of its number / 5.
constexpr std::array kNatureStats{Attack, Defence, Speed, SpAttack, SpDefence};
bool dislikes(const Battler &b, Stage stage) {
	const std::uint32_t nature = b.personality % (kNatureStats.size() * kNatureStats.size());
	const std::uint32_t up = nature / kNatureStats.size(), down = nature % kNatureStats.size();
	return up != down && kNatureStats[down] == stage;
}

constexpr std::uint32_t kLeftoversShare = 16, kSludgeLossShare = 8, kBarbLossShare = 8, kOrbLossShare = 10;

// Whether a berry takes a draw as it is eaten: which stat it raises, or how long it confuses.
bool drawsAsEaten(Hold hold) {
	return hold.effect == RaiseAny || std::ranges::contains(kTasteBerries, hold.effect, &Snack::effect);
}

std::uint16_t lose(Battler &b, std::uint32_t share) {
	const auto loss = static_cast<std::uint16_t>(std::min<std::uint32_t>(std::max<std::uint32_t>(b.maxHp / share, 1), b.hp));
	b.hp = static_cast<std::uint16_t>(b.hp - loss);
	return loss;
}

void eaten(BattleState &state, std::uint8_t who) {
	state.usedItem[who] = std::exchange(state.battlers[who].item, std::uint16_t{0});
}

// One of the berries `stages` of a holder raised by `rise`.
HeldNote raised(Battler &b, std::uint8_t who, Stage stage, int rise) {
	b.stages[stage] = static_cast<std::uint8_t>(std::min<int>(b.stages[stage] + rise, kMaxStage));
	return {.kind = NoteKind::Raises, .battler = who, .item = b.item, .what = stage, .amount = static_cast<std::uint8_t>(rise)};
}

// What a berry of a taste gives `who`, hungry or not.
HeldNote feeds(BattleState &state, std::uint8_t who, const Snack &taste, std::uint8_t parameter) {
	Battler &b = state.battlers[who];
	healed(b, std::max<std::uint32_t>(static_cast<std::uint32_t>(b.maxHp) / parameter, 1u));
	HeldNote note{.kind = NoteKind::Feeds, .battler = who, .item = b.item, .hp = b.hp};
	if (dislikes(b, taste.stage)) {
		note.what = static_cast<std::uint16_t>(std::ranges::find(kTasteBerries, taste.effect, &Snack::effect) - kTasteBerries.begin() + 1);
		note.amount = (b.condition & kConfusionTurns) == 0 && confuseTarget(state.rng, b, b) ? 1 : 0;
	}
	return note;
}

// The berry a holder low on HP eats, if this is one.
std::optional<HeldNote> lowBerry(BattleState &state, std::uint8_t who, Hold hold) {
	Battler &b = state.battlers[who];
	if (const auto *taste = std::ranges::find(kTasteBerries, hold.effect, &Snack::effect); taste != kTasteBerries.end()) {
		if (b.hp > b.maxHp / kTasteShare || hold.parameter == 0) {
			return std::nullopt;
		}
		return feeds(state, who, *taste, hold.parameter);
	}
	if (hold.parameter == 0 || b.hp > pinchLine(b, hold)) {
		return std::nullopt;
	}
	if (const auto *pinch = std::ranges::find(kPinchBerries, hold.effect, &Snack::effect); pinch != kPinchBerries.end()) {
		return b.stages[pinch->stage] < kMaxStage ? std::optional(raised(b, who, pinch->stage, 1)) : std::nullopt;
	}
	if (hold.effect == RaiseAny) {
		std::array<Stage, kNatureStats.size()> open{};
		const auto end = std::ranges::copy_if(kNatureStats, open.begin(), [&](Stage s) { return b.stages[s] < kMaxStage; }).out;
		const auto count = static_cast<std::uint32_t>(end - open.begin());
		return count != 0 ? std::optional(raised(b, who, open[state.rng.next() % count], kAnyStatRise)) : std::nullopt;
	}
	if (hold.effect == RaiseCritical && (b.condition & kFocused) == 0) {
		b.condition |= kFocused;
		return HeldNote{.kind = NoteKind::Pumps, .battler = who, .item = b.item};
	}
	if (hold.effect == Micle) {
		b.counters |= kAimed;
		return HeldNote{.kind = NoteKind::Aims, .battler = who, .item = b.item};
	}
	return std::nullopt;
}

// White Herb's lift of every lowered stage, Mental Herb's end of an infatuation, and Leppa Berry's PP for the first move without any.
std::optional<HeldNote> restores(Battler &b, std::uint8_t who, Hold hold, const Data &data) {
	if (hold.effect == WhiteHerb && std::ranges::any_of(b.stages, [](std::uint8_t s) { return s < kNeutralStage; })) {
		std::ranges::transform(b.stages, b.stages.begin(), [](std::uint8_t s) { return std::max(s, kNeutralStage); });
		return HeldNote{.kind = NoteKind::Restores, .battler = who, .item = b.item};
	}
	if (hold.effect == MentalHerb && (b.condition & kInfatuation) != 0) {
		b.condition &= ~kInfatuation;
		return HeldNote{.kind = NoteKind::Frees, .battler = who, .item = b.item};
	}
	if (hold.effect != RestorePp) {
		return std::nullopt;
	}
	for (std::size_t slot = 0; slot < b.moves.size(); ++slot) {
		const std::uint16_t move = b.moves[slot];
		if (move != 0 && move < data.moves.size() && b.pp[slot] == 0) {
			b.pp[slot] = static_cast<std::uint8_t>(std::min<unsigned>(hold.parameter, mostPp(data.moves[move].pp, b.ppUps[slot])));
			return HeldNote{.kind = NoteKind::Refills, .battler = who, .item = b.item, .what = move};
		}
	}
	return std::nullopt;
}

// What another's berry gives `who`, at any HP (battle-moves-3.md, Bug Bite and Pluck).
std::optional<HeldNote> savour(BattleState &state, std::uint8_t who, Hold hold, const Data &data) {
	Battler &b = state.battlers[who];
	const auto *taste = std::ranges::find(kTasteBerries, hold.effect, &Snack::effect);
	const bool heals = taste != kTasteBerries.end() || hold.effect == HealFlat || hold.effect == HealShare;
	if (heals && (b.hp >= b.maxHp || hold.parameter == 0)) {
		return std::nullopt;
	}
	if (taste != kTasteBerries.end()) {
		return feeds(state, who, *taste, hold.parameter);
	}
	if (heals) {
		healed(b, hold.effect == HealFlat ? hold.parameter : static_cast<std::uint32_t>(b.maxHp) * hold.parameter / kPercent);
		return HeldNote{.kind = NoteKind::Feeds, .battler = who, .hp = b.hp};
	}
	if (const auto *pinch = std::ranges::find(kPinchBerries, hold.effect, &Snack::effect); pinch != kPinchBerries.end()) {
		return b.stages[pinch->stage] < kMaxStage ? std::optional(raised(b, who, pinch->stage, 1)) : std::nullopt;
	}
	if (hold.effect == RaiseAny && std::ranges::any_of(kNatureStats, [&](Stage s) { return b.stages[s] < kMaxStage; })) {
		Stage drawn = Attack;
		do {
			drawn = kNatureStats[state.rng.next() % kNatureStats.size()];
		} while (b.stages[drawn] >= kMaxStage);
		return raised(b, who, drawn, kAnyStatRise);
	}
	if (hold.effect == RaiseCritical && (b.condition & kFocused) == 0) {
		b.condition |= kFocused;
		return HeldNote{.kind = NoteKind::Pumps, .battler = who};
	}
	return hold.effect == RestorePp ? restores(b, who, hold, data) : std::nullopt;
}

// A move's damage by `who`, over every target.
std::uint32_t dealtBy(std::uint8_t who, std::size_t from, const Turn &turn) {
	std::uint32_t dealt = 0;
	for (std::size_t i = from; i < turn.actions.size(); ++i) {
		dealt += turn.actions[i].battler == who ? turn.actions[i].damage : 0u;
	}
	return dealt;
}

// Shell Bell's share of the damage a move did, then Life Orb's price.
Result<void> afterDamage(BattleState &state, std::uint8_t who, std::size_t from, const Data &data, Turn &turn) {
	Battler &b = state.battlers[who];
	const Hold hold = heldBy(b, data.holds);
	const std::uint32_t dealt = dealtBy(who, from, turn);
	if (dealt == 0 || b.hp == 0) {
		return {};
	}
	const auto tell = [&](NoteKind kind) { tellHeld(turn, {.kind = kind, .battler = who, .item = b.item, .hp = b.hp}); };
	if (hold.effect == ShellBell && hold.parameter != 0 && b.hp < b.maxHp) {
		healed(b, std::max<std::uint32_t>(dealt / hold.parameter, 1));
		tell(NoteKind::Heals);
	}
	if (hold.effect == LifeOrb && b.ability != Ability::MagicGuard) {
		lose(b, kOrbLossShare);
		tell(NoteKind::Costs);
		return knockedOut(state, who, data, turn);
	}
	return {};
}

// The berries of a battler a move hurt: Enigma Berry after a super effective one, and Jaboca and Rowap Berry, which cost the
// user a share of its HP after a physical or a special one.
Result<void> struckBerry(BattleState &state, const Action &a, const Data &data, Turn &turn) {
	Battler &b = state.battlers[a.target], &user = state.battlers[a.battler];
	const Hold hold = heldBy(b, data.holds);
	if (a.damage == 0 || a.decoy != Decoy::None || a.target == a.battler || hold.parameter == 0 || a.move >= data.moves.size()) {
		return {};
	}
	const Move &move = data.moves[a.move];
	if (hold.effect == Enigma && b.hp > 0 && b.hp < b.maxHp && superEffective(move, b, data.types)) {
		healed(b, std::max<std::uint32_t>(std::uint32_t{b.maxHp} / hold.parameter, 1));
		tellHeld(turn, {.kind = NoteKind::Feeds, .battler = a.target, .item = b.item, .hp = b.hp});
		eaten(state, a.target);
		return {};
	}
	const bool answers = (hold.effect == Jaboca && move.kind == MoveKind::Physical) || (hold.effect == Rowap && move.kind == MoveKind::Special);
	if (!answers || user.hp == 0 || user.ability == Ability::MagicGuard) {
		return {};
	}
	lose(user, hold.parameter);
	tellHeld(turn, {.kind = NoteKind::Stings, .battler = a.battler, .item = b.item, .hp = user.hp, .other = a.target});
	eaten(state, a.target);
	return knockedOut(state, a.battler, data, turn);
}

}  // namespace

void tellEnd(Turn &turn, const BattleState &state, const HeldNote &note) {
	const Battler &b = state.battlers[note.battler];
	turn.ends.push_back({.kind = Turn::EndStep::Kind::Item, .battler = note.battler, .hp = b.hp, .maxHp = b.maxHp, .held = note});
}

void tellHeld(Turn &turn, const HeldNote &note) {
	turn.halts.push_back({.kind = Halt::Kind::Item, .battler = note.battler, .before = turn.actions.size(), .hp = note.hp, .held = note});
}

std::optional<HeldNote> heldCheck(BattleState &state, std::uint8_t who, const Data &data) {
	Battler &b = state.battlers[who];
	const Hold hold = heldBy(b, data.holds);
	if (b.hp == 0 || hold.effect == None) {
		return std::nullopt;
	}
	auto note = restores(b, who, hold, data);
	note = note ? note : lowBerry(state, who, hold);
	if (note) {
		eaten(state, who);
	}
	return note;
}

Result<void> afterMove(BattleState &state, std::uint8_t who, std::size_t from, const Data &data, Turn &turn) {
	// The items act before the move's last pass: it is taken back, and made again after them. In a single battle the holder a
	// Life Orb or a berry fells leaves neither that pass nor the faint's draw.
	const bool early = heldBy(state.battlers[who], data.holds).effect == LifeOrb ||
	                   std::ranges::any_of(std::span(state.battlers).first(state.count), [&](const Battler &b) {
		                   const Hold hold = heldBy(b, data.holds);
		                   return drawsAsEaten(hold) || hold.effect == Jaboca || hold.effect == Rowap;
	                   });
	if (early) {
		unpass(state);
	}
	const bool acted = state.battlers[who].hp > 0;
	if (auto r = afterDamage(state, who, from, data, turn); !r) {
		return r;
	}
	for (std::size_t i = from, end = turn.actions.size(); i < end; ++i) {
		if (auto r = struckBerry(state, turn.actions[i], data, turn); !r) {
			return r;
		}
	}
	std::array<bool, 4> checked{};
	const auto check = [&](std::uint8_t b) {
		if (b < state.count && !checked[b]) {
			checked[b] = true;
			turn.berried[b] = static_cast<std::uint16_t>(turn.berried[b] + heldHeal(state, b, data));
			if (const auto note = heldCheck(state, b, data)) {
				tellHeld(turn, *note);
			}
		}
	};
	check(who);
	for (std::size_t i = from; i < turn.actions.size(); ++i) {
		check(turn.actions[i].target);
	}
	const bool felled = acted && state.battlers[who].hp == 0 && state.count != kDoubleCount;
	turn.orbed[who] = felled;
	if (early && !felled) {
		pass(state);
	}
	eatCures(state, data, turn);
	return {};
}

Result<void> leftovers(BattleState &state, std::uint8_t who, const Data &data, Turn &turn) {
	Battler &b = state.battlers[who];
	const Hold hold = heldBy(b, data.holds);
	if (b.hp == 0 || (hold.effect != Leftovers && hold.effect != BlackSludge)) {
		return {};
	}
	const bool feeds = hold.effect == Leftovers || std::ranges::contains(b.types, raw(Type::Poison));
	if (feeds ? b.hp == b.maxHp : b.ability == Ability::MagicGuard) {
		return {};
	}
	if (feeds) {
		healed(b, std::max<std::uint32_t>(b.maxHp / kLeftoversShare, 1));
	} else {
		lose(b, kSludgeLossShare);
	}
	tellEnd(turn, state, {.kind = feeds ? NoteKind::Heals : NoteKind::Hurts, .battler = who, .item = b.item, .hp = b.hp});
	return feeds ? Result<void>{} : knockedOut(state, who, data, turn);
}

Result<void> orbs(BattleState &state, std::uint8_t who, const Data &data, Turn &turn) {
	Battler &b = state.battlers[who];
	const Hold hold = heldBy(b, data.holds);
	if (b.hp == 0) {
		return {};
	}
	if (hold.effect == StickyBarb && b.ability != Ability::MagicGuard) {
		lose(b, kBarbLossShare);
		tellEnd(turn, state, {.kind = NoteKind::Hurts, .battler = who, .item = b.item, .hp = b.hp});
		return knockedOut(state, who, data, turn);
	}
	const bool toxic = hold.effect == ToxicOrb;
	const std::uint32_t status = toxic ? kBadlyPoisoned : kBurned;
	if ((toxic || hold.effect == FlameOrb) && b.status == 0 && !guarded(state, who) && reaches(status, b, weatherAt(state), false)) {
		b.status = status;
		tellEnd(turn, state, {.kind = toxic ? NoteKind::Poisons : NoteKind::Burns, .battler = who, .item = b.item, .hp = b.hp});
	}
	return {};
}

void spendCustap(BattleState &state, std::uint8_t who, const Data &data) {
	if (heldBy(state.battlers[who], data.holds).effect == Custap) {
		eaten(state, who);
	}
}

bool chargesAtOnce(Context &c) {
	const Battler &b = c.state.battlers[c.who];
	if (heldBy(b, c.data.holds).effect != PowerHerb) {
		return false;
	}
	c.turn.actions.push_back(actionOf(c, c.who));
	tellHeld(c.turn, {.kind = NoteKind::Charges, .battler = c.who, .item = b.item, .what = static_cast<std::uint16_t>(hides(c.move) ? 1 : 0)});
	eaten(c.state, c.who);
	return true;
}

void returnsLove(Context &c, std::uint8_t target) {
	Battler &self = c.state.battlers[c.who];
	const Battler &holder = c.state.battlers[target];
	if (heldBy(holder, c.data.holds).effect != DestinyKnot || (self.condition & kInfatuation) != 0 || self.ability == Ability::Oblivious ||
	    !attracted(self, holder, c.data)) {
		return;
	}
	self.condition |= kInfatuatedBy << target;
	tellHeld(c.turn, {.kind = NoteKind::Endears, .battler = target, .item = holder.item, .other = c.who});
}

void countAgain(Battler &b, Hold hold, std::uint16_t id, std::uint16_t previous) {
	const std::uint32_t times = (b.counters & kAgainTimes) / kAgain;
	b.counters &= ~kAgainTimes;
	if (hold.effect == Metronome && id == previous) {
		b.counters |= std::min(times + 1, kAgainMost) * kAgain;
	}
}

std::uint16_t resisted(Context &c, std::uint8_t target, const Move &struck, std::uint16_t damage) {
	const Battler &b = c.state.battlers[target];
	const Hold hold = heldBy(b, c.data.holds);
	if (hold.effect < ResistFire || hold.effect > ResistNormal) {
		return damage;
	}
	const Type type = kResisted[std::size_t{raw(hold.effect)} - raw(ResistFire)];
	if (struck.type != type || (type != Type::Normal && !superEffective(struck, b, c.data.types))) {
		return damage;
	}
	tellHeld(c.turn, {.kind = NoteKind::Weakens, .battler = target, .item = b.item, .what = c.id});
	eaten(c.state, target);
	return static_cast<std::uint16_t>(std::max<std::uint32_t>(damage / kResistShare, 1));
}

bool bandHolds(Context &c, std::uint8_t target) {
	const Hold hold = heldBy(c.state.battlers[target], c.data.holds);
	return hold.effect == FocusBand && c.state.rng.next() % kPercent < hold.parameter;
}

bool hangsOn(Context &c, std::uint8_t target, bool banded) {
	const Battler &b = c.state.battlers[target];
	const Hold hold = heldBy(b, c.data.holds);
	if (c.hung == target) {
		return true;  // it holds through the other strikes of the move
	}
	const bool sash = hold.effect == FocusSash && b.hp == b.maxHp;
	if (!sash && !banded) {
		return false;
	}
	tellHeld(c.turn, {.kind = NoteKind::HangsOn, .battler = target, .item = b.item});
	c.hung = target;
	if (sash) {
		eaten(c.state, target);
	}
	return true;
}

void kingsRock(Context &c, std::uint8_t target, const Action &a) {
	constexpr std::uint8_t kFlinchFlag = 0x20;  // of a move's flags: King's Rock works with it
	const Hold hold = heldBy(c.state.battlers[c.who], c.data.holds);
	if (hold.effect != KingsRock || a.damage == 0) {
		return;
	}
	const bool passes = c.state.rng.next() % kPercent < hold.parameter;
	const Battler &b = c.state.battlers[target];
	if (passes && (c.move.flags & kFlinchFlag) != 0 && b.hp > 0 && b.ability != Ability::InnerFocus) {
		c.turn.flinched[target] = true;
	}
}

Result<void> takeItem(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const std::uint16_t item = foe.item;
	const bool knocks = c.move.effect == Effect::KnockOff;
	const bool fixed = foe.ability == Ability::Multitype || item == kGriseousOrb;
	if (item == 0 || item >= c.data.holds.size() || a.decoy != Decoy::None || (knocks ? fixed : item < kFirstBerry || item > kLastBerry)) {
		return {};
	}
	a.taken = Action::Taken{.item = item, .kept = foe.ability == Ability::StickyHold && self.ability != Ability::MoldBreaker};
	if (a.taken->kept) {
		return {};
	}
	foe.item = 0;
	if (knocks) {
		s.knocked[target % kSides] = static_cast<std::uint8_t>(s.knocked[target % kSides] | 1u << benchOf(s, target).out);
		return {};
	}
	if (self.hp == 0 || self.ability == Ability::Klutz || (self.counters & kEmbargoTurns) != 0) {
		return {};
	}
	const Hold hold{static_cast<HoldEffect>(c.data.holds[item][0]), c.data.holds[item][1]};
	if (auto halt = cured(self, hold.effect)) {
		halt->battler = c.who;
		halt->before = c.turn.actions.size();
		halt->item = item;
		halt->bitten = true;
		c.turn.halts.push_back(*halt);
	} else if (auto note = savour(s, c.who, hold, c.data)) {
		note->item = item;
		tellHeld(c.turn, *note);
		c.turn.halts.back().bitten = true;
	}
	return {};
}

}  // namespace pt::sim::battle
