#pragma once

// The field menu tests' helpers and the cases with the player's ROM, split over field_menu*_test.cpp (one executable).

#include <array>
#include <cstdint>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "formats/text.h"
#include "rom/rom.h"

namespace pt::field_menu_test {

inline std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

inline std::array<std::uint8_t, 4> at(const render::Picture &p, std::uint32_t x, std::uint32_t y) {
	const std::size_t i = (std::size_t{y} * p.extent.width + x) * 4;
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

// Frame tile t is all colour t + 1; colour n of the frame is n x 1000, of the window n x 2000 + 1.
inline apps::MenuArt art() {
	apps::MenuArt a;
	a.frame.bits = 4;
	for (std::uint8_t t = 0; t < 9; ++t) {
		const auto v = static_cast<std::uint8_t>((t + 1) | (t + 1) << 4);
		a.frame.data.insert(a.frame.data.end(), 32, v);
	}
	for (std::uint16_t n = 0; n < 16; ++n) {
		a.frameColors[n] = static_cast<std::uint16_t>(n * 1000);
		a.windowColors[n] = static_cast<std::uint16_t>(n * 2000 + 1);
	}
	return a;
}

// Every glyph one ink pixel at its top left, 8 wide.
inline formats::Font font() {
	formats::Font f;
	f.glyphs.resize(0x120);
	f.widths.assign(0x120, 8);
	for (auto &g : f.glyphs) {
		g[0] = 1;
	}
	return f;
}

inline input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

// How many of `menu`'s opaque pixels the scene drawn at `at` does not show.
inline std::size_t differing(const render::Picture &drawn, const render::Picture &menu, std::array<std::uint32_t, 2> at) {
	std::size_t differ = 0;
	for (std::uint32_t y = 0; y < menu.extent.height; ++y) {
		for (std::uint32_t x = 0; x < menu.extent.width; ++x) {
			const std::size_t m = (std::size_t{y} * menu.extent.width + x) * 4;
			const std::size_t d = ((std::size_t{at[1]} + y) * drawn.extent.width + at[0] + x) * 4;
			if (menu.rgba[m + 3] == 255 && !std::equal(&menu.rgba[m], &menu.rgba[m + 3], &drawn.rgba[d])) {
				++differ;
			}
		}
	}
	return differ;
}

// The cases with the player's ROM, each described where it is defined; playersRom runs them.
void drawnInPlay(const rom::Image &image);
void partyUses(const rom::Image &image);
void overlaysInOrder();
void memberRows();
void switchInPlay(const rom::Image &image);
void memberItems(const rom::Image &image);
void hatchInPlay(const rom::Image &image, bool yes);
void contestInPlay(const rom::Image &image);
void fameInPlay(const rom::Image &image);
void flyByMap(const rom::Image &image);
void townMapView(const rom::Image &image);
void bagPick(const rom::Image &image);
void groupName(const rom::Image &image);
void geonet(const rom::Image &image);
void scratchCards(const rom::Image &image);
void contestRecord(const rom::Image &image);
void legendScene(const rom::Image &image);
void dexInPlay(const rom::Image &image);
void cardInPlay(const rom::Image &image);
void optionsInPlay(const rom::Image &image);
void partyPickInPlay(const rom::Image &image);
void contestPickInPlay(const rom::Image &image);
void teamPickInPlay(const rom::Image &image);
void dayCarePickInPlay(const rom::Image &image);
void itemMenuInPlay(const rom::Image &image);
void trashInPlay(const rom::Image &image);
void repelInPlay(const rom::Image &image);
void namingInPlay(const rom::Image &image);
void giveTiming(const fs::Tree &tree);
void medicineTiming(const fs::Tree &tree);
void medicineInPlay(const rom::Image &image);
void giveInPlay(const rom::Image &image);
void teachInPlay(const rom::Image &image);
void teachByMouse(const rom::Image &image);
void forgetInPlay(const rom::Image &image);

}  // namespace pt::field_menu_test
