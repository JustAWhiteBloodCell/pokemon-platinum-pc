#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "formats/save_journal.h"
#include "rom/rom.h"

// What play writes in the journal (docs/re/saves.md, The journal). The caller looks at the flag that says the player has
// one, and passes the clock's day.
namespace pt::script::journal {

// The kinds of a page's list; the ones command 461 writes are the scripts' own numbers.
enum class Kind : std::uint8_t {
	LeftHome = 1,
	LeftLab,
	UsedPc,
	Bought,
	BoughtMany,
	Sold,
	SoldMany,
	BoughtAndSold,
	GymTooHard,
	BeatLeader,
	BeatElite,
	BeatChampion,
	NewTown,
	LeftCave,
	LeftBuilding,
	GameCorner,
	SafariGame,
	GotItem,
	Cut,
	Fly,
	Surf,
	Teleport = 28,
	Dig,
	SweetScent,
	MilkDrink = 32,
	Softboiled,
	FirstFrontier = 36,
	LastFrontier = 40,
};

struct Day {
	std::uint8_t year = 0, month = 0, weekday = 0, day = 0;  // the year from 2000, the weekday from Sunday
};

// The field started from a save: when the newest page is of another day the pages move down and it is a new one, begun in
// `zone`; an empty newest page is written in place. Returns whether a page was begun.
bool open(formats::Journal &journal, const Day &today, std::uint16_t zone);

// A line of the list. Passed over after one like it; a gym's line takes out the one that said the gym was too hard; with
// four lines the oldest goes.
void write(formats::JournalPage &page, const formats::JournalDeed &deed);

// The last wild Pokémon, caught or beaten: `minutes` is the play time's, `time` the battle's time of day.
struct Met {
	std::uint16_t species = 0;
	std::uint8_t gender = 0, time = 0, minutes = 0;
	bool caught = false;
};
void met(formats::JournalPage &page, const Met &pokemon);

// The last trainer beaten, one who has no line in the list.
void beat(formats::JournalPage &page, std::uint16_t trainer, std::uint16_t zone);

// The ROM's lists: a gym's leader, zone and badge, by gym; and the places whose buildings are told of.
inline constexpr rom::CodeTable kGymTable{std::nullopt, 0xE5B50}, kBuildingTable{std::nullopt, 0xE5B90};
inline constexpr std::size_t kGyms = 8, kBuildings = 27;
struct Gym {
	std::uint32_t leader = 0;
	std::uint16_t zone = 0, badge = 0;
};
struct Tables {
	std::array<Gym, kGyms> gyms{};
	std::array<std::uint32_t, kBuildings> buildings{};
};
[[nodiscard]] rom::Result<Tables> readTables(const rom::Image &image);

// A zone as the journal sees it: its header's word + 0x16 (the map type in its low 7 bits) and its place name.
struct Place {
	std::uint16_t zone = 0, flags = 0;
	std::uint8_t name = 0;
};
// The line of a warp from one zone into another, with the player's badges, a bit each; none for most.
[[nodiscard]] std::optional<formats::JournalDeed> moved(const Tables &tables, const Place &from, const Place &to,
														std::uint8_t badges);

// The list's line of a beaten trainer: a gym's leader, one of the Elite Four or the Champion; none for any other.
[[nodiscard]] std::optional<formats::JournalDeed> beaten(const Tables &tables, std::uint16_t trainer);

// What was bought, or sold, in one visit to a mart: 0, 1, or 2 for more; and the visit's line.
[[nodiscard]] constexpr std::uint8_t traded(std::uint8_t before, std::uint16_t count) {
	return count > 1 || before > 0 ? 2 : static_cast<std::uint8_t>(count);
}
[[nodiscard]] std::optional<formats::JournalDeed> shopped(std::uint8_t bought, std::uint8_t sold);

}  // namespace pt::script::journal
