#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "apps/battle_view.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "rom/rom.h"

// The balls of a battle's pictures (docs/design/battle-view.md, Opening and Catching): their art, how they turn, how a
// Pokémon grows out of one, and the ball thrown at a wild Pokémon. Drawing only.
namespace pt::apps {

// The screen's tasks, and so its pictures' steps, run every second frame (battle-view.md, Opening).
inline constexpr std::int64_t kPassFrames = 2;
// The whole passes in `frames`, as an index.
[[nodiscard]] constexpr std::size_t passesIn(std::uint32_t frames) { return frames / static_cast<std::uint32_t>(kPassFrames); }

// A ball's cells: the ball turning, then half open, then open (twice as wide and high as the others).
inline constexpr std::size_t kTurnCells = 8, kHalfOpenCell = 8, kOpenCell = 9, kBallCells = 10;

// The files of a set of pictures in a NARC: the members of its tiles, colours and cells.
struct PictureMembers {
	std::size_t tiles, colors, cells;
	std::string_view colorsArchive{};  // the colours' archive, empty: the others'
};
// Cells 0 to `count` - 1, each in a square of 2 x `half` dots about its origin.
[[nodiscard]] rom::Result<std::vector<formats::Image>> readCellPictures(const fs::Tree &tree, std::string_view archive,
																		PictureMembers at, std::size_t count, std::uint32_t half);
// A ball's kBallCells pictures by its item; one that is no ball is a Poké Ball.
[[nodiscard]] rom::Result<std::vector<formats::Image>> readBallPictures(const fs::Tree &tree, std::uint16_t item);

// `picture` turned about its middle, `angle` in 65536ths of a turn, clockwise; what turns out of its square is cut.
[[nodiscard]] formats::Image turnedPicture(const formats::Image &picture, std::int32_t angle);

// The cell a rolling ball shows `pass` passes into its round.
[[nodiscard]] std::size_t rollingCell(std::int64_t pass);

// Adds ball picture `cell` to the stage, its middle at (x, y).
void placeBall(BattleStage &stage, const std::vector<formats::Image> &pictures, std::size_t cell, std::int64_t x,
			   std::int64_t y, Tint tint = {}, std::int32_t angle = 0);

// The balls' items are 1 to kLastBall.
inline constexpr std::uint16_t kLastBall = 16;
// The ball's colour on what comes out of it, by item; item 0 is not a ball (battle-view.md, Opening).
using BallColors = std::array<std::uint16_t, kLastBall + 1>;
inline constexpr rom::CodeTable kBallColors{assets::kBattleOverlay, 0x3406E};
[[nodiscard]] rom::Result<BallColors> readBallColors(rom::Bytes table);
[[nodiscard]] rom::Result<BallColors> readBallColors(const rom::Image &image);

// A Pokémon `frames` after its ball `item` let it out: it grows from nothing, then the ball's colour leaves it.
[[nodiscard]] PokemonShown grownOut(const BallColors &colors, std::uint16_t item, std::uint32_t frames);
inline constexpr std::uint32_t kGrownAt = 16;  // when it has its full size

// The throw's frames, from its sound (battle-view.md, Catching). Those after the ball shuts are kMasterEarlier sooner
// with a Master Ball.
inline constexpr std::uint32_t kOpenAt = 39, kFoeGoneAt = 105, kShutAt = 130, kFirstShakeAt = 272, kShakeEvery = 70,
							   kClickAfterShake = 64, kMasterEarlier = 4;
// When the ball breaks open after `shakes` shakes, and from then until the Pokémon comes out.
inline constexpr std::array<std::uint32_t, 4> kBreakAt{285, 355, 425, 505};
inline constexpr std::uint32_t kOutAfterBreak = 2;

struct BallThrow {
	std::uint16_t ball = 0;   // its item
	std::uint8_t shakes = 0;  // shown: three on a catch
	bool caught = false;
	std::uint32_t frames = 0;  // since the throw's sound

	// How much sooner than the table a time after the ball shuts comes.
	[[nodiscard]] std::uint32_t earlier() const;
};

// Where the ball and the foe stand on this frame; `pictures` are the ball's.
// `battler` is the foe it is thrown at, one of four where it is not a single battle's.
[[nodiscard]] BattleStage throwStage(const BallThrow &thrown, const std::vector<formats::Image> &pictures, const BallColors &colors,
									 std::optional<std::uint8_t> ofFour = std::nullopt);

}  // namespace pt::apps
