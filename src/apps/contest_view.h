#pragma once

#include <cstdint>
#include <vector>

#include "apps/contest_screen.h"
#include "apps/menu_window.h"
#include "formats/text.h"
#include "render/types.h"

// The contest screen's picture (docs/design/contest.md, The screens). A first picture of our own, not the game's
// (O234): the menu window, the move names and numbers, and plain bars and arrows.
namespace pt::apps {

struct ContestLook {
	const formats::Font *font = nullptr;
	const MenuArt *menu = nullptr;
	std::vector<std::vector<std::uint16_t>> moveNames;  // by move, bank 648's (kMoveNameBank)
};
[[nodiscard]] render::Picture contestPicture(const ContestLook &look, const ContestScreen &screen);

}  // namespace pt::apps
