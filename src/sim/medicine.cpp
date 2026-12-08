#include "sim/medicine.h"

#include <algorithm>
#include <array>
#include <cstddef>

#include "sim/battle/constants.h"

namespace pt::sim::medicine {

namespace {

// Each cure's bit, and the status bits it clears (battle/constants.h).
struct Cure {
	std::uint8_t bit;
	std::uint32_t clears;
};
constexpr std::array kCureBits{
	Cure{kSleepCure, battle::kSleepBits},
	Cure{kPoisonCure, battle::kPoisoned | battle::kBadlyPoisoned | battle::kToxicCounter},
	Cure{kBurnCure, battle::kBurned},
	Cure{kFreezeCure, battle::kFreezeBit},
	Cure{kParalysisCure, battle::kParalysed},
};
constexpr std::uint8_t kAllCures = kSleepCure | kPoisonCure | kBurnCure | kFreezeCure | kParalysisCure | kConfusionCure;
// What a cure finds on the member: poison counts the badly poisoned bit too.
constexpr std::uint32_t kPoisonFound = battle::kPoisoned | battle::kBadlyPoisoned;

std::uint32_t found(const Cure &c) { return c.bit == kPoisonCure ? kPoisonFound : c.clears; }

std::uint16_t restored(std::uint16_t hp, std::uint16_t maxHp, std::uint8_t amount) {
	constexpr std::uint32_t kHalf = 2, kQuarter = 4;
	const std::uint32_t points = amount == kAllHp	   ? maxHp
								 : amount == kHalfHp	   ? maxHp / kHalf
								 : amount == kQuarterHp ? maxHp / kQuarter
														: amount;
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(maxHp, hp + std::max<std::uint32_t>(points, 1)));
}

}  // namespace

bool played(const formats::item::Item &item) {
	const auto &p = item.partyParameters;
	if (!item.partyUse || item.fieldUse != kPartyMedicine) {
		return false;
	}
	for (std::size_t i = 0; i < p.size(); ++i) {
		const bool known = i == kCures || i == kKinds || i == kHpKinds || i == kHpAmount;
		if (!known && p[i] != 0) {
			return false;
		}
	}
	return (p[kCures] & ~kAllCures) == 0 && (p[kKinds] & ~kRevives) == 0 && (p[kHpKinds] & ~kRestoresHp) == 0 &&
		   (p[kCures] != 0 || p[kKinds] != 0 || p[kHpKinds] != 0);
}

std::optional<Effect> effect(const battle::Battler &member, const formats::item::Item &item) {
	if (!played(item) || member.egg) {
		return std::nullopt;
	}
	const auto &p = item.partyParameters;
	Effect out{member.hp, member.status};
	bool cures = false;
	for (const Cure &c : kCureBits) {
		if ((p[kCures] & c.bit) != 0 && (member.status & found(c)) != 0) {
			cures = true;
		}
	}
	const bool revives = (p[kKinds] & kRevives) != 0;
	const bool heals = (p[kHpKinds] & kRestoresHp) != 0;
	const bool revive = revives && member.hp == 0;
	const bool heal = !revives && heals && member.hp > 0 && member.hp < member.maxHp;
	if (!cures && !revive && !heal) {
		return std::nullopt;
	}
	for (const Cure &c : kCureBits) {
		if ((p[kCures] & c.bit) != 0) {
			out.status &= ~c.clears;
		}
	}
	if (revive || heal) {
		out.hp = restored(member.hp, member.maxHp, p[kHpAmount]);
	}
	return out;
}

}  // namespace pt::sim::medicine
