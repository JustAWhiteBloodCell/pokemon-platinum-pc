#pragma once

#include <cstdint>

#include "cache/store.h"
#include "formats/g2d.h"
#include "formats/model_texture.h"

// 2D files drawn as RGBA images (docs/re/graphics-2d.md): tiles alone, screens and cells. Colour index 0 is transparent.
namespace pt::convert {

inline constexpr cache::Converter kG2dConverter{"g2d-rgba", 1};

// Images larger than this are refused: no 2D file of the ROM makes one (its largest screen is 1,024 square).
inline constexpr std::uint32_t kLargestG2d = 2048;

// Tiles with their sizes as one image; tiles without sizes as a sheet 16 tiles wide. 4-bit tiles take row `palette`
// of the colours, 8-bit ones the first 256 colours.
[[nodiscard]] rom::Result<formats::Image> tilesImage(const formats::g2d::Tiles &tiles, const formats::g2d::Palettes &palettes,
													 unsigned palette);

// A screen: each entry picks a tile, its flips and, for 4-bit tiles, its palette row.
[[nodiscard]] rom::Result<formats::Image> screenImage(const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
													  const formats::g2d::Palettes &palettes);

// A cell drawn around its centre: the image is 2 x `half` pixels square, the cell's (0, 0) at its middle, offset by
// (dx, dy). OAM entries with rotation are drawn without it.
struct CellView {
	std::int32_t dx = 0, dy = 0;
	std::uint32_t half = 128;
};
[[nodiscard]] rom::Result<formats::Image> cellImage(const formats::g2d::Cells &cells, std::size_t cell,
													const formats::g2d::Tiles &tiles,
													const formats::g2d::Palettes &palettes, CellView view = {});

}  // namespace pt::convert
