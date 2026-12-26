// A status that ends by a held berry, by Shed Skin or by Hydration (battle-moves.md, Held items; battle.md, Shed Skin and
// Hydration).

#include "sim/battle/cures.h"

#include <algorithm>
#include <array>
#include <utility>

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

}  // namespace

void eatCures(BattleState &state, const Data &data, Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		const auto cure = std::ranges::find(kCures, holdOf(x.item, data), &Cure::effect);
		if (cure == kCures.end() || x.hp == 0 || (x.counters & kEmbargoTurns) != 0) {
			continue;
		}
		const std::uint32_t ended = x.status & cure->status;
		const bool calmed = cure->calms && (x.condition & kConfusionTurns) != 0;
		if (ended == 0 && !calmed) {
			continue;
		}
		x.status &= ~ended;
		if (calmed) {
			x.condition &= ~kConfusionTurns;
		}
		turn.halts.push_back({.kind = Halt::Kind::Eats, .battler = b, .before = turn.actions.size(), .item = x.item, .cured = ended, .calmed = calmed});
		state.usedItem[b] = std::exchange(x.item, std::uint16_t{0});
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
