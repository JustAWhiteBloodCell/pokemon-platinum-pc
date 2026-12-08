#include "apps/trade_screen_sky.h"

#include <algorithm>
#include <span>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/trade_screen_view.h"

namespace pt::apps {

namespace {

// Archive members (trade.md, The demo).
constexpr std::size_t kSkyScreen = 15, kSkyTiles = 16, kSkyColors = 17;
constexpr std::size_t kCrossScreen = 18, kCrossTiles = 19, kCrossColors = 20;
constexpr unsigned kSkyHeight = 512;

// A layer over its colour 0, which the DS shows where every layer is clear, from row `first` down.
render::Picture layerFrom(const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
						  std::span<const std::uint16_t> colors, unsigned first) {
	render::Picture whole{{screen.width, screen.height},
						  std::vector<std::uint8_t>(std::size_t{screen.width} * screen.height * render::kRgbaBytes)};
	const auto backdrop = rgbaOf15(colors.empty() ? 0 : colors[0]);
	for (std::size_t i = 0; i < whole.rgba.size(); i += render::kRgbaBytes) {
		std::ranges::copy(backdrop, whole.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	drawLayer(whole, screen, tiles, colors);
	render::Picture out = blackScreen();
	const std::size_t row = std::size_t{out.extent.width} * render::kRgbaBytes;
	for (unsigned y = 0; y < out.extent.height && first + y < screen.height; ++y) {
		std::copy_n(whole.rgba.begin() + static_cast<std::ptrdiff_t>((first + y) * row), row,
					out.rgba.begin() + static_cast<std::ptrdiff_t>(y * row));
	}
	return out;
}

}  // namespace

render::Picture tradeSkyPicture(const TradeSkyArt &art, bool onTop) {
	return layerFrom(art.sky, art.skyTiles, art.skyColors.colors, onTop ? 0 : kSkyBottomRow);
}

render::Picture tradeCrossingPicture(const TradeSkyArt &art) {
	return layerFrom(art.crossing, art.crossTiles, art.crossColors.colors, 0);
}

CrossingTops tradeCrossingTops(std::uint32_t frame) {
	// The scroll's runs (trade.md, The crossing's Pokémon): run n is shown at kCrossingStart + n; each moves a Y scroll in
	// 4096ths by a step, and run kCrossingRuns + 1 sets both to kCrossingEnd.
	constexpr std::uint32_t kCrossingStart = 1430, kCrossingRuns = 60;
	constexpr std::int64_t kOne = 4096, kSentFrom = -384 * kOne, kSentStep = 0x5999, kReceivedFrom = 80 * kOne,
						   kReceivedStep = -0x2222, kCrossingEnd = -48;
	const std::int64_t runs = frame <= kCrossingStart ? 0 : frame - kCrossingStart;
	const auto top = [](std::int64_t scroll) { return ((-scroll) % kCrossingWrap + kCrossingWrap) % kCrossingWrap; };
	if (runs > kCrossingRuns) {
		return {top(kCrossingEnd), top(kCrossingEnd)};
	}
	// The whole part of a scroll, rounded down as the register takes it.
	const auto whole = [](std::int64_t fixed) { return fixed >= 0 ? fixed / kOne : -((-fixed + kOne - 1) / kOne); };
	return {top(whole(kSentFrom + runs * kSentStep)), top(whole(kReceivedFrom + runs * kReceivedStep))};
}

rom::Result<TradeSkyArt> readTradeSkyArt(const fs::Tree &tree) {
	namespace g2d = formats::g2d;
	auto skyTiles = readTradeMember<g2d::Tiles>(tree, kSkyTiles, g2d::readTiles);
	auto sky = skyTiles ? readTradeMember<g2d::Screen>(tree, kSkyScreen, g2d::readScreen)
						: std::unexpected(skyTiles.error());
	auto skyColors = sky ? readTradeMember<g2d::Palettes>(tree, kSkyColors, g2d::readPalettes)
						 : std::unexpected(sky.error());
	auto crossTiles = skyColors ? readTradeMember<g2d::Tiles>(tree, kCrossTiles, g2d::readTiles)
								: std::unexpected(skyColors.error());
	auto crossing = crossTiles ? readTradeMember<g2d::Screen>(tree, kCrossScreen, g2d::readScreen)
							   : std::unexpected(crossTiles.error());
	auto crossColors = crossing ? readTradeMember<g2d::Palettes>(tree, kCrossColors, g2d::readPalettes)
								: std::unexpected(crossing.error());
	if (!crossColors) {
		return std::unexpected(crossColors.error());
	}
	if (sky->width != render::kDsScreen.width || sky->height != kSkyHeight) {
		return std::unexpected(formats::g2d::Error{std::string(kTradeArchive) + ": the sky is not 256 x 512"});
	}
	return TradeSkyArt{std::move(*skyTiles),   std::move(*sky),      std::move(*skyColors),
					   std::move(*crossTiles), std::move(*crossing), std::move(*crossColors)};
}

}  // namespace pt::apps
