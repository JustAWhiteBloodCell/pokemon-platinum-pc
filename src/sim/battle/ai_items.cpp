// Trainer AI: the trainer's bag items, chosen before its move and used in its place (battle.md, The trainer's
// items).

#include "sim/battle/ai_internal.h"
#include "sim/battle/party.h"

#include <algorithm>
#include <array>
#include <bit>
#include <format>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// The party-use bytes the decision and the use read (items.md, Party use).
constexpr std::size_t kCuresByte = 0, kHealsByte = 5, kAmountByte = 13, kFriendshipBytes = 15;
constexpr std::uint8_t kHealsHp = 0x04, kGuardSpec = 0x80;
constexpr std::uint16_t kFullRestore = 23;
constexpr std::uint8_t kWholeHp = 255;  // an amount that heals all of it
constexpr std::uint32_t kLowShare = 4;  // below a quarter of the maximum HP

// The cures of byte 0, each with the status bits it clears; confusion is read from the condition word.
struct Cure {
	std::uint8_t bit;
	std::uint32_t status;
};
constexpr std::array<Cure, 5> kCures{{{0x01, kSleepBits},
                                      {0x02, kPoisoned | kBadlyPoisoned | kToxicCounter},
                                      {0x04, kBurned},
                                      {0x08, kFreezeBit},
                                      {0x10, kParalysed}}};
constexpr std::uint8_t kConfusionCure = 0x20, kAnyCure = 0x3F;

// The X items' stages, by stat: the nibble of the party-use bytes that holds it (byte 1 high, byte 2 low and
// high, byte 3 low and high, byte 4 low).
struct Boost {
	Stage stat;
	std::size_t byte;
	bool high;
};
constexpr std::array<Boost, 6> kBoosts{{{Attack, 1, true},
                                        {Defence, 2, false},
                                        {SpAttack, 2, true},
                                        {SpDefence, 3, false},
                                        {Speed, 3, true},
                                        {Accuracy, 4, false}}};

std::uint8_t nibble(const std::array<std::uint8_t, 18> &use, const Boost &b) {
	return b.high ? use[b.byte] >> 4 : use[b.byte] & 0x0F;
}

const std::array<std::uint8_t, 18> &useOf(std::uint16_t item, const Data &data) {
	static constexpr std::array<std::uint8_t, 18> kNone{};
	return item < data.partyUse.size() ? data.partyUse[item] : kNone;
}

// The cures of `use` that `b` needs.
std::uint8_t needed(const std::array<std::uint8_t, 18> &use, const Battler &b) {
	std::uint8_t out = 0;
	for (const Cure &c : kCures) {
		if ((use[kCuresByte] & c.bit) != 0 && (b.status & c.status) != 0) {
			out |= c.bit;
		}
	}
	if ((use[kCuresByte] & kConfusionCure) != 0 && (b.condition & kConfusionTurns) != 0) {
		out |= kConfusionCure;
	}
	return out;
}

// Whether the trainer uses `item` on `b`, by the first test that fits it: the Full Restore below a quarter
// of the maximum HP; an HP item below a quarter, or with more missing than it heals; a cure the battler
// needs; an X item or Guard Spec. on the battler's first turn out.
Result<bool> wanted(std::uint16_t item, const Battler &b, bool firstTurn, const Data &data) {
	const std::array<std::uint8_t, 18> &use = useOf(item, data);
	const bool low = b.hp != 0 && b.hp < b.maxHp / kLowShare;
	if (item == kFullRestore) {
		return low;
	}
	if ((use[kHealsByte] & kHealsHp) != 0) {
		return b.hp != 0 && (low || b.maxHp - b.hp > use[kAmountByte]);
	}
	if ((use[kCuresByte] & kAnyCure) != 0) {
		// Only the first of what it cures counts: a Full Heal is for sleep alone (battle.md, The trainer's items).
		const auto cures = static_cast<std::uint8_t>(use[kCuresByte] & kAnyCure);
		return (needed(use, b) & (cures & -cures)) != 0;
	}
	if (firstTurn && !trainerItemPlayed(item, data)) {
		return fail(std::format("battle: the trainer's item {} is not measured", item));
	}
	return firstTurn && std::ranges::any_of(kBoosts, [&](const Boost &k) { return nibble(use, k) != 0; });
}

}  // namespace

