#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "apps/play.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "render/renderer.h"
#include "render/types.h"
#include "script/state.h"

// The cut-in command 197 shows before a field move (docs/design/field-moves.md, docs/re/field-moves.md): a band
// across the top screen with the player's figure, and the Pokémon passing through it.
namespace pt::apps {

inline constexpr const char *kCutInArchive = "data/field_cutin.narc";

// Where the cut-in is, `elapsed` frames after 197 (ScriptState::CutIn::elapsed).
struct CutInLook {
	// The window that shows the band and its sprites, as the game sets it: x1 <= x < x2, y1 <= y < y2.
	std::int32_t x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	std::int32_t pokemonX = 0;  // the Pokémon's centre; its y is kCutInY
	bool sprites = false;       // the figure and the Pokémon are drawn
	std::optional<std::uint16_t> figureFrame;  // frames of the figure's animation run, once the band is open
	std::uint16_t streakSteps = 0;             // steps the streaks have moved
	// The rows a streak or the figure must lie within to show: the window a step before, until it starts to close.
	std::int32_t streakY1 = 0, streakY2 = 0;
};
inline constexpr std::int32_t kCutInY = 96;
[[nodiscard]] CutInLook cutInLook(std::uint16_t elapsed);

struct CutInArt {
	formats::g2d::Tiles bandTiles;
	formats::g2d::Screen band;
	std::array<std::uint16_t, 16> bandColors{};
	formats::g2d::Tiles figureTiles;
	formats::g2d::Cells figureCells;
	formats::g2d::Animations figureAnimations;
	formats::g2d::Palettes figureColors;
	formats::g2d::Tiles streakTiles;
	formats::g2d::Cells streakCells;
	formats::g2d::Animations streakAnimations;
	formats::g2d::Palettes streakColors;
	// The streaks' table in overlay 6: where each starts, how far it moves a step, and its sequence (0 behind the
	// figure, 1 in front).
	struct Streak {
		std::int32_t x = 0, y = 0, speed = 0;
		std::uint32_t sequence = 0;
	};
	std::vector<Streak> streaks;
};
// The boy's figure, or the girl's when `girl` (the player's look; field-moves.md, Cut-in).
[[nodiscard]] rom::Result<CutInArt> readCutInArt(const rom::Image &image, const fs::Tree &tree, bool girl);

// The top screen's 256 x 192 picture of the cut-in: clear outside the window, so the field shows there.
[[nodiscard]] render::Picture cutInPicture(const CutInArt &art, const CutInLook &look, const assets::PokemonSprite &pokemon);

// The cut-in over the field in play: its picture made again each frame it changes, kept until drawn.
class CutInPlay {
public:
	[[nodiscard]] static rom::Result<CutInPlay> create(const rom::Image &image, const fs::Tree &tree);

	// The overlay for `cutIn`, for a player who is the girl when `girl`, its Pokémon female when `female`, in
	// `form`; none without a cut-in. The texture stays until pictureEnded after the picture that drew it.
	[[nodiscard]] rom::Result<std::optional<PlayDrawing::Overlay>> overlay(render::Renderer &renderer,
																			const std::optional<script::CutIn> &cutIn,
																			bool girl, bool female, std::uint8_t form);
	void pictureEnded();
	// Drops the textures, for a new renderer.
	void forget();

private:
	CutInPlay(const fs::Tree &tree, std::array<CutInArt, 2> arts) : tree_(&tree), arts_(std::move(arts)) {}

	const fs::Tree *tree_;
	std::array<CutInArt, 2> arts_;  // the boy's, the girl's
	std::optional<assets::SpriteChoice> spriteOf_;
	assets::PokemonSprite sprite_;
	// What the drawn picture shows: the Pokémon, the frame and the player's look.
	struct Shown {
		std::uint16_t species = 0;
		bool female = false;
		std::uint16_t elapsed = 0;
		bool girl = false;
		bool operator==(const Shown &) const = default;
	};
	std::optional<Shown> drawn_;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
};

}  // namespace pt::apps
