#include "sim/medicine.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>

#include "sim/battle/constants.h"
#include "sim/battle/party.h"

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

}  // namespace

std::uint16_t restored(std::uint16_t hp, std::uint16_t maxHp, std::uint8_t amount) {
	constexpr std::uint32_t kHalf = 2, kQuarter = 4;
	const std::uint32_t points = amount == kAllHp	   ? maxHp
								 : amount == kHalfHp	   ? maxHp / kHalf
								 : amount == kQuarterHp ? maxHp / kQuarter
														: amount;
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(maxHp, hp + std::max<std::uint32_t>(points, 1)));
}

std::optional<std::size_t> effortStat(const formats::item::Item &item) {
	const auto &p = item.partyParameters;
	for (std::size_t stat = 0; stat + 1 < kEffortStats; ++stat) {
		if ((p[kHpKinds] & kFirstEffortBit << stat) != 0) {
			return stat;
		}
	}
	return (p[kFriendKinds] & kLastEffortBit) != 0 ? std::optional(kEffortStats - 1) : std::nullopt;
}

bool picksMove(const formats::item::Item &item) {
	const auto &p = item.partyParameters;
	return (p[kHpKinds] & kOnePp) != 0 || (p[kPpUpKinds] & (kPpUp | kPpMax)) != 0;
}

bool evolves(const formats::item::Item &item) {
	return item.partyUse && item.fieldUse == kEvolutionItem && (item.partyParameters[kKinds] & kEvolves) != 0;
}

bool raisesLevel(const formats::item::Item &item) {
	return item.partyUse && item.fieldUse == kPartyMedicine && (item.partyParameters[kKinds] & kRaisesLevel) != 0;
}

int friendshipStep(const battle::Battler &member, const formats::item::Item &item) {
	constexpr std::uint8_t kFirstBand = 0x02;
	const auto &p = item.partyParameters;
	std::array<int, 3> steps{};
	for (std::size_t band = 0; band < steps.size(); ++band) {
		steps[band] = (p[kFriendKinds] & kFirstBand << band) != 0 ? static_cast<std::int8_t>(p[kFriendSteps + band]) : 0;
	}
	return battle::befriended(member.friendship, steps) - member.friendship;
}

bool wholeParty(const formats::item::Item &item) { return (item.partyParameters[kKinds] & kWholeParty) != 0; }

bool played(const formats::item::Item &item) {
	constexpr std::uint8_t kEffortBits = 0xF8;
	const auto &p = item.partyParameters;
	if (!item.partyUse || (item.fieldUse != kPartyMedicine && item.fieldUse != kPartyBerry)) {
		return false;
	}
	for (std::size_t i = 0; i < p.size(); ++i) {
		const bool known = i == kCures || i == kKinds || i >= kPpUpKinds;
		if (!known && p[i] != 0) {
			return false;
		}
	}
	return (p[kCures] & ~kAllCures) == 0 && (p[kPpUpKinds] & ~(kPpUp | kPpMax)) == 0 && (p[kKinds] & ~(kRevives | kWholeParty)) == 0 &&
		   (p[kHpKinds] & ~(kRestoresHp | kOnePp | kEveryPp | kEffortBits)) == 0 && (p[kFriendKinds] & ~(kLastEffortBit | kBefriends)) == 0 &&
		   (p[kCures] != 0 || p[kKinds] != 0 || p[kPpUpKinds] != 0 || p[kHpKinds] != 0 || effortStat(item));
}

namespace {

// The member's effort value of `stat` after a change of `amount`.
std::uint8_t trained(const battle::Battler &member, std::size_t stat, int amount) {
	const int now = member.effort[stat];
	if (amount < 0) {
		return static_cast<std::uint8_t>(now > kItemEffort ? kItemEffort : std::max(now + amount, 0));
	}
	const int all = std::accumulate(member.effort.begin(), member.effort.end(), 0);
	const int room = std::max(std::min(kItemEffort - now, kAllEffort - all), 0);
	return static_cast<std::uint8_t>(now + std::min(amount, room));
}

}  // namespace

std::optional<Effect> effect(const battle::Battler &member, const formats::item::Item &item, const MovePp &moves) {
	if (!played(item) || member.egg) {
		return std::nullopt;
	}
	const auto &p = item.partyParameters;
	Effect out{member.hp, member.status, member.effort, member.pp, member.ppUps, friendshipStep(member, item)};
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
	const auto stat = effortStat(item);
	bool trains = false;
	if (stat) {
		const int amount = static_cast<std::int8_t>(p[kEffortAmounts + *stat]);
		out.effort[*stat] = trained(member, *stat, amount);
		trains = out.effort != member.effort || (amount < 0 && out.friendship > 0);
	}
	for (std::size_t slot = 0; slot < kMoves; ++slot) {
		const std::uint8_t base = moves.base[slot], ups = member.ppUps[slot], most = battle::mostPp(base, ups);
		const bool picked = slot == moves.slot;
		const bool restores = (p[kHpKinds] & kEveryPp) != 0 || ((p[kHpKinds] & kOnePp) != 0 && picked);
		if (restores && member.moves[slot] != 0 && member.pp[slot] < most) {
			const int points = p[kPpAmount] == kAllPp ? most : p[kPpAmount];
			out.pp[slot] = static_cast<std::uint8_t>(std::min<int>(member.pp[slot] + points, most));
		}
		const bool raises = (p[kPpUpKinds] & (kPpUp | kPpMax)) != 0 && picked;
		if (raises && member.moves[slot] != 0 && ups < battle::kPpUpsMost && base >= kFewestPp) {
			const bool all = (p[kPpUpKinds] & kPpMax) != 0;
			out.ppUps[slot] = all ? battle::kPpUpsMost : static_cast<std::uint8_t>(ups + 1);
			out.pp[slot] = static_cast<std::uint8_t>(member.pp[slot] + battle::mostPp(base, out.ppUps[slot]) - most);
		}
	}
	if (!cures && !revive && !heal && !trains && out.pp == member.pp && out.ppUps == member.ppUps) {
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
