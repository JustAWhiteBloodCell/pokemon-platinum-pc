#include "sim/eggs.h"

#include <algorithm>
#include <limits>

#include "sim/battle/party.h"

namespace pt::sim::eggs {

bool step(std::span<battle::Battler> party, std::uint8_t &steps) {
	if (++steps < kCycleSteps) {
		return false;
	}
	steps = 0;
	const bool hastened = std::ranges::any_of(party, [](const battle::Battler &b) {
		return !b.egg && std::ranges::contains(kHasteners, b.ability);
	});
	const std::uint8_t amount = hastened ? kHastened : 1;
	for (battle::Battler &b : party) {
		if (!b.egg) {
			continue;
		}
		if (b.friendship == 0) {
			return true;
		}
		b.friendship = static_cast<std::uint8_t>(b.friendship - std::min(amount, b.friendship));
	}
	return false;
}

std::optional<std::size_t> ready(std::span<const battle::Battler> party) {
	const auto found = std::ranges::find_if(party, [](const battle::Battler &b) { return b.egg && b.friendship == 0; });
	return found == party.end() ? std::nullopt : std::optional{static_cast<std::size_t>(found - party.begin())};
}

void hatch(battle::Battler &egg, wild::DexBits &caught, wild::DexBits &seen) {
	if (egg.species != 0 && egg.species <= wild::DexBits{}.size() * 8) {
		const std::size_t bit = egg.species - 1u;
		for (wild::DexBits *bits : {&caught, &seen}) {
			(*bits)[bit / 8] = static_cast<std::uint8_t>((*bits)[bit / 8] | 1u << bit % 8);
		}
	}
	egg.egg = false;
	egg.friendship = kHatchedFriendship;
	egg.nickname = {};
}

void befriend(wild::State &state, std::uint8_t place, std::span<const std::array<std::uint8_t, 2>> holds) {
	if (++state.friendshipSteps < kFriendshipSteps) {
		return;
	}
	state.friendshipSteps = 0;
	constexpr int kSoothePercent = 150, kPercent = 100;
	for (battle::Battler &b : state.party) {
		const bool gains = state.field.next() % 2 == 0;
		if (!gains || b.egg) {
			continue;
		}
		// The bell raises the step, so the rise is read before the limit cuts it.
		battle::Battler low = b;
		low.friendship = 0;
		int step = battle::raised(low, kWalkFriendship, place);
		if (b.item < holds.size() && holds[b.item][0] == kSootheBell) {
			step = step * kSoothePercent / kPercent;
		}
		constexpr int kTop = std::numeric_limits<std::uint8_t>::max();
		b.friendship = static_cast<std::uint8_t>(std::min(b.friendship + step, kTop));
	}
}

}  // namespace pt::sim::eggs
