#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "apps/menu_window.h"
#include "apps/party_screen.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/renderer.h"
#include "render/types.h"
#include "sim/ball_capsules.h"

// Command 169's screen, the PC's Ball Capsule editor (docs/design/ball-capsules.md).
namespace pt::apps {

// Bank 8 of msgdata/pl_msg.narc.
enum class CapsuleEntry : std::uint8_t {
	Edit, Quit, Set, Remove, Shift, Confirm, Cancel, Which, What, Removed, ShiftWith, Shifted, Finished, Shows, QuitIt,
	NoRoom, NoneLeft, Count
};

// application/custom_ball/data/cb_data.narc's screens and sprites, and the seals' own pictures by id (0 has none).
struct CapsuleLayer {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen map;
};
struct CapsuleSprite {
	formats::g2d::Tiles tiles;
	formats::g2d::Cells cells;
	formats::g2d::Palettes colors;
};
struct CapsuleArt {
	CapsuleLayer grid, stage, ball, panel;
	std::vector<std::uint16_t> upperColors, lowerColors, countColors;
	CapsuleSprite capsules, cursors, back, on, preview, plates, corners;
	formats::g2d::Animations cornerTurns;
	formats::g2d::Cells listCells, placedCells;
	formats::g2d::Palettes sealColors;
	std::vector<std::optional<formats::g2d::Tiles>> seals;
	std::vector<std::vector<std::uint16_t>> sealNames;
	std::vector<formats::Message> texts;
	std::vector<std::uint16_t> partyFirst, partyAgain, set, cancel;
	formats::Message partyAsk, partySet;
	formats::Font font, plateFont;
	[[nodiscard]] const formats::Message &text(CapsuleEntry n) const { return texts.at(static_cast<std::size_t>(n)); }
};
[[nodiscard]] rom::Result<CapsuleArt> readCapsuleArt(const fs::Tree &tree, std::size_t glyphs);

struct CapsuleLook {
	const CapsuleArt *art = nullptr;
	const PartyArt *party = nullptr;
	const MenuArt *menu = nullptr;
	const std::vector<std::uint16_t> *yes = nullptr, *no = nullptr;
};

// The grid of twelve: a capsule has another picture with seals on it, and its member's icon.
inline constexpr std::size_t kCapsuleColumns = 4;
struct CapsuleGrid {
	std::array<bool, formats::kBallCapsules> sealed{};
	std::array<const PartyIcon *, formats::kBallCapsules> icons{};
	std::size_t cursor = 0;
	std::optional<std::size_t> shifting;  // the first of two
	std::optional<CapsuleEntry> says;
	std::vector<CapsuleEntry> rows;  // the menu's; none while it is closed
	std::size_t row = 0;
};
[[nodiscard]] render::Picture capsuleGridPicture(const CapsuleLook &look, const CapsuleGrid &grid);
[[nodiscard]] std::optional<std::size_t> capsuleAt(std::array<int, 2> pixel);
[[nodiscard]] std::array<int, 2> capsuleMenuAt(std::size_t rows);  // the menu's window, its frame's top left
inline constexpr int kCapsuleMenuWidth = 88;

// The editor: a capsule beside the seals' list, and its buttons.
enum class CapsuleButton : std::uint8_t { Back, On, Preview, Confirm, Cancel, Count };
inline constexpr std::size_t kSealCells = 8;
struct CapsuleEditor {
	const sim::capsules::Edit *edit = nullptr;
	std::array<std::uint8_t, kSealCells> cells{};  // the page's seals, 0 for none
	std::array<std::uint8_t, kSealCells> counts{};
	std::optional<CapsuleButton> pressed;
	std::optional<std::array<int, 2>> pen;  // the arrow the keys move
	std::optional<CapsuleEntry> says;
	std::uint8_t name = 0;                   // the held seal's
	std::optional<std::uint8_t> asks;        // CANCEL's question: YES 0, NO 1
	std::uint32_t frames = 0;                // for the corners
};
[[nodiscard]] render::Picture capsuleEditorPicture(const CapsuleLook &look, const CapsuleEditor &editor);
[[nodiscard]] std::optional<CapsuleButton> capsuleButtonAt(std::array<int, 2> pixel);
[[nodiscard]] std::optional<std::size_t> sealCellAt(std::array<int, 2> pixel);

// The preview: a member on the stage, `size` 256ths of its picture; none while it is in its ball.
[[nodiscard]] render::Picture capsuleStagePicture(const CapsuleLook &look, const assets::PokemonSprite *member, int size);

// SET's part of the party screen, over its picture: the question with its menu, or what it says at the end.
void drawCapsuleAsk(render::Picture &out, const CapsuleLook &look, std::size_t row);
void drawCapsuleSet(render::Picture &out, const CapsuleLook &look);

}  // namespace pt::apps
