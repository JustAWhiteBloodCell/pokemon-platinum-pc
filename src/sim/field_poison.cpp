#include "sim/field_poison.h"

#include "sim/battle/constants.h"
#include "sim/battle/party.h"

namespace pt::sim::poison {
namespace {

constexpr std::uint32_t kPoisonBits = battle::kPoisoned | battle::kBadlyPoisoned;

bool poisoned(const battle::Battler &member) {
	return !member.egg && member.hp > 0 && (member.status & kPoisonBits) != 0;
}

}  // namespace

bool atEnd(const battle::Battler &member) { return member.hp == 1 && (member.status & kPoisonBits) != 0; }

bool cure(battle::Battler &member) {
	if (!atEnd(member)) {
		return false;
	}
	member.status = 0;
	return true;
}

std::vector<std::uint8_t> ends(const std::vector<battle::Battler> &party) {
	std::vector<std::uint8_t> out;
	for (const battle::Battler &member : party) {
		out.push_back(atEnd(member) ? 1 : 0);
	}
	return out;
}

Hurt step(std::vector<battle::Battler> &party, std::uint16_t &count) {
	count = static_cast<std::uint16_t>((count + 1) % kStride);
	if (count != 0) {
		return Hurt::None;
	}
	bool hurt = false, end = false;
	for (battle::Battler &member : party) {
		if (!poisoned(member)) {
			continue;
		}
		hurt = true;
		if (member.hp > 1) {
			--member.hp;
		}
		// At 1 HP now, also when it was 1 before the step (docs/re/field-movement.md, Poison).
		if (member.hp == 1) {
			end = true;
			member.friendship = battle::befriended(member.friendship, kAtEndFriendship);
		}
	}
	return end ? Hurt::AtEnd : hurt ? Hurt::Shake : Hurt::None;
}

}  // namespace pt::sim::poison
