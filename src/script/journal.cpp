#include "script/journal.h"

#include <algorithm>
#include <array>
#include <utility>

namespace pt::script::journal {
namespace {

using formats::JournalDeed;
using formats::JournalPage;

constexpr bool between(std::uint8_t kind, Kind first, Kind last) {
	return kind >= std::to_underlying(first) && kind <= std::to_underlying(last);
}

// Whether `deed` says what `last` said: by the kind alone, or by the kind and the value.
bool repeats(const JournalDeed &deed, const JournalDeed &last) {
	constexpr std::uint8_t kFirstUnderground = 34;
	if (deed.kind != last.kind || between(deed.kind, Kind::GymTooHard, Kind::BeatChampion)) {
		return false;
	}
	const bool byKind = between(deed.kind, Kind::LeftHome, Kind::BoughtAndSold) ||
						between(deed.kind, Kind::GameCorner, Kind::SafariGame) || deed.kind >= kFirstUnderground;
	return byKind || deed.value == last.value;
}

// Takes out the line of `kind`, and of `value` if one is given; the later ones close the gap.
void takeOut(JournalPage &page, Kind kind, const std::uint16_t *value) {
	const auto end = std::remove_if(page.deeds.begin(), page.deeds.end(), [&](const JournalDeed &d) {
		return d.kind == std::to_underlying(kind) && (value == nullptr || d.value == *value);
	});
	std::fill(end, page.deeds.end(), JournalDeed{});
}

// The map types of a zone header's + 0x16.
enum class Ground : std::uint8_t { Outdoors, Cave, Building, Other };
Ground groundOf(const Place &place) {
	constexpr std::uint16_t kTypeBits = 0x7F;
	switch (place.flags & kTypeBits) {
	case 1:
	case 2: return Ground::Outdoors;
	case 3: return Ground::Cave;
	case 4:
	case 5: return Ground::Building;
	default: return Ground::Other;
	}
}

JournalDeed deedOf(Kind kind, std::uint16_t value = 0, std::uint16_t second = 0) {
	return {.kind = std::to_underlying(kind), .second = second, .value = value};
}

}  // namespace

rom::Result<Tables> readTables(const rom::Image &image) {
	constexpr std::size_t kRow = 8;
	auto gyms = rom::codeAt(image, kGymTable, kGyms * kRow);
	auto buildings = rom::codeAt(image, kBuildingTable, kBuildings * kRow);
	if (!gyms || !buildings) {
		return std::unexpected(rom::Error{"the journal's lists: " + (!gyms ? gyms : buildings).error().message});
	}
	Tables out;
	for (std::size_t n = 0; n < kGyms; ++n) {
		out.gyms[n] = {rom::le32(*gyms, n * kRow), rom::le16(*gyms, n * kRow + 4), rom::le16(*gyms, n * kRow + 6)};
	}
	for (std::size_t n = 0; n < kBuildings; ++n) {
		out.buildings[n] = rom::le32(*buildings, n * kRow);
	}
	return out;
}

std::optional<JournalDeed> moved(const Tables &tables, const Place &from, const Place &to, std::uint8_t badges) {
	constexpr std::uint16_t kHomeZone = 414, kLabZone = 422;
	const Ground left = groundOf(from), now = groundOf(to);
	if (left == Ground::Outdoors && now == Ground::Building) {
		const auto gym = std::ranges::find(tables.gyms, to.zone, &Gym::zone);
		if (gym == tables.gyms.end() || (std::uint32_t{badges} >> (gym->badge & 7u) & 1u) != 0) {
			return std::nullopt;
		}
		return deedOf(Kind::GymTooHard, static_cast<std::uint16_t>(gym - tables.gyms.begin()));
	}
	if (now != Ground::Outdoors) {
		return std::nullopt;
	}
	if (left == Ground::Cave) {
		return deedOf(Kind::LeftCave, from.name);
	}
	if (left != Ground::Building) {
		return std::nullopt;
	}
	if (from.zone == kHomeZone) {
		return deedOf(Kind::LeftHome);
	}
	if (from.zone == kLabZone) {
		return deedOf(Kind::LeftLab);
	}
	return std::ranges::contains(tables.buildings, std::uint32_t{from.name})
			   ? std::optional(deedOf(Kind::LeftBuilding, from.name))
			   : std::nullopt;
}

std::optional<JournalDeed> beaten(const Tables &tables, std::uint16_t trainer) {
	constexpr std::array<std::uint16_t, 8> kElite{0x105, 0x106, 0x107, 0x108, 0x362, 0x363, 0x364, 0x365};
	constexpr std::array<std::uint16_t, 2> kChampion{0x10B, 0x366};
	const auto gym = std::ranges::find(tables.gyms, std::uint32_t{trainer}, &Gym::leader);
	if (gym != tables.gyms.end()) {
		return deedOf(Kind::BeatLeader, static_cast<std::uint16_t>(gym - tables.gyms.begin()), trainer);
	}
	if (std::ranges::contains(kElite, trainer)) {
		return deedOf(Kind::BeatElite, 0, trainer);
	}
	return std::ranges::contains(kChampion, trainer) ? std::optional(deedOf(Kind::BeatChampion, 0, trainer))
													 : std::nullopt;
}

std::optional<JournalDeed> shopped(std::uint8_t bought, std::uint8_t sold) {
	if (bought != 0 && sold != 0) {
		return deedOf(Kind::BoughtAndSold);
	}
	if (bought != 0) {
		return deedOf(bought > 1 ? Kind::BoughtMany : Kind::Bought);
	}
	return sold != 0 ? std::optional(deedOf(sold > 1 ? Kind::SoldMany : Kind::Sold)) : std::nullopt;
}

bool open(formats::Journal &journal, const Day &today, std::uint16_t zone) {
	JournalPage &newest = journal.front();
	if (newest.year == today.year && newest.month == today.month && newest.weekday == today.weekday &&
		newest.day == today.day) {
		return false;
	}
	if (newest.month != 0) {
		std::ranges::shift_right(journal, 1);
	}
	newest = JournalPage{};
	newest.year = today.year;
	newest.month = today.month;
	newest.weekday = today.weekday;
	newest.day = today.day;
	newest.zone = zone;
	return true;
}

void write(JournalPage &page, const JournalDeed &deed) {
	if (between(deed.kind, Kind::GymTooHard, Kind::BeatLeader)) {
		takeOut(page, Kind::GymTooHard, &deed.value);
	} else if (deed.kind == std::to_underlying(Kind::BeatElite)) {
		takeOut(page, Kind::BeatElite, nullptr);
	}
	auto free = std::ranges::find(page.deeds, std::uint8_t{0}, &JournalDeed::kind);
	if (free != page.deeds.begin() && repeats(deed, *std::prev(free))) {
		return;
	}
	if (free == page.deeds.end()) {
		std::ranges::shift_left(page.deeds, 1);
		free = std::prev(page.deeds.end());
	}
	*free = deed;
}

void met(JournalPage &page, const Met &pokemon) {
	constexpr std::uint8_t kCaught = 1, kBeaten = 2;
	// The wording by the tens digit of the play time's minutes.
	constexpr std::array<std::uint8_t, 6> kCaughtWords{0, 1, 0, 1, 0, 2}, kBeatenWords{2, 0, 1, 0, 1, 0};
	const std::size_t tens = std::min<std::size_t>(pokemon.minutes / 10u, kCaughtWords.size() - 1);
	const std::uint8_t words = (pokemon.caught ? kCaughtWords : kBeatenWords)[tens];
	page.pokemonKind = pokemon.caught ? kCaught : kBeaten;
	page.pokemonLook = static_cast<std::uint8_t>(words | (pokemon.time & 15u) << 2 | (pokemon.gender & 3u) << 6);
	page.pokemonSpecies = pokemon.species;
}

void beat(JournalPage &page, std::uint16_t trainer, std::uint16_t zone) {
	page.trainer = static_cast<std::uint16_t>(1u | static_cast<std::uint32_t>(trainer) << 1);
	page.trainerZone = zone;
}

}  // namespace pt::script::journal
