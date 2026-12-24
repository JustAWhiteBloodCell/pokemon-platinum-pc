#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "apps/game_audio.h"
#include "formats/g2d.h"
#include "formats/save.h"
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

// The game's words when it loads the save before the newest one: bank 406, entry 0.
inline constexpr std::uint16_t kSaveNoticeBank = 406, kOlderSaveEntry = 0;

struct MainMenuArt {
	formats::g2d::Tiles frame, cursorFrame;      // a row's frame: nine tiles each, in reading order
	std::vector<std::uint16_t> frameColors;      // 16
	std::vector<std::uint16_t> textColors;       // 16: the letters' colours
	formats::Font font;
	std::vector<formats::Message> lines;         // bank 550
	formats::Message olderSave;                  // bank 406's entry
};

[[nodiscard]] rom::Result<MainMenuArt> readMainMenuArt(const fs::Tree &tree);

// What the player is told before the main menu when a load does not give the newest save (title-screen.md, The save's
// notice), in lines of character codes: the game's words for Older, ours for Damaged, none for None.
using NoticeLines = std::vector<std::vector<std::uint16_t>>;
[[nodiscard]] NoticeLines saveNoticeLines(const MainMenuArt &art, formats::SaveFallback fallback);
// The notice's screen: the menu's backdrop and one window along its bottom.
[[nodiscard]] render::Picture saveNoticePicture(const MainMenuArt &art, const NoticeLines &lines);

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

// What the title and the menu play (title-screen.md, Sounds): the title's music, which fades out over kTitleMusicFade
// frames as A calls out kTitleSpecies, and the menu's sound for a key that does something.
inline constexpr std::uint16_t kTitleMusic = 1173, kTitleSpecies = 487, kTitleMusicFade = 120, kMainMenuSound = 1500;

// From the title to the game: the title until A, then the main menu, or with no save straight to NEW GAME
// (title-screen.md, Flow). B in the menu goes back to the title. A notice stands before the first menu until A or B.
struct TitleFlow {
	bool inMenu = false;
	std::uint32_t titleFrame = 0;  // frames since the title appeared
	MainMenu menu;                 // its save says whether there is one
	NoticeLines notice;            // emptied once read
	std::uint32_t frames = 0;      // frames since the flow began, which the new game's seeds take
	AudioCue cue;                  // what this frame starts, for whoever plays it
	bool operator==(const TitleFlow &) const = default;
};

// One frame with the keys pressed this frame: Continue or NewGame when the flow ends, else None.
[[nodiscard]] MainMenuChoice stepTitleFlow(TitleFlow &flow, input::Actions pressed);

[[nodiscard]] render::Picture titleFlowPicture(const TitleArt &title, const MainMenuArt &menu, const TitleFlow &flow);

}  // namespace pt::apps
