#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"

// The title screen's top screen and the main menu after it (docs/design/title-screen.md): the bands, the blended
// gradient over them, the logo and the blinking PRESS START; then CONTINUE, with the save's player, time and badges,
// and NEW GAME.
namespace pt::apps {

// PRESS START: bank 609, entry 0.
inline constexpr std::uint16_t kTitleBank = 609, kPressStart = 0;
// Frames after the title appears: PRESS START first shows at kTitleFirstShown, then kTitleBlink frames on and as many
// off (title-screen.md, Timing).
inline constexpr std::uint32_t kTitleFirstShown = 66, kTitleBlink = 32;

struct TitleArt {
	formats::g2d::Tiles bandTiles, logoTiles;
	formats::g2d::Screen bands, gradient, logo;
	std::vector<std::uint16_t> colors, logoColors;  // the bands' and gradient's 16 rows; the logo's 256
	formats::Font font;
	std::vector<std::uint16_t> pressStart;  // character codes
};

[[nodiscard]] rom::Result<TitleArt> readTitleArt(const fs::Tree &tree);

// Whether PRESS START shows `frame` frames after the title appeared.
[[nodiscard]] bool pressStartShown(std::uint32_t frame);

// The top screen `frame` frames after the title appeared.
[[nodiscard]] render::Picture titlePicture(const TitleArt &art, std::uint32_t frame);

// The main menu's lines: bank 550.
inline constexpr std::uint16_t kMainMenuBank = 550, kContinueLine = 0, kNewGameLine = 1, kPlayerLabel = 12,
							   kTimeLabel = 13, kBadgesLabel = 15, kNameValue = 16, kTimeValue = 17, kBadgesValue = 19;

struct MainMenuArt {
	formats::g2d::Tiles frame, cursorFrame;      // a row's frame: nine tiles each, in reading order
	std::vector<std::uint16_t> frameColors;      // 16
	std::vector<std::uint16_t> textColors;       // 16: the letters' colours
	formats::Font font;
	std::vector<formats::Message> lines;         // bank 550
};

[[nodiscard]] rom::Result<MainMenuArt> readMainMenuArt(const fs::Tree &tree);

// What CONTINUE shows of the save.
struct ContinueInfo {
	std::vector<std::uint16_t> player;  // character codes
	bool girl = false;
	std::uint16_t hours = 0;
	std::uint8_t minutes = 0;
	std::uint8_t badges = 0;
	bool operator==(const ContinueInfo &) const = default;
};

enum class MainMenuChoice : std::uint8_t { None, Continue, NewGame, Back };

struct MainMenu {
	std::optional<ContinueInfo> save;  // none: NEW GAME alone
	std::uint8_t cursor = 0;           // the row
	std::uint32_t frame = 0;           // frames since it opened
	bool operator==(const MainMenu &) const = default;
};

// One frame of the menu with the keys pressed this frame.
[[nodiscard]] MainMenuChoice stepMainMenu(MainMenu &menu, input::Actions pressed);

// The red part of the cursor's frame colour `frame` frames after the menu opened (title-screen.md, Main menu).
[[nodiscard]] std::uint8_t cursorRed(std::uint32_t frame);

[[nodiscard]] render::Picture mainMenuPicture(const MainMenuArt &art, const MainMenu &menu);

}  // namespace pt::apps
