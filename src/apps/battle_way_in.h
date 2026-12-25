#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <vector>

#include "formats/model_texture.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"

// The way from the field into a battle (docs/design/battle-view.md, The way in): one or two blinks, then the field's
// picture is taken apart by the place, the levels and who the foe is; then black or white until the battle opens.
// Drawing only: the battle waits the same frames whatever is drawn.
namespace pt::apps {

// The ways by the place, 0-11.
inline constexpr std::uint8_t kPlaceWays = 12;
// The first of each kind of foe with ways of their own: a Gym Leader's each, then the League's, each of the Elite Four's
// and the Champion's; a legendary Pokémon's two, of which the brightness alone is drawn; Team Galactic's, its commanders'
// and boss's; two trainers'; and another double battle's.
inline constexpr std::uint8_t kLeaderWay = 12, kLeagueWay = 20, kChampionWay = 24, kLegendWay = 25, kGalacticWay = 27, kBossWay = 28, kTwoTrainersWay = 29, kDoubleWay = 30;
inline constexpr std::uint8_t kWays = 31;
// The way of a Gym Leader, one of the League or of Team Galactic by their trainer class; none for another class.
[[nodiscard]] std::optional<std::uint8_t> ownWay(std::uint8_t trainerClass);
// On `ground` (Game::BattlePlace), against a first Pokémon of a higher level than the player's or not, a trainer's or not.
[[nodiscard]] std::uint8_t wayIntoBattle(std::uint8_t ground, bool higher, bool trainer);
// The frames from the way's start until the battle's first picture.
[[nodiscard]] std::uint32_t wayInFrames(std::uint8_t way);

// A piece of one frame, in the DS screen's dots: corners in order around it, each with its place on its sheet (0-1).
struct WayInPiece {
	enum class Sheet : std::uint8_t { Field, SmallBall, LargeBall, Band, BandRight, Leader, Player, Sign, SignLines, Name, Plain };
	Sheet sheet = Sheet::Field;
	std::array<std::array<float, 2>, 4> at{};
	std::array<std::array<float, 2>, 4> from{};
	std::array<std::uint8_t, 4> color{255, 255, 255, 255};  // multiplied with the sheet's
};
// The pieces of the frame `elapsed` frames after the start, in the order drawn, over black.
[[nodiscard]] std::vector<WayInPiece> wayInPieces(std::uint8_t way, std::uint32_t elapsed);

// The sheets a way needs, by WayInPiece::Sheet; the others are empty, and Field is the caller's.
using WayInArt = std::array<formats::Image, static_cast<std::size_t>(WayInPiece::Sheet::Plain)>;
struct WayInPeople {
	std::span<const std::uint16_t> name;  // the foe's
	bool girl = false;                    // the player
};
[[nodiscard]] rom::Result<WayInArt> readWayInArt(const fs::Tree &tree, std::uint8_t way, const WayInPeople &people,
												 const formats::Font &font);

// Draws a way in from the field's last picture.
class WayInDrawing {
public:
	// `field` is what the field showed as the battle began.
	[[nodiscard]] static rom::Result<WayInDrawing> create(render::Renderer &renderer, const WayInArt &art, const render::Picture &field);
	// The scene lives until the next call.
	[[nodiscard]] render::Scene scene(std::uint8_t way, std::uint32_t elapsed);

private:
	std::array<std::shared_ptr<const render::Texture>, std::tuple_size_v<WayInArt>> sheets_;  // by WayInPiece::Sheet
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
