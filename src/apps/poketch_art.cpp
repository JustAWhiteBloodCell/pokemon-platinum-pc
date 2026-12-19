// The Pokétch's pictures from graphic/poketch.narc (docs/re/poketch-art.md).

#include "apps/poketch_art.h"

#include <string>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// The members (docs/re/poketch-art.md, `confirmed` by tools/re/check_poketch.py).
constexpr std::size_t kColors = 0, kMapScreen = 115, kMapTiles = 117, kMarkCells = 118, kMarkTiles = 120;
constexpr std::uint8_t kFourBits = 4;
constexpr unsigned kTile = 8;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kPoketchArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(
			Error{std::string(kPoketchArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Error bad(std::size_t n, std::string_view what) {
	return Error{std::string(kPoketchArchive) + " member " + std::to_string(n) + ": " + std::string(what)};
}

}  // namespace

Result<PoketchArt> readPoketchArt(const fs::Tree &tree) {
	PoketchArt art;
	auto colors = member<formats::g2d::Palettes>(tree, kColors, formats::g2d::readPalettes);
	if (!colors) {
		return std::unexpected(colors.error());
	}
	if (colors->bits != kFourBits || colors->colors.size() < kColorSets * kSetColors) {
		return std::unexpected(bad(kColors, "not eight 4-bit colour sets"));
	}
	for (std::size_t s = 0; s < kColorSets; ++s) {
		for (std::size_t k = 0; k < kSetColors; ++k) {
			art.colorSets[s][k] = colors->colors[s * kSetColors + k];
		}
	}
	auto mapTiles = member<formats::g2d::Tiles>(tree, kMapTiles, formats::g2d::readTiles);
	auto mapScreen = member<formats::g2d::Screen>(tree, kMapScreen, formats::g2d::readScreen);
	auto markTiles = member<formats::g2d::Tiles>(tree, kMarkTiles, formats::g2d::readTiles);
	auto markCells = member<formats::g2d::Cells>(tree, kMarkCells, formats::g2d::readCells);
	if (!mapTiles || !mapScreen || !markTiles || !markCells) {
		return std::unexpected(!mapTiles    ? mapTiles.error()
							   : !mapScreen ? mapScreen.error()
							   : !markTiles ? markTiles.error()
											: markCells.error());
	}
	if (mapTiles->bits != kFourBits || markTiles->bits != kFourBits) {
		return std::unexpected(bad(mapTiles->bits != kFourBits ? kMapTiles : kMarkTiles, "not 4-bit tiles"));
	}
	const std::size_t entries = std::size_t{kMapWidth / kTile} * (kMapHeight / kTile);
	if (mapScreen->width != kMapWidth || mapScreen->height != kMapHeight || mapScreen->entries.size() != entries) {
		return std::unexpected(bad(kMapScreen, "not a 256 x 192 screen"));
	}
	for (const formats::g2d::ScreenEntry &e : mapScreen->entries) {
		if (e.tile >= mapTiles->count()) {
			return std::unexpected(bad(kMapScreen, "a tile past member 117's"));
		}
	}
	art.mapTiles = std::move(*mapTiles);
	art.mapScreen = std::move(*mapScreen);
	art.markTiles = std::move(*markTiles);
	art.markCells = std::move(*markCells);
	return art;
}

std::uint8_t mapIndex(const PoketchArt &art, unsigned x, unsigned y) {
	if (x >= kMapWidth || y >= kMapHeight || art.mapScreen.entries.empty()) {
		return 0;
	}
	const formats::g2d::ScreenEntry &e = art.mapScreen.at(x / kTile, y / kTile);
	const unsigned px = e.flipX ? kTile - 1 - x % kTile : x % kTile;
	const unsigned py = e.flipY ? kTile - 1 - y % kTile : y % kTile;
	return art.mapTiles.pixel(e.tile, px, py);
}

}  // namespace pt::apps
