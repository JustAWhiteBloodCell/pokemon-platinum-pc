#pragma once

#include <array>
#include <cstdint>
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
int creditsScene(const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
				 const std::string &picture);
int clearSaveScene(const fs::Tree &tree, const formats::Font &font, std::uint32_t at, const std::string &picture);
int fameScene(const fs::Tree &tree, const formats::Font &font, std::array<std::uint32_t, 2> at,
			  const std::string &picture);

}  // namespace pt::menu_tool
