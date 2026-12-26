#include "sim/battle_medicine.h"

#include <algorithm>
#include <cstddef>

#include "sim/battle/constants.h"
#include "sim/battle/party.h"
#include "sim/medicine.h"

namespace pt::sim::battle_medicine {
namespace {

using battle::Battler;
using Bytes = std::array<std::uint8_t, 18>;

// The party-use bytes past those medicine.h names.
constexpr std::uint8_t kInfatuationCure = 0x40, kGuards = 0x80;  // byte 0
constexpr std::size_t kFocusByte = 4;
constexpr std::uint8_t kFocusBits = 0x30, kLowBits = 0x0F, kHighBits = 0xF0;
constexpr std::array<std::uint8_t, 3> kFriendshipBits{0x02, 0x04, 0x08};  // by band of friendship

// The member's battler while it is out, else none.
Battler *out(const Patient &p) {
	return p.battle != nullptr ? &p.battle->battlers[p.battler] : nullptr;
}
// The member as it stands: the battler while it is out.
Battler &now(const Patient &p) {
	Battler *b = out(p);
	return b != nullptr ? *b : p.entry;
}

struct Cure {
	std::uint8_t bit;
	std::uint32_t found, clears;
};
constexpr std::array kStatusCures{
	Cure{medicine::kSleepCure, battle::kSleepBits, battle::kSleepBits},
	Cure{medicine::kPoisonCure, battle::kPoisoned | battle::kBadlyPoisoned,
		 battle::kPoisoned | battle::kBadlyPoisoned | battle::kToxicCounter},
	Cure{medicine::kBurnCure, battle::kBurned, battle::kBurned},
	Cure{medicine::kFreezeCure, battle::kFreezeBit, battle::kFreezeBit},
	Cure{medicine::kParalysisCure, battle::kParalysed, battle::kParalysed},
};
// The ones only a battler that is out has.
constexpr std::array kConditionCures{
	Cure{medicine::kConfusionCure, battle::kConfusionTurns, battle::kConfusionTurns},
	Cure{kInfatuationCure, battle::kInfatuation, battle::kInfatuation},
};

bool cures(Patient &p, const Bytes &bytes, const battle::Data &) {
	bool acted = false;
	Battler *fighting = out(p);
	for (const Cure &c : kStatusCures) {
		if ((bytes[medicine::kCures] & c.bit) != 0 && (now(p).status & c.found) != 0) {
			now(p).status &= ~c.clears;
			p.entry.status &= ~c.clears;
			acted = true;
		}
	}
	for (const Cure &c : kConditionCures) {
		if (fighting != nullptr && (bytes[medicine::kCures] & c.bit) != 0 && (fighting->condition & c.found) != 0) {
			fighting->condition &= ~c.clears;
			acted = true;
		}
	}
	return acted;
}

bool guards(Patient &p, const Bytes &bytes, const battle::Data &) {
	if ((bytes[medicine::kCures] & kGuards) == 0 || p.battle == nullptr) {
		return false;
	}
	std::uint8_t &mist = p.battle->mist[p.battler % battle::kSides];
	if (mist != 0) {
		return false;
	}
	mist = battle::kMistTurns;
	return true;
}

struct StageBits {
	std::size_t byte;
	std::uint8_t mask;
	battle::Stage stage;
};
constexpr std::array kStages{
	StageBits{1, kHighBits, battle::Attack},	 StageBits{2, kLowBits, battle::Defence},
	StageBits{2, kHighBits, battle::SpAttack}, StageBits{3, kLowBits, battle::SpDefence},
	StageBits{3, kHighBits, battle::Speed},	 StageBits{4, kLowBits, battle::Accuracy},
};

bool raises(Patient &p, const Bytes &bytes, const battle::Data &) {
	Battler *fighting = out(p);
	if (fighting == nullptr) {
		return false;
	}
	bool acted = false;
	for (const StageBits &s : kStages) {
		std::uint8_t &stage = fighting->stages[s.stage];
		if ((bytes[s.byte] & s.mask) != 0 && stage < battle::kMaxStage) {
			++stage;  // by 1 whatever the bits hold
			acted = true;
		}
	}
	return acted;
}

bool focuses(Patient &p, const Bytes &bytes, const battle::Data &) {
	Battler *fighting = out(p);
	if (fighting == nullptr || (bytes[kFocusByte] & kFocusBits) == 0 || (fighting->condition & battle::kFocused) != 0) {
		return false;
	}
	fighting->condition |= battle::kFocused;
	return true;
}

// PP up to each move's most. The battler's copy gets it too where it holds the same move.
bool refills(Patient &p, const Bytes &bytes, const battle::Data &data) {
	if ((bytes[medicine::kHpKinds] & (medicine::kOnePp | medicine::kEveryPp)) == 0) {
		return false;
	}
	const bool all = (bytes[medicine::kHpKinds] & medicine::kEveryPp) != 0;
	Battler *fighting = out(p);
	bool acted = false;
	for (std::size_t k = 0; k < p.entry.moves.size(); ++k) {
		const std::uint16_t move = p.entry.moves[k];
		if ((!all && k != p.moveSlot) || move == 0 || move >= data.moves.size()) {
			continue;
		}
		const bool shared = fighting != nullptr && fighting->moves[k] == move;
		const std::uint8_t most = battle::mostPp(data.moves[move].pp, p.entry.ppUps[k]), has = shared ? fighting->pp[k] : p.entry.pp[k];
		if (has >= most) {
			continue;
		}
		const auto pp = static_cast<std::uint8_t>(std::min<unsigned>(most, has + bytes[medicine::kPpAmount]));
		p.entry.pp[k] = pp;
		if (shared) {
			fighting->pp[k] = pp;
		}
		acted = true;
	}
	return acted;
}

// A revive for a fallen member, or HP for one that stands and is hurt.
bool heals(Patient &p, const Bytes &bytes, const battle::Data &) {
	const Battler &member = now(p);
	const bool revives = (bytes[medicine::kKinds] & medicine::kRevives) != 0;
	const bool acts = (bytes[medicine::kHpKinds] & medicine::kRestoresHp) != 0 && member.hp < member.maxHp &&
					  (member.hp == 0) == revives;
	if (!acts) {
		return false;
	}
	const std::uint16_t hp = medicine::restored(member.hp, member.maxHp, bytes[medicine::kHpAmount]);
	p.entry.hp = hp;
	if (Battler *fighting = out(p); fighting != nullptr) {
		fighting->hp = hp;
	}
	return true;
}

using Part = bool (*)(Patient &, const Bytes &, const battle::Data &);
constexpr std::array<Part, 6> kParts{cures, guards, raises, focuses, refills, heals};

void befriend(Patient &p, const Bytes &bytes) {
	std::array<int, 3> steps{};
	for (std::size_t band = 0; band < steps.size(); ++band) {
		if ((bytes[medicine::kFriendKinds] & kFriendshipBits[band]) != 0) {
			steps[band] = static_cast<std::int8_t>(bytes[medicine::kFriendSteps + band]);
		}
	}
	p.entry.friendship = battle::raised(p.entry, steps, p.place);
	if (Battler *fighting = out(p); fighting != nullptr) {
		fighting->friendship = p.entry.friendship;
	}
}

}  // namespace

bool played(const formats::item::Item &item) {
	const Bytes &b = item.partyParameters;
	constexpr std::uint8_t kFriendships = kFriendshipBits[0] | kFriendshipBits[1] | kFriendshipBits[2];
	constexpr std::uint8_t kPpAndHp = medicine::kOnePp | medicine::kEveryPp | medicine::kRestoresHp;
	const bool known = (b[medicine::kKinds] & kLowBits & ~medicine::kRevives) == 0 &&
					   (b[kFocusByte] & kHighBits & ~kFocusBits) == 0 && (b[medicine::kHpKinds] & ~kPpAndHp) == 0 &&
					   (b[medicine::kFriendKinds] & ~kFriendships) == 0;
	const bool any = std::ranges::any_of(b.begin(), b.begin() + medicine::kFriendKinds, [](std::uint8_t v) { return v != 0; });
	return item.partyUse && known && any;
}

bool asksMove(const formats::item::Item &item) {
	return played(item) && (item.partyParameters[medicine::kHpKinds] & medicine::kOnePp) != 0;
}

bool forFighter(const formats::item::Item &item) {
	const Bytes &b = item.partyParameters;
	return played(item) && (b[medicine::kCures] & ~kGuards) == 0 && (b[medicine::kKinds] & medicine::kRevives) == 0 &&
		   b[medicine::kHpKinds] == 0;
}

bool use(Patient &patient, const formats::item::Item &item, const battle::Data &data) {
	if (!played(item) || patient.entry.egg) {
		return false;
	}
	bool acted = false;
	for (const Part part : kParts) {
		acted = part(patient, item.partyParameters, data) || acted;
	}
	if (acted) {
		befriend(patient, item.partyParameters);
	}
	return acted;
}

}  // namespace pt::sim::battle_medicine
