#pragma once

// Command 712's Battle Frontier record (docs/design/records-screen.md, The Battle Frontier's record): one facility's
// streaks for one kind of battle, drawn over the whole top screen.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/menu_draw.h"
#include "apps/play.h"
#include "input/controls.h"

namespace pt::apps {

inline constexpr std::uint16_t kFrontierBank = 16;
inline constexpr std::uint16_t kFrontierSound = 0x5DC;

// 712 A B: A the kind of battle (0 single, 1 double, 2 multi, 3 multi with both kinds of partner), B the facility.
enum class Facility : std::uint8_t { Tower, Factory, Castle, Hall, Arcade };
struct FrontierPage {
	Facility facility = Facility::Tower;
	std::uint8_t rules = 0;
	bool arcadeWindows = false;  // B 6, the Arcade's own number: its rows 8 pixels lower than for B 0 and 7
	std::uint16_t species = 0;   // C, the Hall's species
};
// The page 712 A B C shows, or none for A 3 at a facility other than the Tower, which the game leaves unexplained
// (O140).
[[nodiscard]] std::optional<FrontierPage> frontierPage(std::uint8_t a, std::uint8_t b, std::uint16_t c);

// What a page shows: its numbers in the order they are drawn, and the Hall's species.
struct FrontierShown {
	std::vector<std::uint32_t> numbers;
	std::uint16_t species = 0;
};

// graphic frontier_bg.narc's page (tiles 0x7C, screen 0x7B, colours 0xAA), the font, its colours (graphic/pl_font.narc
// member 6), bank 16 and the species' names.
struct FrontierArt {
	formats::Font font;
	std::vector<formats::Message> lines, species;
	formats::g2d::Tiles tiles;
	formats::g2d::Screen screen;
	std::vector<std::uint16_t> colors, letterColors;
};
[[nodiscard]] rom::Result<FrontierArt> readFrontierArt(const fs::Tree &tree);
[[nodiscard]] render::Picture frontierPicture(const FrontierArt &art, const FrontierPage &page,
											  const FrontierShown &shown);
// How many numbers the page draws.
[[nodiscard]] std::size_t frontierNumbers(const FrontierPage &page);
// The page's numbers from the frontier's u16s by id (save section 23; records-screen.md, The Battle Frontier's
// record).
[[nodiscard]] FrontierShown frontierShown(const FrontierPage &page, std::span<const std::uint16_t> frontier);

// The page in play: opens while ScriptState::frontierRecord asks for a page, and A or B closes it with
// kFrontierSound.
class FrontierRecordPlay {
public:
	[[nodiscard]] static rom::Result<FrontierRecordPlay> create(const fs::Tree &tree);
	[[nodiscard]] bool step(Game &game, const input::Actions &pressed);
	[[nodiscard]] bool open() const { return page_.has_value(); }
	[[nodiscard]] rom::Result<std::span<const PlayDrawing::Overlay>> overlays(render::Renderer &renderer,
																			   const Game &game);
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	void pictureEnded();
	void forget();

private:
	explicit FrontierRecordPlay(FrontierArt art) : art_(std::move(art)) {}

	FrontierArt art_;
	std::optional<FrontierPage> page_;
	std::vector<std::uint16_t> sounds_;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<PlayDrawing::Overlay> overlays_;
};

}  // namespace pt::apps
