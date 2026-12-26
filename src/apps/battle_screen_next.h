#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "apps/battle_opening.h"

// Who comes in during a battle, drawing and sound only. A trainer's next Pokémon (docs/design/battle-view.md, The
// next Pokémon): the row of their balls, line 972, and the ball that opens, on one clock from the row's sound. The
// player's switch (battle-view.md, The player's switch): the fighter goes back into its ball and the next one is thrown.
// A trainer's switch (battle-view.md, In a double battle) is the first half of the one and the whole of the other.
namespace pt::apps {

struct NextFoe {
	std::array<RowBall, kRowBalls> row{};
	std::uint32_t letters = 0;            // the frames the line's letters take
	bool empty = false;                   // the foe's place and its HP box's are, till the clock says otherwise
	std::optional<std::uint32_t> frames{};  // since the row's sound; none: it has not begun, as SHIFT's question waits
	std::uint8_t battler = 1;
	bool ofFour = false;                  // a double battle's

	[[nodiscard]] BattleOpening::Heard step();
	// The line's letters are out this many frames early.
	void hasten(std::uint32_t early);
};

// The frames from the row's sound to the line, and from the line's last letter to the ball's opening and from there to
// the menu.
inline constexpr std::uint32_t kNextRowToLine = 24, kNextLettersToOpen = 96, kNextOpenToMenu = 39;
// The waits after a Pokémon has come out are less what its species adds: its animation (entranceWait), and in a double battle,
// for one of the player's side, its cry's delay (cryWait).
// From the answer to SHIFT's question that keeps the fighter to the row's sound.
inline constexpr std::uint32_t kKeepToRow = 15;

// In a double battle, from a ball's opening to the next one's row or line: after a foe's and after the player's side's.
inline constexpr std::uint32_t kNextOpenToNext = 27, kOutOpenToNext = 77;

// The trainer's row as `state` has it: their party, the one that comes in changed places with the first.
[[nodiscard]] std::array<RowBall, kRowBalls> nextRow(const sim::battle::BattleState &state);
// The row of both a double battle's foes: three of battler 1's trainer's and three of battler 3's, as `states` have each
// party of `sizes`; one that `waits` has nobody in the fallen one's place yet. One trainer's row has six, both out first.
[[nodiscard]] std::array<RowBall, kRowBalls> rowOfTwo(const std::array<const sim::battle::BattleState *, 2> &states,
													  const std::array<bool, 2> &waits, const std::array<std::uint8_t, 2> &sizes);

void stageNextFoe(BattleStage &stage, const NextFoe &next, const OpeningArt &art, std::uint16_t ball);

// A fighter that goes back by choice, a trainer's too, and the player's side's next one that is thrown.
struct OwnSwitch {
	enum class Part : std::uint8_t { None, GoesBack, ComesOut };  // each on a clock of its own, from its line's start
	Part part = Part::None;
	std::uint32_t backLetters = 0, outLetters = 0;  // the frames the lines' letters take
	std::uint32_t frames = 0;
	std::uint8_t battler = 0;
	bool ofFour = false;  // a double battle's

	void start(Part which) { part = which, frames = 0; }
	[[nodiscard]] BattleOpening::Heard step();
	void hasten(std::uint32_t early);  // as NextFoe's
};

// The frames from the last letter of the line that calls back to the next line, and from that one's to the menu or the
// turn's first move; in a single battle to where its animation begins.
inline constexpr std::uint32_t kBackToRow = 94;  // a trainer's, to the frame before the row's sound
inline constexpr std::uint32_t kBackToOutLine = 104, kOutLettersToOpen = 76, kOutLettersToTurn = 164, kOutLettersToStands = 69;

// The line that calls one of the player's back in a double battle, whatever the foes' HP; the next one's is 979, as in
// the others' (battle-view.md, In a double battle).
inline constexpr std::uint16_t kCallsBackInDouble = 985;

// `ball` is what the one going back or coming out is in.
void stageOwnSwitch(BattleStage &stage, const OwnSwitch &own, const OpeningArt &art, std::uint16_t ball);

// The line that calls the player's fighter back in a single battle: by how much of its HP the foe has lost since anyone
// last came in.
[[nodiscard]] std::uint16_t callingLine(const sim::battle::BattleState &state);
// The line that sends the player's next one out in a single battle: by how much of its HP the foe has left.
[[nodiscard]] std::uint16_t sendingLine(const sim::battle::Battler &foe);

}  // namespace pt::apps
