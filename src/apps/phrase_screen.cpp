#include "apps/phrase_screen.h"

#include <string>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// graphic/pmsi.narc's members (field-menus.md, The phrase screen).
constexpr const char *kArchive = "graphic/pmsi.narc";
constexpr std::size_t kFrameScreen = 0, kFrameTiles = 1, kListScreen = 2, kListTiles = 3, kBackdropScreen = 4,
					  kBackdropTiles = 5, kColors = 6, kModeScreen = 11, kModeTiles = 20, kModeColors = 21;
constexpr std::uint32_t kWidth = 256, kHeight = 192;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

render::Picture filled(std::uint16_t color) {
	render::Picture out{{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * render::kRgbaBytes)};
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			putPixel15(out, x, y, color);
		}
	}
	return out;
}

}  // namespace

Result<PhraseArt> readPhraseArt(const fs::Tree &tree) {
	PhraseArt art;
	const std::array<std::pair<formats::g2d::Screen *, std::size_t>, 4> screens{
		{{&art.frame, kFrameScreen}, {&art.list, kListScreen}, {&art.backdrop, kBackdropScreen}, {&art.modes, kModeScreen}}};
	for (const auto &[into, n] : screens) {
		auto read = member<formats::g2d::Screen>(tree, n, formats::g2d::readScreen);
		if (!read) {
			return std::unexpected(read.error());
		}
		*into = std::move(*read);
	}
	const std::array<std::pair<formats::g2d::Tiles *, std::size_t>, 4> tiles{
		{{&art.frameTiles, kFrameTiles}, {&art.listTiles, kListTiles}, {&art.backdropTiles, kBackdropTiles},
		 {&art.modeTiles, kModeTiles}}};
	for (const auto &[into, n] : tiles) {
		auto read = member<formats::g2d::Tiles>(tree, n, formats::g2d::readTiles);
		if (!read) {
			return std::unexpected(read.error());
		}
		*into = std::move(*read);
	}
	auto colors = member<formats::g2d::Palettes>(tree, kColors, formats::g2d::readPalettes);
	auto modeColors = colors ? member<formats::g2d::Palettes>(tree, kModeColors, formats::g2d::readPalettes)
							 : std::unexpected(colors.error());
	if (!modeColors) {
		return std::unexpected(modeColors.error());
	}
	if (colors->colors.empty() || modeColors->colors.empty()) {
		return std::unexpected(Error{std::string(kArchive) + ": a palette with no colours"});
	}
	art.colors = std::move(colors->colors);
	art.modeColors = std::move(modeColors->colors);
	return art;
}

render::Picture phraseTop(const PhraseArt &art) {
	render::Picture out = filled(art.colors[0]);  // the backdrop colour
	drawLayer(out, art.backdrop, art.backdropTiles, art.colors);
	drawLayer(out, art.list, art.listTiles, art.colors);
	drawLayer(out, art.frame, art.frameTiles, art.colors);
	return out;
}

render::Picture phraseBottom(const PhraseArt &art) {
	render::Picture out = filled(art.modeColors[0]);
	drawLayer(out, art.modes, art.modeTiles, art.modeColors);
	return out;
}

}  // namespace pt::apps
