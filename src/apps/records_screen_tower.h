#pragma once

// Command 473's Battle Tower record (docs/design/records-screen.md, The Battle Tower's record): a page of two battle
// rooms' win streaks, drawn over the whole top screen.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/play.h"
#include "input/controls.h"

namespace pt::apps {

// Bank 22 of msgdata/pl_msg.narc: the page's title by room kind, the rooms' names, the last and best streaks' labels
// and the streak's format (buffer 0).
inline constexpr std::uint16_t kTowerBank = 22, kTowerPrevious = 9, kTowerRecord = 11, kTowerStreak = 13;
inline constexpr std::uint16_t kTowerSound = 0x5DC;

// The page of 473 A B with A 0: B 0 the single and double rooms, B 1 the multi and link rooms.
struct TowerPage {
	std::uint16_t rooms = 0;
};
// Each room's frontier u16s (save section 23): the last streak at 2i + 1, the best at 2i.
struct TowerStreaks {
	std::array<std::uint16_t, 2> previous{}, best{};
};
[[nodiscard]] TowerStreaks towerStreaks(const TowerPage &page, const std::array<std::uint16_t, 10> &frontier);

// graphic/btower.narc's page (tiles 5, colours 4, screen 6), the font, its title's colours and bank 22.
struct TowerArt {
	formats::Font font;
	std::vector<formats::Message> lines;
	formats::g2d::Tiles tiles;
	std::vector<std::uint16_t> colors, titleColors;  // titleColors: graphic/pl_font.narc member 6
	formats::g2d::Screen screen;
};
[[nodiscard]] rom::Result<TowerArt> readTowerArt(const fs::Tree &tree);
[[nodiscard]] render::Picture towerPicture(const TowerArt &art, const TowerPage &page, const TowerStreaks &streaks);

// The page in play: opens while ScriptState::towerRecord is set with A 0, and A or B closes it with kTowerSound.
class TowerRecordPlay {
public:
	[[nodiscard]] static rom::Result<TowerRecordPlay> create(const fs::Tree &tree);
	[[nodiscard]] bool step(Game &game, const input::Actions &pressed);
	[[nodiscard]] bool open() const { return page_.has_value(); }
	[[nodiscard]] rom::Result<std::span<const PlayDrawing::Overlay>> overlays(render::Renderer &renderer,
																			   const Game &game);
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	void pictureEnded();
	void forget();

private:
	explicit TowerRecordPlay(TowerArt art) : art_(std::move(art)) {}

	TowerArt art_;
	std::optional<TowerPage> page_;
	std::vector<std::uint16_t> sounds_;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<PlayDrawing::Overlay> overlays_;
};

}  // namespace pt::apps
