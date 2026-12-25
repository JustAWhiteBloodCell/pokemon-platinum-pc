#pragma once

// The Pokétch's panel (docs/design/poketch.md, The panel): shown at the side of the one picture over the field, given
// focus for the keys and the pad, and paged. The screen keeps whether it is shown and has focus, and what the apps
// that save nothing hold (the calculator's sum); what the game saves is the simulation's, which the screen asks to
// change.

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/poketch_art.h"
#include "apps/poketch_places.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/clock.h"
#include "script/watch.h"

namespace pt::apps {

// The calculator (app 1): whole numbers of up to kCalculatorDigits digits; past that, or dividing by 0, it shows an
// error until cleared. Its behaviour is our own, not compared with the game's.
inline constexpr std::size_t kCalculatorDigits = 10;
struct Calculator {
	std::int64_t shown = 0;   // what the display shows
	std::int64_t held = 0;    // the first number of the sum
	char op = 0;              // '+', '-', '*', '/', or 0 for none
	bool fresh = true;        // the next digit starts a new number
	bool error = false;
};
// Its buttons in rows of four, top to bottom: 7 8 9 / , 4 5 6 * , 1 2 3 - , 0 C = +.
inline constexpr std::array<char, 16> kCalculatorButtons{'7', '8', '9', '/', '4', '5', '6', '*',
														 '1', '2', '3', '-', '0', 'C', '=', '+'};
// One button pressed.
void press(Calculator &calculator, char button);

// The memo pad (app 2): a drawing of kMemoColumns by kMemoRows dots, with a pen and an eraser. With focus the keys
// work the pen: Up from the buttons goes onto the drawing, where the directions move the pen, Confirm draws or erases
// under it, and Down past the bottom row goes back to the buttons. The mouse draws or erases while its button is held
// over the drawing. Kept nowhere: our own, as the game keeps none (poketch.md).
inline constexpr std::size_t kMemoColumns = 40, kMemoRows = 32;
struct Memo {
	std::bitset<kMemoColumns * kMemoRows> dots;
	bool eraser = false;
	bool onDrawing = false;  // the keys work the pen, not the buttons
	std::uint8_t penX = kMemoColumns / 2, penY = kMemoRows / 2;
	[[nodiscard]] bool dot(std::size_t x, std::size_t y) const { return dots.test(y * kMemoColumns + x); }
};

// The counter (app 10) goes back to 0 past kCounterLimit, and starts at 0 each time it is paged to (the explainer's
// reading, `likely`).
inline constexpr std::uint16_t kCounterLimit = 9'999;

// The roulette (app 18): an arrow that turns kRouletteTurn a full turn. Started, it speeds up by kRouletteSpeedUp a step
// to kRouletteTopSpeed. Stopped, the game draws a delay (stopped), the speed is held at most kRouletteStopSpeed for
// that many steps, then it slows by kRouletteBrake a step to rest (the explainer's reading, `likely`). It runs while it
// is the app shown, as the DS's lower screen always shows it.
inline constexpr std::uint32_t kRouletteTurn = 0x10000, kRouletteSpeedUp = 0x150, kRouletteTopSpeed = 0x3000,
							   kRouletteStopSpeed = 0x1A00, kRouletteBrake = 0x50;
struct Roulette {
	enum class Phase : std::uint8_t { Resting, Spinning, Stopping, Braking };
	Phase phase = Phase::Resting;
	std::uint32_t angle = 0;  // in kRouletteTurn parts, clockwise from up
	std::uint32_t speed = 0;
	std::uint8_t delay = 0;   // steps left before it brakes
	bool operator==(const Roulette &) const = default;
};

// The kitchen timer (app 20): four digits, minutes and seconds, each set by its own up and down button and wrapping
// alone (the seconds' tens 0-5), so at most 99:59; started, it counts down kStepsPerSecond steps a second and rings at
// 0 (the explainer's reading, `likely`; the DS counts real time, and the panel counts steps).
inline constexpr std::uint32_t kStepsPerSecond = 60;
struct KitchenTimer {
	std::array<std::uint8_t, 4> digits{};  // minutes' tens and ones, seconds' tens and ones
	bool running = false, rang = false;
	std::uint32_t left = 0;  // steps
};

// The move tester (app 15): a move's type against one or two target types, each stepped through the game's list of
// types; kNoType is no second type. Its chart is its own, kTypes by kTypes signed steps, kImmune for no effect
// (the explainer's reading, `likely`).
inline constexpr std::uint8_t kTypes = 18, kNoType = 18;
inline constexpr std::int8_t kImmune = -10;
struct MoveTester {
	std::array<std::uint8_t, 3> at{};  // in the game's list: the move's type, the target's first and second
};
// The result for the types shown: 0 no effect, 1 a quarter, 2 a half, 3 normal, 4 double, 5 four times.
[[nodiscard]] std::uint8_t effectiveness(std::span<const std::int8_t> chart, std::uint8_t move, std::uint8_t first,
										 std::uint8_t second);

struct PoketchScreen {
	bool shown = false;
	bool focused = false;     // the field takes no input while the panel has it
	std::uint8_t button = 0;  // the focus cursor on the shown app's buttons
	Calculator calculator;
	Memo memo;
	std::uint16_t counter = 0;
	std::optional<bool> heads;          // the coin toss's last result, from the game (tossed)
	std::optional<std::uint8_t> mood;   // the friendship checker: the party member whose mood shows
	sim::clock::Moment today;           // the game's clock at the last step, for the calendar's days
	Roulette roulette;
	KitchenTimer timer;
	std::optional<std::uint16_t> lastDot;  // the dot artist's dot the mouse changed while its button stays down
	MoveTester tester;
	std::array<std::optional<std::uint8_t>, 2> pair;  // the matchup checker's two places: party members
	std::optional<std::uint8_t> dowsed;  // the dowsing machine's last touch: a tile of its grid
	// The marking map's: the game's marks at the last step, and the mark picked up and where it is now.
	std::array<std::array<std::uint8_t, 2>, script::watch::kMarks> marks{};
	std::optional<std::uint8_t> markHeld;
	bool markDragged = false;  // picked up by the mouse, so letting its button go drops it
	std::array<std::uint8_t, 2> markAt{};
};

// The calendar (app 16): the month of the game's clock in weeks from Sunday, kCalendarColumns days a row. A press on a
// day asks the game to mark or unmark it, which it keeps; the game first clears the marks of another month
// (the explainer's reading, `likely`).
inline constexpr int kCalendarColumns = 7, kCalendarRows = 6;
[[nodiscard]] std::uint8_t daysIn(const sim::clock::Moment &now);
// The weekday (0 Sunday) of the first of now's month.
[[nodiscard]] std::uint8_t firstWeekday(const sim::clock::Moment &now);

// What a step asks of the game, which keeps it in the saved state: to page, which way, and to set the pedometer to 0.
// The coin toss and the friendship checker draw from the shared random numbers, so the game makes those draws: a
// toss's one, kept as the result (tossed), and the checker's pairs, which only move its pictures on the DS and are
// made and dropped (poketch.md, The simulation).
struct PoketchAsk {
	bool page = false;
	bool next = false;
	bool resetSteps = false;
	bool toss = false;
	std::uint8_t draws = 0;
	std::uint8_t markDay = 0;  // 1-31: mark or unmark this day of the clock's month; 0 none
	bool stopSpin = false;     // the roulette's stop: one draw, whose low three bits are its delay (stopped)
	std::uint16_t dot = 0;     // 1 + n: the dot artist's dot n goes to its next shade; 0 none
	std::uint8_t colour = 0;   // 1 + c: the color changer's colour c; 0 none
	std::uint8_t mark = 0;     // 1 + m: the marking map's mark m dropped at `markAt`, DS screen pixels; 0 none
	std::array<std::uint8_t, 2> markAt{};
	bool operator==(const PoketchAsk &) const = default;
};

// The panel's size in DS pixels; it stands at the picture's right edge, kPoketchTop down.
inline constexpr std::uint32_t kPoketchWidth = 96, kPoketchHeight = 120, kPoketchTop = 24;

// One step: `watch` shows the panel, gives it focus, then hides it; Cancel with focus gives it back to the field; the
// next and previous app actions page while it is shown. With focus, directions move the cursor over the shown app's
// buttons and Confirm presses one; the mouse over the panel (`pointer`, over a picture of one DS screen) points and a
// click presses. Paging leaves the cursor on the first button. Nothing happens before the Pokétch is given.
[[nodiscard]] PoketchAsk stepPoketch(PoketchScreen &screen, const input::Actions &pressed, const script::watch::Watch &watch,
									 const input::Pointer &pointer = {}, const sim::clock::Moment &now = {});

// A party member as the Pokémon list (app 4) and the friendship checker (5) show it.
struct PoketchMember {
	std::vector<std::uint16_t> name;  // character codes
	std::uint16_t hp = 0, maxHp = 0;
	bool item = false;  // holds one
	bool egg = false;
	std::uint8_t friendship = 0;
};

// The friendship checker's moods, from very unhappy to very happy, by friendship: the first band is 0 alone, then each
// band starts at its edge, the last at 255 alone (the explainer's reading, `likely`).
inline constexpr std::array<std::uint8_t, 6> kMoodEdges{1, 35, 70, 150, 200, 255};
inline constexpr std::uint8_t kNeutralMood = 3;
[[nodiscard]] std::uint8_t moodOf(std::uint8_t friendship);

// The game's toss for the coin toss's ask: heads or tails.
void tossed(PoketchScreen &screen, bool heads);
// The game's draw for the roulette's stop.
void stopped(PoketchScreen &screen, std::uint32_t draw);

// A Pokémon in the Day Care as the Day-Care checker (app 8) shows it.
struct PoketchBoarder {
	std::vector<std::uint16_t> name;  // character codes
	std::uint8_t level = 0;
};

// A hidden item the dowsing machine finds: its tile from the player's, and its size, which sets how near a touch
// must be: kDowseReach pixels at kDowsePixelsPerTile a tile, as the DS draws the grid (the explainer's reading,
// `likely`).
struct HiddenItem {
	std::int8_t dx = 0, dz = 0;
	std::uint8_t size = 0;  // 0-2
};
inline constexpr std::array<int, 3> kDowseReach{8, 24, 48};
inline constexpr int kDowsePixelsPerTile = 11, kDowseLeft = -7, kDowseRight = 7, kDowseTop = -7, kDowseBottom = 6;
inline constexpr std::size_t kDowseShown = 8, kRipeShown = 64;

// What the panel shows besides the watch: the apps' names (bank 457 by app number, as character codes), the time,
// the party, the Day Care's Pokémon and whether it has an egg, and the species' names by number (for the history).
struct PoketchText {
	std::vector<std::vector<std::uint16_t>> appNames;
	sim::clock::Moment now;
	std::vector<PoketchMember> party;
	std::vector<PoketchBoarder> dayCare;
	bool dayCareEgg = false;
	std::vector<std::vector<std::uint16_t>> speciesNames;
	// The move tester's: the types in its list's order (type numbers, kNoType last), their names by type number, and
	// its chart by type number, move type first (kTypes x kTypes).
	std::vector<std::uint8_t> typeList;
	std::vector<std::vector<std::uint16_t>> typeNames;
	std::vector<std::int8_t> typeChart;
	// The trainer counter's: the Poké Radar's chain now, and its three best (species, length), longest first.
	std::uint16_t chain = 0;
	std::array<std::array<std::uint16_t, 2>, 3> bestChains{};
	// The matchup checker's: the Day Care's rule for party members a and b, 0-3 by party order (none: fewer than two).
	std::vector<std::vector<std::uint8_t>> matchups;
	// The dowsing machine's: the hidden items not yet taken, from the player's tile, x -7 to 7 and z -7 to 6.
	std::vector<HiddenItem> hiddenItems;
	// The berry searcher's: the points of the plots with a ripe berry, and the player's, on the DS's lower screen.
	std::vector<std::array<std::uint8_t, 2>> ripePlots;
	std::optional<std::array<std::uint8_t, 2>> playerPoint;
	// The Pokétch's pictures from the ROM, for the color changer and the marking map; none draws them plain.
	const PoketchArt *art = nullptr;
	// The marking map's (poketch_places.h): its places from the ROM, the player's map block (column, row), the zones
	// of the roaming Pokémon that are active, and which of the four fixed markers show.
	const MapPlaces *places = nullptr;
	std::optional<std::array<std::int32_t, 2>> playerBlock;
	std::vector<std::uint32_t> roamerZones;
	std::array<bool, kFixedMarkers> markers{};
};
// The matchup checker's four levels as percentages, from level 0.
inline constexpr std::array<std::uint8_t, 4> kMatchupPercents{0, 20, 50, 70};

// 305's change (docs/design/poketch.md, The panel): as the DS's lower screen fades to black and back while 305 holds
// its script, the panel, given in play, shows from black and comes up; a Pokétch the game started with shows at once.
class PoketchFade {
public:
	// A field step, with whether the Pokétch is given now.
	void step(bool given);
	// The panel's darkness in 16ths (0 none, 16 black), or none while the DS still shows its old lower screen.
	[[nodiscard]] std::optional<std::uint8_t> darkness() const;

private:
	std::optional<bool> wasGiven_;             // at the last step; none before the first
	std::optional<std::uint32_t> sinceGiven_;  // steps since it was given in play
};
// The DS's brightness decrease: each colour moves toward black by darkness / 16.
void darkenPicture(render::Picture &picture, std::uint8_t darkness);

// The panel: a frame with the shown app's name over the app's face. An app with no face yet says so.
[[nodiscard]] render::Picture poketchPicture(const formats::Font &font, const PoketchScreen &screen,
											 const script::watch::Watch &watch, const PoketchText &text);

}  // namespace pt::apps
