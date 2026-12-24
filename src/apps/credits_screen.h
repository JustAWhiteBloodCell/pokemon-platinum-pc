#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"

// Command 176's credits after the Hall of Fame (docs/design/field-menus.md, The credits): the lower screen's backdrops
// and pictures under bank 548's lines, which rise one pixel every two frames, then FIN until A or START. START
// skips to FIN when the game was cleared before.

namespace pt::apps {

inline constexpr std::uint16_t kCreditsBank = 548;
inline constexpr std::uint16_t kCreditsMusic = 0x4A2;  // started as the credits open

// One line of the credits: runs of letters in one colour pair each (0 the plain colours, n the colours 2n+1 and
// 2n+2 of the text's row), its row along the scroll and whether it is centred.
struct CreditsLine {
	std::vector<std::pair<std::uint8_t, std::vector<std::uint16_t>>> runs;
	std::int32_t y = 0;
	bool centred = false;
};

// A backdrop: a text screen with its tiles and colours.
struct CreditsBackdrop {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen screen;
	formats::g2d::Palettes colors;
};

// A 256-colour picture over the shared screen, moved by (x, y) as its layer's reference point.
struct CreditsPicture {
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
	std::int16_t x = 0, y = 0;
};

// The credits' art from graphic/ending.narc and their lines (bank 548 and overlay 99's line table): the lower screen's
// three backdrops, the ten pictures of scenes 1 and 3, the four of scene 5 and the text's colours. A girl's pictures
// are other members.
struct CreditsArt {
	std::array<CreditsBackdrop, 3> backdrops;
	formats::g2d::Screen pictureScreen, finalScreen;
	std::vector<CreditsPicture> pictures, finals;
	formats::g2d::Palettes text;
	formats::g2d::Palettes stars;  // scene 4's colour row 1, one palette a step
	std::vector<CreditsLine> lines;
	std::vector<std::uint16_t> fin;  // the last entry, alone on black
};

[[nodiscard]] rom::Result<CreditsArt> readCreditsArt(const fs::Tree &tree, bool girl, std::size_t glyphCount);

// What the lower screen shows on a frame: one layer (a backdrop scrolled by `scroll`, a picture, or a final picture
// mixed into the next by `mix` 16ths; scene 4's backdrop with a star palette), the fade to black of all but the text
// (16ths), the text's scroll, at the end FIN, and the whole screen's fade over all of it.
struct CreditsShot {
	std::optional<std::size_t> backdrop, picture, final;
	std::array<std::int32_t, 2> scroll{};
	std::uint8_t mix = 0;
	std::uint8_t stars = 0;  // scene 4: which of the star palettes is its backdrop's row 1
	std::uint8_t black = 0;
	std::optional<std::int32_t> textAt;  // the scroll's row at the screen's top
	bool fin = false;
	std::uint8_t allBlack = 0;
	bool operator==(const CreditsShot &) const = default;
};

class CreditsScreen {
public:
	explicit CreditsScreen(bool clearedBefore = false) : clearedBefore_(clearedBefore) {}
	// One frame: before FIN, Menu skips to it if the game was cleared before; once FIN shows, Confirm or Menu starts
	// its fade out.
	void step(const input::Actions &pressed);
	[[nodiscard]] std::uint32_t frame() const { return frame_; }
	[[nodiscard]] CreditsShot shot() const;
	// FIN has faded out: the game resets next.
	[[nodiscard]] bool ended() const;

private:
	[[nodiscard]] std::uint32_t finFrom() const;  // FIN's first pass

	bool clearedBefore_;
	std::uint32_t frame_ = 0;
	std::optional<std::uint32_t> skip_, leave_;  // the passes START skipped and FIN began to leave
};

// The backdrops' layers drawn whole, each once for each star palette it shows: a frame then only scrolls one.
class CreditsLayers {
public:
	[[nodiscard]] const render::Picture &of(const CreditsArt &art, std::size_t backdrop, std::uint8_t stars);

private:
	std::map<std::pair<std::size_t, std::uint8_t>, render::Picture> drawn_;
};

// A frame of the credits; with `layers`, the backdrops' layers are kept there between frames.
[[nodiscard]] render::Picture creditsPicture(const CreditsArt &art, const formats::Font &font, const CreditsShot &shot,
											 CreditsLayers *layers = nullptr);

}  // namespace pt::apps
