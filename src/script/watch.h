#pragma once

// The Pokétch as the game keeps it, save section 5 (docs/design/poketch.md, What the game keeps): which apps are
// held, the app on screen, and what the apps save; and what the field and the player do to it.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace pt::script::watch {

// The apps by their number in the section (bank 457 names them by the same number).
enum class App : std::uint8_t {
	DigitalWatch,
	Calculator,
	MemoPad,
	Pedometer,
	PokemonList,
	FriendshipChecker,
	DowsingMachine,
	BerrySearcher,
	DayCareChecker,
	PokemonHistory,
	Counter,
	AnalogWatch,
	MarkingMap,
	LinkSearcher,
	CoinToss,
	MoveTester,
	Calendar,
	DotArtist,
	Roulette,
	TrainerCounter,
	KitchenTimer,
	ColorChanger,
	MatchupChecker,
	Stopwatch,
	AlarmClock,
};
inline constexpr std::uint8_t kApps = 25;

// The pedometer goes back to 0 at kPedometerWrap steps (the explainer's reading, `likely`).
inline constexpr std::uint32_t kPedometerWrap = 100'000;
inline constexpr std::size_t kDotBytes = 120, kMarks = 6, kHistoryRecords = 12;
// A new game's marks on the marking map: a row at y kMarkRow, from x kFirstMarkX, kMarkSpacing apart (`likely`).
inline constexpr std::uint8_t kMarkRow = 152, kFirstMarkX = 104, kMarkSpacing = 16;

// A Pokémon history record: a Pokémon the game noted, with the icon value and form it was shown with.
struct HistoryRecord {
	std::uint16_t species = 0;
	std::uint16_t icon = 0;
	std::uint32_t form = 0;
	bool operator==(const HistoryRecord &) const = default;
};

struct Watch {
	bool given = false;      // 305
	bool counting = false;   // the pedometer counts: set when it is added
	bool picture = false;    // the dot artist's picture is kept
	std::uint8_t colour = 0; // the color changer's, 0-7
	std::uint32_t apps = 1u << static_cast<unsigned>(App::DigitalWatch);  // bit N: app N is held; a new game has 0
	App shown = App::DigitalWatch;  // the app on screen, as it reopens
	std::uint32_t steps = 0;        // the pedometer's
	std::uint16_t alarm = 0;        // bit 0 on, bits 1-5 the hour, 6-11 the minute
	std::array<std::uint8_t, kDotBytes> dots{};
	std::uint32_t days = 0;   // the calendar's marked days: bit day - 1
	std::uint8_t month = 0;   // the month they are in
	std::array<std::array<std::uint8_t, 2>, kMarks> marks = newGameMarks();  // the marking map's, (x, y)
	std::array<HistoryRecord, kHistoryRecords> history{};

	bool operator==(const Watch &) const = default;
	[[nodiscard]] static constexpr std::array<std::array<std::uint8_t, 2>, kMarks> newGameMarks() {
		std::array<std::array<std::uint8_t, 2>, kMarks> out{};
		for (std::size_t k = 0; k < kMarks; ++k) {
			out[k] = {static_cast<std::uint8_t>(kFirstMarkX + kMarkSpacing * k), kMarkRow};
		}
		return out;
	}
};

[[nodiscard]] bool holds(const Watch &watch, App app);
// 307: the app is held; the pedometer starts counting when it is added. Adding one held already changes nothing.
void add(Watch &watch, App app);
// The side buttons: the next held app above the one shown (past the last, the first), or below it.
void page(Watch &watch, bool next);
// Save section 5's size, at block 0 + 0x1160 (docs/design/poketch.md, What the game keeps).
inline constexpr std::size_t kSectionBytes = 0x118;
// Section 5's bytes as a Watch, or none for bytes the game never writes: a flag past bit 5, an app byte past 1, the
// app shown past 24 or not held, the steps past the wrap, a history form past 0xFF. A section with no app counted is
// one the game has not formatted yet, read as a new game's Watch.
[[nodiscard]] std::optional<Watch> readSection(std::span<const std::uint8_t> bytes);
// The Watch over section 5's bytes; the count of apps is worked out, and the bytes it does not know are kept.
void writeSection(const Watch &watch, std::span<std::uint8_t, kSectionBytes> bytes);

// What the player does on the panel that the game keeps (docs/design/poketch.md, The simulation).
struct Change {
	bool page = false, next = false;  // the side buttons: page to the next held app, or the one before
	bool resetSteps = false;          // the pedometer's reset
	std::uint8_t markDay = 0;         // 1-31: mark or unmark the calendar's day of `month`; 0 none
	std::uint16_t dot = 0;            // 1 + n: the dot artist's dot n to its next shade, 4 back to 1; 0 none
	std::uint8_t colour = 0;          // 1 + c: the color changer's colour c, 0-7; 0 none
	std::uint8_t mark = 0;            // 1 + m: the marking map's mark m goes to `markAt`; 0 none
	std::array<std::uint8_t, 2> markAt{};
	bool operator==(const Change &) const = default;
};
// The change made. Marking a day of another month than the one kept clears the marks first.
void apply(Watch &watch, const Change &change, std::uint8_t month);

// A walking step that starts no trigger's script: the pedometer counts it, once the Pokétch is given and the
// pedometer added.
void countStep(Watch &watch);

}  // namespace pt::script::watch
