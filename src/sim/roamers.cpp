#include "sim/roamers.h"

#include <algorithm>
#include <format>
#include <utility>

#include "sim/battle/party.h"

namespace pt::sim::roamers {
namespace {

struct Kind {
	std::uint16_t species;
	std::uint8_t level;
};
constexpr std::array<Kind, kRoamers> kKinds{{{481, 50}, {488, 50}, {491, 40}, {146, 60}, {145, 60}, {144, 60}}};

constexpr std::uint32_t kPercent = 656;  // a draw over this is 0 to 99
constexpr std::uint32_t kLeavePercent = 30;
constexpr int kFarShift = 12;  // a draw's top four bits, all clear once in 16
constexpr int kMeetShift = 15;
constexpr std::uint8_t kMostLevel = 100;

// The game's draw of one of `count`: over the 16 bits' range by count, rounded up.
std::size_t pick(Lcg &field, std::size_t count) {
	constexpr std::uint32_t kRange = 0xFFFF;
	return field.next() / (kRange / static_cast<std::uint32_t>(count) + 1);
}

void place(Roamer &roamer, std::size_t entry, const formats::RoamerWays &ways) {
	roamer.entry = static_cast<std::uint8_t>(entry);
	roamer.zone = ways.zones[entry];
}

// Any zone of the table but its own and the avoided one.
void jump(Roamer &roamer, std::uint16_t avoided, const formats::RoamerWays &ways, Lcg &field) {
	std::size_t entry = pick(field, ways.zones.size());
	while (entry == roamer.entry || ways.zones[entry] == avoided) {
		entry = pick(field, ways.zones.size());
	}
	place(roamer, entry, ways);
}

void move(Roamer &roamer, std::uint16_t avoided, const formats::RoamerWays &ways, Lcg &field) {
	const std::vector<std::uint8_t> &near = ways.neighbours[roamer.entry];
	const bool shut = near.empty() || (near.size() == 1 && ways.zones[near.front()] == avoided);
	if (field.next() >> kFarShift == 0 || shut) {
		jump(roamer, avoided, ways, field);
		return;
	}
	std::size_t entry = near.front();
	if (near.size() > 1) {
		do {
			entry = near[pick(field, near.size())];
		} while (ways.zones[entry] == avoided);
	}
	place(roamer, entry, ways);
}

}  // namespace

battle::Result<void> start(Roamers &roamers, std::uint8_t which, const formats::RoamerWays &ways, Lcg &field,
						   const battle::Data &data) {
	if (which >= kRoamers) {
		return std::unexpected(battle::Error{std::format("roamers: no roamer {}", which)});
	}
	const Kind &kind = kKinds[which];
	auto made = battle::givenPokemon(field, kind.species, kind.level, data);
	if (!made) {
		return std::unexpected(made.error());
	}
	Roamer &roamer = roamers.each[which];
	roamer = {.ivs = made->ivs, .personality = made->personality, .species = kind.species, .hp = made->hp,
			  .level = kind.level, .active = true};
	jump(roamer, roamers.previous, ways, field);  // from entry 0, whose zone it cannot start in
	return {};
}

void noted(Roamers &roamers, std::uint16_t zone) {
	if (std::ranges::any_of(roamers.each, &Roamer::active) && zone != roamers.present) {
		roamers.previous = std::exchange(roamers.present, zone);
	}
}

void entered(Roamers &roamers, std::uint16_t zone, const formats::RoamerWays &ways, Lcg &field) {
	noted(roamers, zone);
	for (Roamer &roamer : roamers.each) {
		if (roamer.active) {
			move(roamer, roamers.previous, ways, field);
		}
	}
}

std::optional<std::size_t> met(const Roamers &roamers, std::uint16_t zone, Lcg &field) {
	std::vector<std::size_t> here;
	for (std::size_t i = 0; i < kRoamers; ++i) {
		if (roamers.each[i].active && roamers.each[i].zone == zone) {
			here.push_back(i);
		}
	}
	if (here.empty() || field.next() >> kMeetShift == 0) {
		return std::nullopt;
	}
	return here.size() == 1 ? here.front() : here[pick(field, here.size())];
}

bool sound(const Roamer &roamer) {
	return !roamer.active || (roamer.entry < formats::kRoamerZones && roamer.species != 0 && roamer.level > 0 &&
							  roamer.level <= kMostLevel);
}

battle::Result<battle::Battler> pokemonOf(const Roamer &roamer, const battle::Data &data) {
	auto pokemon = battle::fixedPokemon(roamer.species, roamer.level, roamer.personality, roamer.ivs, data);
	if (pokemon) {
		pokemon->hp = std::clamp<std::uint16_t>(roamer.hp, 1, pokemon->maxHp);
		pokemon->status = roamer.status;
	}
	return pokemon;
}

void battleOver(Roamers &roamers, const battle::Battler &foe, bool gone, std::uint16_t zone,
				const formats::RoamerWays &ways, Lcg &field) {
	Roamer *found = nullptr;
	for (Roamer &roamer : roamers.each) {
		if (found == nullptr && roamer.active && roamer.species == foe.species) {
			found = &roamer;
		}
	}
	if (found == nullptr) {
		if (field.next() / kPercent >= kLeavePercent) {
			return;
		}
	} else if (gone) {
		*found = {};
	} else {
		found->hp = foe.hp;
		found->status = static_cast<std::uint8_t>(foe.status);
	}
	for (Roamer &roamer : roamers.each) {
		if (roamer.active && roamer.zone == zone) {
			jump(roamer, roamers.previous, ways, field);
		}
	}
}

}  // namespace pt::sim::roamers