bool trainerItemPlayed(std::uint16_t item, const Data &data) {
	const std::array<std::uint8_t, 18> &use = useOf(item, data);
	if (item == kFullRestore || (use[kHealsByte] & kHealsHp) != 0 || (use[kCuresByte] & kAnyCure) != 0) {
		return true;
	}
	const bool boosts = std::ranges::any_of(kBoosts, [&](const Boost &k) { return nibble(use, k) != 0; });
	return boosts && (use[kCuresByte] & kGuardSpec) == 0;
}

Result<std::optional<std::uint16_t>> trainerItem(BattleState &state, const Data &data, std::uint8_t battler) {
	const bool second = battler == 3;
	const Battler &self = state.battlers[battler];
	auto &items = second ? state.secondItems : state.trainerItems;
	const std::size_t had = second ? state.secondItemCount : state.trainerItemCount;
	const auto &reserve = second ? state.secondReserve : state.reserve;
	const std::size_t reserves = second ? state.secondReserves : state.reserves;
	std::size_t living = self.hp != 0 ? 1U : 0U;
	for (std::size_t k = 0; k < reserves; ++k) {
		living += reserve[k].hp != 0 ? 1U : 0U;
	}
	const bool firstTurn = state.arrived[battler] == state.turns;
	std::optional<std::uint16_t> used;
	// Each slot that passes is spent, a later one over an earlier: two alike are spent on one use.
	for (std::size_t k = 0; k < items.size(); ++k) {
		const std::uint16_t item = items[k];
		if (item == 0 || (k > 0 && living + k > had + 1)) {
			continue;
		}
		auto passes = wanted(item, self, firstTurn, data);
		if (!passes) {
			return std::unexpected(passes.error());
		}
		if (*passes) {
			used = item;
			items[k] = 0;
		}
	}
	return used;
}

Result<void> useItem(Battler &b, std::uint16_t item, const Data &data) {
	const std::array<std::uint8_t, 18> &use = useOf(item, data);
	if (item == kFullRestore) {
		b.hp = b.maxHp;
		b.status = 0;
		b.condition &= ~kConfusionTurns;
		return {};
	}
	if ((use[kHealsByte] & kHealsHp) != 0) {
		const auto missing = static_cast<std::uint16_t>(b.maxHp - b.hp);
		b.hp = static_cast<std::uint16_t>(b.hp + (use[kAmountByte] == kWholeHp
		                                              ? missing
		                                              : std::min<std::uint16_t>(use[kAmountByte], missing)));
		return {};
	}
	const std::uint8_t cures = needed(use, b);
	if (cures != 0) {
		for (const Cure &c : kCures) {
			if ((cures & c.bit) != 0) {
				b.status &= ~c.status;
			}
		}
		if ((cures & kConfusionCure) != 0) {
			b.condition &= ~kConfusionTurns;
		}
		return {};
	}
	for (const Boost &k : kBoosts) {
		b.stages[k.stat] = static_cast<std::uint8_t>(std::min<int>(b.stages[k.stat] + nibble(use, k), kMaxStage));
	}
	// An X item raises the friendship too (battle.md, The trainer's items).
	std::array<int, 3> steps{};
	for (std::size_t band = 0; band < steps.size(); ++band) {
		steps[band] = static_cast<std::int8_t>(use[kFriendshipBytes + band]);
	}
	b.friendship = befriended(b.friendship, steps);
	return {};
}

Turn::Aid aidOf(std::uint8_t b, const Battler &before, const Battler &after, std::uint16_t item, const Data &data) {
	const std::array<std::uint8_t, 18> &use = useOf(item, data);
	const auto ended = [&](std::uint32_t bits) { return (before.condition & bits) != 0 && (after.condition & bits) == 0; };
	Turn::Aid aid{.item = item, .battler = b, .hp = after.hp, .cured = before.status & ~after.status,
	              .calmed = ended(kConfusionTurns), .unloved = ended(kInfatuation),
	              .broad = std::popcount(static_cast<std::uint8_t>(use[kCuresByte] & kAnyCure)) > 1,
	              .heals = (use[kHealsByte] & kHealsHp) != 0 || item == kFullRestore,
	              .focuses = (after.condition & ~before.condition & kFocused) != 0};
	for (const Boost &k : kBoosts) {
		if (after.stages[k.stat] > before.stages[k.stat]) {
			aid.raised = k.stat;
			break;
		}
	}
	return aid;
}

}  // namespace pt::sim::battle
