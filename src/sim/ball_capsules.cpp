#include "sim/ball_capsules.h"

#include <algorithm>
#include <utility>

namespace pt::sim::capsules {

namespace {

using formats::kBallCapsules, formats::kCapsuleSeals, formats::kDesignBytes, formats::kSealBytes;

void put(Bytes capsules, std::size_t capsule, const CapsuleDesign &design) {
	std::ranges::copy(design, capsules.begin() + static_cast<std::ptrdiff_t>(capsule * kDesignBytes));
}

HeldCapsule *of(std::vector<HeldCapsule> &held, std::uint32_t personality) {
	const auto found = std::ranges::find(held, personality, &HeldCapsule::personality);
	return found == held.end() ? nullptr : &*found;
}

// Those that left the party take their entries with them: there is one for each member at most.
void keepParty(std::vector<HeldCapsule> &held, Party party) {
	std::erase_if(held, [&](const HeldCapsule &h) {
		return !std::ranges::contains(party, h.personality, &battle::Battler::personality);
	});
}

std::uint8_t &sealAt(CapsuleDesign &design, std::size_t place) { return design[place * kSealBytes]; }

// The places before `place` go back by one. All eight are in the list once.
void toFront(Edit &edit, std::size_t place) {
	std::uint8_t moved = static_cast<std::uint8_t>(place);
	for (std::uint8_t &here : edit.front) {
		std::swap(here, moved);
		if (moved == place) {
			return;
		}
	}
}

}  // namespace

CapsuleDesign designOf(ConstBytes capsules, std::size_t capsule) {
	CapsuleDesign out;
	std::ranges::copy(capsules.subspan(capsule * kDesignBytes, kDesignBytes), out.begin());
	return out;
}

bool bare(const CapsuleDesign &design) {
	for (std::size_t place = 0; place < kCapsuleSeals; ++place) {
		if (design[place * kSealBytes] != 0) {
			return false;
		}
	}
	return true;
}

std::vector<HeldCapsule> startHeld(std::span<const formats::PartyMember> party) {
	std::vector<HeldCapsule> out;
	for (const formats::PartyMember &m : party.first(std::min(party.size(), formats::kMostHeldCapsules))) {
		HeldCapsule h{.personality = m.personality, .number = m.battle[formats::kHeldCapsuleAt], .design = {}};
		std::copy_n(m.battle.begin() + formats::kHeldDesignAt, h.design.size(), h.design.begin());
		if (h.number > kBallCapsules) {
			h.number = 0;  // no capsule has this number
		}
		if (h.number != 0 || h.design != CapsuleDesign{}) {
			out.push_back(h);
		}
	}
	return out;
}

std::optional<std::size_t> holderOf(std::span<const HeldCapsule> held, Party party, std::size_t capsule) {
	for (std::size_t n = party.size(); n-- > 0;) {
		const auto h = std::ranges::find(held, party[n].personality, &HeldCapsule::personality);
		if (h != held.end() && h->number == capsule + 1) {
			return n;
		}
	}
	return std::nullopt;
}

void tidy(ConstBytes capsules, std::vector<HeldCapsule> &held) {
	for (HeldCapsule &h : held) {
		if (h.number != 0 && bare(designOf(capsules, h.number - 1u))) {
			h.number = 0;
		}
	}
}

void set(std::vector<HeldCapsule> &held, Party party, std::size_t member, ConstBytes capsules, std::size_t capsule) {
	keepParty(held, party);
	const HeldCapsule now{party[member].personality, static_cast<std::uint8_t>(capsule + 1), designOf(capsules, capsule)};
	if (HeldCapsule *h = of(held, now.personality)) {
		*h = now;
	} else {
		held.push_back(now);
	}
}

void remove(std::vector<HeldCapsule> &held, Party party, std::size_t capsule) {
	if (const auto member = holderOf(held, party, capsule)) {
		of(held, party[*member].personality)->number = 0;
	}
}

void shift(Bytes capsules, std::vector<HeldCapsule> &held, Party party, std::size_t one, std::size_t other) {
	if (one == other) {
		return;
	}
	const auto first = holderOf(held, party, one), second = holderOf(held, party, other);
	const CapsuleDesign kept = designOf(capsules, one);
	put(capsules, one, designOf(capsules, other));
	put(capsules, other, kept);
	if (first) {
		of(held, party[*first].personality)->number = static_cast<std::uint8_t>(other + 1);
	}
	if (second) {
		of(held, party[*second].personality)->number = static_cast<std::uint8_t>(one + 1);
	}
}

Edit edit(ConstBytes capsules, std::size_t capsule) { return {.capsule = capsule, .design = designOf(capsules, capsule)}; }

Taken takeNew(Edit &edit, Counts counts, std::uint8_t seal, std::array<int, 2> at) {
	for (std::size_t place = 0; place < kCapsuleSeals; ++place) {
		if (sealAt(edit.design, place) != 0) {
			continue;
		}
		if (seal == 0 || seal > counts.size() || counts[seal - 1u] == 0) {
			return Taken::NoneLeft;
		}
		--counts[seal - 1u];
		sealAt(edit.design, place) = seal;
		move(edit, place, at);
		toFront(edit, place);
		return Taken::Yes;
	}
	return Taken::NoRoom;
}

std::optional<std::size_t> takePlaced(Edit &edit, std::array<int, 2> at) {
	for (const std::size_t place : edit.front) {
		const int dx = at[0] - edit.design[place * kSealBytes + 1], dy = at[1] - edit.design[place * kSealBytes + 2];
		if (sealAt(edit.design, place) != 0 && dx >= -kSealHalf && dx < kSealHalf && dy >= -kSealHalf && dy < kSealHalf) {
			toFront(edit, place);
			return place;
		}
	}
	return std::nullopt;
}

void move(Edit &edit, std::size_t place, std::array<int, 2> at) {
	constexpr int kRight = 255, kBottom = 191;	// the DS's lower screen
	edit.design[place * kSealBytes + 1] = static_cast<std::uint8_t>(std::clamp(at[0], 0, kRight));
	edit.design[place * kSealBytes + 2] = static_cast<std::uint8_t>(std::clamp(at[1], 0, kBottom));
}

bool letGo(Edit &edit, Counts counts, std::size_t place) {
	const int dx = edit.design[place * kSealBytes + 1] - kBallMiddle[0];
	const int dy = edit.design[place * kSealBytes + 2] - kBallMiddle[1];
	if (dx * dx + dy * dy <= kBallReach * kBallReach) {
		return true;
	}
	const std::uint8_t seal = sealAt(edit.design, place);
	if (seal != 0 && seal <= counts.size() && counts[seal - 1u] < kMostOfASeal) {
		++counts[seal - 1u];
	}
	std::fill_n(edit.design.begin() + static_cast<std::ptrdiff_t>(place * kSealBytes), kSealBytes, std::uint8_t{0});
	return false;
}

void confirm(const Edit &edit, Bytes capsules, std::vector<HeldCapsule> &held, Party party) {
	put(capsules, edit.capsule, edit.design);
	const auto member = holderOf(held, party, edit.capsule);
	if (!member) {
		return;
	}
	HeldCapsule &h = *of(held, party[*member].personality);
	if (bare(edit.design)) {
		h.number = 0;
	} else {
		h.design = edit.design;
	}
}

void sort(const Edit &edit, Bytes capsules) {
	CapsuleDesign out{};
	std::size_t to = 0;
	for (const std::size_t place : edit.front) {
		if (edit.design[place * kSealBytes] != 0) {
			std::copy_n(edit.design.begin() + static_cast<std::ptrdiff_t>(place * kSealBytes), kSealBytes,
						out.begin() + static_cast<std::ptrdiff_t>(kSealBytes * to++));
		}
	}
	put(capsules, edit.capsule, out);
}

}  // namespace pt::sim::capsules
