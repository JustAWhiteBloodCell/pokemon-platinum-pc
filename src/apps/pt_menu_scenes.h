#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// pt_menu's pictures of 176's and 428's scenes (pt_menu.cpp's usage), and what pt_menu.cpp shares with them.
namespace pt::menu_tool {

// The message on stderr; returns 1.
int fail(const std::string &message);
// The species' names (text.md).
inline constexpr std::uint16_t kSpeciesNames = 412;
// As a PPM, magenta where clear; 0, or 1 when it cannot be written.
int writePicture(const render::Picture &drawn, const std::string &path);

int hatchScene(const rom::Image &image, const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
			   const std::string &picture);
// 548's move-learning screen (--learn) for a level-5 Turtwig (Tackle, Withdraw) taught Swords Dance, as it is FRAME
// frames after 548, the keys pressed on their frames ("80:right,160:a"), as tools/harness/menu_move_learn.py presses
// them.
int learnScene(const rom::Image &image, const fs::Tree &tree, const formats::Font &font, std::uint32_t frame,
			   const std::string &keys, const std::string &picture);
// 257's contest screen (--stage) for a level-10 Turtwig (Tackle, Growl), Normal cool, mode 2, as it is FRAME frames
// after it opens, the keys pressed on their frames ("2:a,30:up").
int stageScene(const rom::Image &image, const fs::Tree &tree, const formats::Font &font, std::uint32_t frame,
			   const std::string &keys, const std::string &picture);
int creditsScene(const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
				 const std::string &picture);
int clearSaveScene(const fs::Tree &tree, const formats::Font &font, std::uint32_t at, const std::string &picture);
// 404's party screen (--contest): Turtwig and Chimchar at level 5, male, member n able if bit n of `able` is set, the
// cursor on `cursor` and the icons in `iconFrame`; with `menu`, the menu open for that member, its cursor on `item`.
int contestScene(const fs::Tree &tree, const formats::Font &font, std::uint8_t able, std::uint8_t cursor,
				 std::uint8_t iconFrame, std::optional<std::array<std::uint8_t, 2>> menu, const std::string &picture);
int fameScene(const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
			  const std::string &picture);

}  // namespace pt::menu_tool
