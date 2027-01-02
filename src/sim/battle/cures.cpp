// A status that ends by a held berry or by an ability (battle-moves.md, Held items; battle.md, Shed Skin and Hydration; What
// keeps a status off).

#include "sim/battle/cures.h"

#include <algorithm>
#include <array>
#include <utility>

#include "sim/battle/held_items.h"

namespace pt::sim::battle {

namespace {

constexpr std::uint32_t kAnyPoison = kPoisoned | kBadlyPoisoned | kToxicCounter;
constexpr std::uint32_t kShedChance = 3, kShedOf = 10;

struct Cure {
	HoldEffect effect;
	std::uint32_t status;  // the bits it ends
	bool calms;            // and confusion
};
constexpr std::array kCures{
	Cure{HoldEffect::CureParalysis, kParalysed, false},
	Cure{HoldEffect::CureSleep, kSleepBits, false},
	Cure{HoldEffect::CurePoison, kAnyPoison, false},
	Cure{HoldEffect::CureBurn, kBurned, false},
	Cure{HoldEffect::CureFreeze, kFreezeBit, false},
	Cure{HoldEffect::CureConfusion, 0, true},
	Cure{HoldEffect::CureAll, kSleepBits | kAnyPoison | kBurned | kFreezeBit | kParalysed, true},
};

// The abilities that end, on their holder, what they keep off.
struct Soothing {
	Ability ability;
	std::uint32_t status, condition;
};
constexpr std::array kSoothing{
	Soothing{Ability::Limber, kParalysed, 0},      Soothing{Ability::Insomnia, kSleepBits, 0},
	Soothing{Ability::VitalSpirit, kSleepBits, 0}, Soothing{Ability::Immunity, kAnyPoison, 0},
	Soothing{Ability::WaterVeil, kBurned, 0},      Soothing{Ability::OwnTempo, 0, kConfusionTurns},
	Soothing{Ability::Oblivious, 0, kInfatuation},
};

void soothe(Battler &x, std::uint8_t b, Turn &turn) {
	const auto row = std::ranges::find(kSoothing, static_cast<Ability>(x.ability), &Soothing::ability);
	if (row == kSoothing.end() || x.hp == 0 || ((x.status & row->status) == 0 && (x.condition & row->condition) == 0)) {
		return;
	}
	turn.halts.push_back({.kind = Halt::Kind::Soothed, .battler = b, .before = turn.actions.size(), .cured = x.status & row->status,
	                      .calmed = (x.condition & kConfusionTurns & row->condition) != 0});
	x.status &= ~row->status;
	x.condition &= ~row->condition;
}

}  // namespace

std::optional<Halt> cured(Battler &x, HoldEffect berry) {
	const auto cure = std::ranges::find(kCures, berry, &Cure::effect);
	if (cure == kCures.end() || x.hp == 0) {
		return std::nullopt;
	}
	const std::uint32_t ended = x.status & cure->status;
	const bool calmed = cure->calms && (x.condition & kConfusionTurns) != 0;
	if (ended == 0 && !calmed) {
		return std::nullopt;
	}
	x.status &= ~ended;
	x.condition &= calmed ? ~kConfusionTurns : ~std::uint32_t{0};
	return Halt{.kind = Halt::Kind::Eats, .cured = ended, .calmed = calmed};
}

void eatCures(BattleState &state, const Data &data, Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		soothe(x, b, turn);
		auto halt = cured(x, heldBy(x, data.holds).effect);
		if (!halt) {
			continue;
		}
		halt->battler = b;
		halt->before = turn.actions.size();
		halt->item = state.usedItem[b] = std::exchange(x.item, std::uint16_t{0});
		turn.halts.push_back(*halt);
	}
}

void cureByAbility(BattleState &state, std::uint8_t b, Ability ability, Turn &turn) {
	Battler &x = state.battlers[b];
	if (x.ability != ability || x.hp == 0 || x.status == 0) {
		return;
	}
	if (ability == Ability::ShedSkin && state.rng.next() % kShedOf >= kShedChance) {
		return;
	}
	turn.ends.push_back({.kind = Turn::EndStep::Kind::Cured, .battler = b, .hp = x.hp, .cured = std::exchange(x.status, 0u)});
}

}  // namespace pt::sim::battle
