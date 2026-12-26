#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/battle_ball.h"
#include "apps/battle_view.h"
#include "apps/game_audio.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "sim/battle/state.h"

// How a battle opens (docs/design/battle-view.md, Opening): the platforms slide in with the foe and the trainers, the
// trainers' balls are shown, each trainer leaves and their Pokémon comes out of its ball. Each part has its own clock,
// so parts run beside each other and beside the lines. Drawing and sound only.
namespace pt::apps {

enum class OpeningPart : std::uint8_t {
	Slide,       // from white: the platforms, the background and who stands on the platforms
	Rows,        // both trainers' six balls come in
	FoeRowGone,
	PlayerRowGone,
	FoeThrow,    // the foe's trainers leave; their balls open, then their HP boxes come
	PlayerThrow,
	Count,
};
inline constexpr auto kOpeningParts = static_cast<std::size_t>(OpeningPart::Count);

// A trainer's Pokémon in their row of six balls.
enum class RowBall : std::uint8_t { Well, Status, Fainted, Empty };
inline constexpr std::size_t kRowBalls = 6;

struct BattleOpening {
	bool trainer = false;  // the foe is a trainer's: the picture on their platform is the trainer
	std::array<std::array<RowBall, kRowBalls>, 2> rows{};             // the player's, the foe's
	std::array<std::optional<std::uint32_t>, kOpeningParts> frames{};  // of each part since it began
	bool ofFour = false;      // a double battle's
	bool twoTrainers = false;  // and the foes are of two
	// By battler, the frames since it began to grow out of its ball and since its HP box began to come.
	std::array<std::optional<std::uint32_t>, 4> outs{}, boxes{};

	void start(OpeningPart part) { frames[static_cast<std::size_t>(part)] = 0; }
	[[nodiscard]] std::optional<std::uint32_t> since(OpeningPart part) const { return frames[static_cast<std::size_t>(part)]; }

	// What one frame asks to be heard: sounds, and the battlers that cry.
	struct Heard {
		std::vector<PannedSound> sounds;
		std::vector<std::uint8_t> cries;
	};
	[[nodiscard]] Heard step();
};

// The frames of an opening's steps that the lines wait for: until the rows come and until the first line of a
// trainer's battle, until a wild Pokémon stands there and until its line, and from a throw to the menu.
inline constexpr std::uint32_t kRowsAt = 97, kRowsToLine = 3, kStandsAt = 121, kStandsToLine = 59, kThrowToMenu = 191;
// Those after a Pokémon stands there are for one that cries at once: its species' delay (cryWait) is added.
// From the start of the foe's trainer's line about their Pokémon to the player's own.
inline constexpr std::uint32_t kFoeSendsOut = 149;
// And at least this long after its letters and its line break, which are out later at the slow text speed
// (battle-view.md, Letters).
inline constexpr std::uint32_t kSentOutStays = 4;

// A row's balls from a party's: eggs and empty places are left out, and the rest move up.
[[nodiscard]] std::array<RowBall, kRowBalls> rowOf(const std::vector<sim::battle::Battler> &party);

struct OpeningArt {
	std::vector<formats::Image> back;                  // the player's trainer from behind, picture by picture
	std::array<std::vector<formats::Image>, 2> ball;   // the player's, the foe's: readBallPictures'
	std::vector<formats::Image> row;                   // the rows' balls and bars, by cell
	std::vector<formats::Image> thrown;                // the ball thrown at a wild Pokémon, by cell
	BallColors colors{};
	std::vector<formats::Image> second;                // battler 2's ball in a double battle, empty: as the player's
};
// `balls` are the items the two Pokémon are in.
[[nodiscard]] rom::Result<OpeningArt> readOpeningArt(const fs::Tree &tree, const BallColors &colors, bool girl,
													 std::array<std::uint16_t, 2> balls);

// Where everything stands on this frame. `foeTrainers` are the foes' trainers' front pictures, `balls` the items the
// battlers are in.
[[nodiscard]] BattleStage openingStage(const BattleOpening &opening, const OpeningArt &art,
									   const std::array<formats::Image, 2> &foeTrainers, const std::array<std::uint16_t, 4> &balls);

// The parts that a Pokémon coming in later shows too (battle-view.md, The next Pokémon).
inline constexpr std::uint16_t kBallRowSound = 0x711, kBallOpenSound = 0x706;
// From the start of the foe's throw to its ball's opening.
inline constexpr std::uint32_t kFoeBallOpensAt = 46;
// Where a Pokémon's ball opens, its middle, and the dots a foe's trainer's row of balls is above a single battle's.
struct BallPlace {
	std::int64_t x = 0, y = 0;
	std::int64_t rowUp = 0;
};
[[nodiscard]] BallPlace ballPlace(std::uint8_t battler, bool ofFour);
// The foe's ball at `at`, `frames` after the start of the throw.
void placeFoeBall(BattleStage &stage, const OpeningArt &art, std::uint32_t frames, const BallPlace &at);
// From the start of the player's throw to its ball's opening, and that ball from the time it leaves the hand, whose place
// across is `hand`, till it is gone at `to`.
inline constexpr std::uint32_t kPlayerBallOpensAt = 94;
// In a double battle's opening: the frames from the first ball of a side to the second one's opening.
inline constexpr std::uint32_t kSecondBallAfter = 25;
// `pictures` are the ball's, which opens `later` than a first one.
void placePlayerBall(BattleStage &stage, const std::vector<formats::Image> &pictures, std::uint32_t frames, std::int64_t hand,
					 const BallPlace &to, std::uint32_t later = 0);
// The ball of battler `battler` that stands where it opens and shuts, half open or shut.
void placeStandingBall(BattleStage &stage, const OpeningArt &art, std::uint8_t battler, bool ofFour, bool open);
// A foe's trainer's row of balls by itself, `up` dots above the opening's, `frames` after its sound: it comes in as one
// and stands.
void placeFoeRow(BattleStage &stage, const OpeningArt &art, const std::array<RowBall, kRowBalls> &row,
				 std::uint32_t frames, std::uint8_t opacity, std::int64_t up);
// The dots an HP box is outside its place `frames` after it began to come; none: not there yet.
[[nodiscard]] std::optional<std::int32_t> boxComing(std::uint32_t frames);

}  // namespace pt::apps
