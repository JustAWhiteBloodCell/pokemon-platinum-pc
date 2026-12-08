#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"
#include "script/state.h"
#include "sim/field.h"

// The town map that Fly opens (town-map.md): its tables, the cursor over the overworld's blocks, the towns it can
// pick, and its picture.
namespace pt::apps {

// A block of the map's table (data/tmap_block.dat): a place the cursor names. `mask` 0 always counts; otherwise only
// when it shares a bit with the map's unlock bits.
struct TownMapBlock {
	std::uint8_t x = 0, z = 0;
	std::uint16_t kind = 0, mask = 0;
};
// A town icon (overlay 80's table): the zone it stands for, its Fly flag (sim::firstTownFlag + flag), its cell (`shape`), town (0)
// or city (1), how the cursor picks it (`kind`: 0 any block of the zone, 1-3 one block), and its screen place before
// the map's offsets.
struct TownMapIcon {
	std::uint16_t zone = 0, flag = 0;
	std::uint8_t shape = 0, look = 0;
	std::uint16_t kind = 0;
	std::int32_t x = 0, y = 0;
};
inline constexpr std::size_t kTownMapIcons = 20;
// A block whose grid zone is 0 and the zone the map names there.
struct TownMapExtra {
	std::uint8_t x = 0, z = 0;
	std::uint16_t zone = 0;
};
struct TownMapData {
	std::vector<TownMapBlock> blocks;
	std::array<TownMapIcon, kTownMapIcons> icons{};
	std::vector<TownMapExtra> extras;
	std::uint8_t width = 0, height = 0;  // the overworld grid's, in blocks
	std::vector<std::uint16_t> zones;    // its zone plane, row by row
};
[[nodiscard]] rom::Result<TownMapData> readTownMapData(const fs::Tree &tree);

// The cursor's range in blocks, and the frames a step takes while a direction is held.
inline constexpr std::uint8_t kMapLeft = 1, kMapRight = 28, kMapTop = 6, kMapBottom = 28;
inline constexpr std::uint8_t kMapStepFrames = 6;
// The selected open icon's flash: its colour row changes every kMapFlashFrames, from kMapFlashAfter frames after the
// cursor's step.
inline constexpr std::uint16_t kMapFlashFrames = 32, kMapFlashAfter = 10;

// The way in and out (town-map.md, Fades), in frames from the A that picks Fly (`age`) and from the map's A or B
// (`closing`), each 1 on that frame: the party screen fades to black, the map opens in a widening circle, and A and B
// take effect from kMapInput; after A or B the circle narrows to black, then the party screen fades back in (B) or the
// field does (A).
inline constexpr std::uint16_t kMapShown = 45, kMapInput = 72, kMapNarrows = 23, kMapPartyBack = 55, kMapFieldBack = 104;
inline constexpr std::uint16_t kMapCoverSteps = 6;
// The cursor's two cells change every kMapCursorFrames, cell 1 first from kMapCursorFrom.
inline constexpr std::uint16_t kMapCursorFrames = 34, kMapCursorFrom = 12;
enum class TownMapEnd : std::uint8_t { None, Chosen, Closed };
struct TownMap {
	std::uint8_t x = 0, z = 0;              // the cursor's block
	std::uint8_t playerX = 0, playerZ = 0;  // the player's block, where its icon stands
	std::uint8_t wait = 0;                  // frames until the cursor can step again
	std::array<bool, kTownMapIcons> open{};
	std::uint16_t unlock = 0;
	std::optional<std::uint8_t> selected;  // the open icon under the cursor
	std::uint16_t frames = 0;              // since it was selected
	bool female = false;
	std::uint16_t age = 0;
	TownMapEnd ending = TownMapEnd::None;  // A's or B's, while the map closes
	std::uint16_t closing = 0;
};
// The map as Fly opens it: the cursor on the player's block (3, 27 for an origin of 0, 0), each icon open while its
// flag is set.
[[nodiscard]] rom::Result<TownMap> openTownMap(const TownMapData &data, const sim::FieldState &field,
											   const script::ScriptState &scripts);

// The zone the map names at a block: the grid's, or the extra table's where the grid has 0.
[[nodiscard]] std::uint16_t townMapZone(const TownMapData &data, std::uint8_t x, std::uint8_t z);
// The table's block under the cursor, if it counts with the map's unlock bits.
[[nodiscard]] const TownMapBlock *townMapBlock(const TownMapData &data, const TownMap &map);

// Whether the selected icon shows its flash colours now.
[[nodiscard]] bool townMapFlash(const TownMap &map);

// One frame: from kMapInput, A on a named block with an open icon chooses it, B closes, and a held direction steps the
// cursor a block. Each returns its end on its own frame; the map then counts `closing` until townMapDone.
TownMapEnd stepTownMap(TownMap &map, const TownMapData &data, const input::Actions &held,
					   const input::Actions &pressed);

// Whether the way out is over: the party screen or the field shows with no cover.
[[nodiscard]] bool townMapDone(const TownMap &map);
// What shows on a frame of the way in or out: the map, in a circle of `radius` about the screen's centre if set, or
// else what is under it, `dark` sixteenths toward black.
struct TownMapCover {
	bool map = false;
	std::optional<std::uint16_t> radius;
	std::uint8_t dark = 0;
	bool operator==(const TownMapCover &) const = default;
};
[[nodiscard]] TownMapCover townMapCover(const TownMap &map);
// Black outside the circle of `radius` about the screen's centre, clear inside: a row's half-width is the whole part of
// the root of radius squared less its distance from row 96 squared.
[[nodiscard]] render::Picture townMapIris(std::uint16_t radius);
// The cursor's cell now.
[[nodiscard]] std::size_t townMapCursorCell(const TownMap &map);
// Where Fly lands for the chosen icon: of the open towns' outside tiles (sim::FieldWorld::flyTowns), the one in its
// zone, and where the zone has more than one, the one in the cursor's block. None if none fits.
[[nodiscard]] std::optional<sim::Location> townMapLanding(const TownMap &map, const TownMapData &data,
														  std::span<const sim::Location> open);

// The map's pictures: the background and roads screens, their tiles and colours, and the cursor's, player's and icons'
// cells.
struct TownMapArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen background, roads;
	formats::g2d::Palettes colors, spriteColors;
	formats::g2d::Tiles cursorTiles, playerTiles, iconTiles;
	formats::g2d::Cells cursor, player, icons;
};
[[nodiscard]] rom::Result<TownMapArt> readTownMapArt(const fs::Tree &tree);

// The top screen: the map, the icons, the player and the cursor, and the bar's question and the block's name.
[[nodiscard]] render::Picture townMapPicture(const TownMapArt &art, const TownMap &map, const TownMapData &data,
											 const formats::Font &font, std::span<const std::uint16_t> question,
											 std::span<const std::uint16_t> name);

}  // namespace pt::apps
