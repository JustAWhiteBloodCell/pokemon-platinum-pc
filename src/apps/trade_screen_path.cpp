#include "apps/trade_screen_path.h"

#include "apps/menu_draw.h"
#include "apps/trade_screen_view.h"
#include "sim/rng.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::apps {

namespace {

using formats::g2d::Error;

// Archive members (trade.md, Phase 1's backdrop).
constexpr std::size_t kMapScreen = 0, kFinaleScreen = 1, kMapTiles = 2, kPathColors = 3, kLightScreen = 4, kLightTiles = 5;
constexpr std::size_t kStreakCells = 11, kStreakTiles = 13, kStreakColors = 14;

// The map's zoom (trade.md, Phase 1's backdrop): one step a frame, the first shown on kZoomFirst (each picture shows
// the steps run the frame before). Each step the zoom gains (zoom x rate) / 4096 / 32 and the rate gains
// kZoomRateStep, until it reaches 1:1.
constexpr std::uint32_t kZoomFirst = 544, kZoomFrom = 0x480, kZoomTo = 0x1000, kZoomRateStep = 0x128;
constexpr std::uint32_t kZoomDivisor = 32;
// The zoom's centre on the screen.
// The zoom's centre on the screen (phase 1's y is TradePathView's default).
constexpr std::int32_t kCentreX = 128;

// The waves (trade.md, Phase 1's backdrop): one starts every kWaveEvery frames from kWaveFirst, the last at
// kWaveLast. A wave lights colour m of the light kWaveLead + kWaveStep x m frames after it starts, for kWaveStep frames, m 0-14.
constexpr std::uint32_t kWaveFirst = 544, kWaveEvery = 60, kWaveLast = 724, kWaveLead = 6, kWaveStep = 4;
constexpr std::uint32_t kWaveLength = 15;

// After the swap engine A shows the map from row kTopRow; the scroll (one step a frame, the first shown on kScrollFirst,
// kScrollSteps steps) adds kScrollAccel to its speed each step, in 4096ths of a pixel, and moves the map up by the speed.
constexpr std::int32_t kTopRow = -256;
constexpr std::uint32_t kScrollFirst = 790, kScrollSteps = 121, kScrollAccel = 0x120;

// The streaks (trade.md, The streaks): kStreakPairs pairs placed by twister draws after seeding it with kStreakSeed,
// x = r % kStreakXRange + kStreakLeft and y = r % kStreakWrap - kStreakAbove. Their task steps every kStepFrames
// frames, the first shown on kStreakFirst: every kArmSteps steps one more pair is armed, in order; each step every
// pair falls kStreakFall px, and from kStreakBottom it goes back up kStreakWrap px, shown from then on if armed.
constexpr std::uint32_t kStreakSeed = 0x035947D1, kStreakFirst = 849, kStepFrames = 2, kArmSteps = 13;
constexpr std::uint32_t kStreakPairs = 20, kStreakXRange = 232, kStreakWrap = 452;
constexpr std::int32_t kStreakLeft = 12, kStreakAbove = 28, kStreakFall = 33, kStreakBottom = 424, kStreakGap = 56;
constexpr std::size_t kStreakUpper = 0, kStreakLower = 1;

constexpr unsigned kMapSize = 1024, kLightSize = 256, kTile = 8;
constexpr unsigned kFixedBits = 12, kAffineBits = 8;  // 4096ths, and the hardware's 256ths
// The light's colours, extended palette 0 of slot 3: lit ones white, the rest black.
constexpr std::uint16_t kLit = 0x7FFF, kUnlit = 0;
// The blend (trade.md, Phase 1's backdrop): the map over the light, the light's colour added at kLightShare sixteenths.
constexpr unsigned kLightShare = 8, kBlendFullShare = 16;
constexpr std::size_t kFixedColors = 16, kTimeColors = 32;

std::uint32_t zoomAt(std::uint32_t frame) {
	std::uint32_t zoom = kZoomFrom, rate = 1;
	for (std::uint32_t k = kZoomFirst; k <= frame && zoom < kZoomTo; ++k) {
		zoom += ((zoom * rate) >> kFixedBits) / kZoomDivisor;
		rate += kZoomRateStep;
	}
	return std::min(zoom, kZoomTo);
}

// Phase 5's waves (trade.md, Phase 5's backdrop): one starts every kWaveEvery frames from kFinaleWaveFirst, the last
// at kFinaleWaveLast; kWaveLead frames after it starts it lights colour kFinaleOuter of the light, then each
// kWaveStep frames the next one in, kFinaleRings in all. The light's first row on the screen is kFinaleLightY.
constexpr std::uint32_t kFinaleWaveFirst = 1863, kFinaleWaveLast = 1983, kFinaleOuter = 15, kFinaleRings = 15;
constexpr std::int32_t kFinaleLightY = 67;

std::array<bool, kWaveColors> finaleLitAt(std::uint32_t frame) {
	std::array<bool, kWaveColors> lit{};
	for (std::uint32_t start = kFinaleWaveFirst; start <= kFinaleWaveLast && start + kWaveLead <= frame;
		 start += kWaveEvery) {
		const std::uint32_t k = (frame - start - kWaveLead) / kWaveStep;
		if (k < kFinaleRings) {
			lit[kFinaleOuter - k] = true;
		}
	}
	return lit;
}

// Phase 5's zoom (trade.md, Phase 5's backdrop): one step a frame, the first (with rate 1, no change) on kShrinkFirst;
// each step the zoom loses (zoom x rate) / 4096 / 32 and the rate gains kZoomRateStep, until it is kShrinkTo. Its
// centre on the screen is (kCentreX, kShrinkCentreY).
constexpr std::uint32_t kShrinkFirst = 2056, kShrinkTo = 0x400;
constexpr std::int32_t kShrinkCentreY = 56;
std::uint32_t shrinkAt(std::uint32_t frame) {
	std::uint32_t zoom = kZoomTo, rate = 1;
	for (std::uint32_t k = kShrinkFirst; k <= frame && zoom > kShrinkTo; ++k) {
		zoom -= ((zoom * rate) >> kFixedBits) / kZoomDivisor;
		rate += kZoomRateStep;
	}
	return std::max(zoom, kShrinkTo);
}

std::int32_t mapRowAt(std::uint32_t frame) {
	if (frame < kPathSwap) {
		return 0;
	}
	const std::uint32_t steps = frame < kScrollFirst ? 0 : std::min(kScrollSteps, frame - kScrollFirst + 1);
	const std::int32_t moved = static_cast<std::int32_t>(kScrollAccel * steps * (steps + 1) / 2);
	return ((kTopRow << kFixedBits) - moved) >> kFixedBits;
}

std::array<bool, kWaveColors> litAt(std::uint32_t frame) {
	std::array<bool, kWaveColors> lit{};
	for (std::uint32_t start = kWaveFirst; start <= kWaveLast && start + kWaveLead <= frame; start += kWaveEvery) {
		const std::uint32_t m = (frame - start - kWaveLead) / kWaveStep;
		if (m < kWaveLength) {
			lit[m] = true;
		}
	}
	return lit;
}

// The map's colours: 0-15 fixed, 16-47 by the time of day, the rest as the member has them.
std::vector<std::uint16_t> mapColors(const formats::g2d::Palettes &p, std::uint8_t timeOfDay) {
	std::vector<std::uint16_t> c = p.colors;
	const std::size_t from = kFixedColors + kTimeColors * std::min<std::uint8_t>(timeOfDay, 3);
	for (std::size_t i = 0; i < kTimeColors && from + i < p.colors.size() && kFixedColors + i < c.size(); ++i) {
		c[kFixedColors + i] = p.colors[from + i];
	}
	return c;
}

std::uint8_t tilePixel(const formats::g2d::Screen &s, const formats::g2d::Tiles &t, unsigned x, unsigned y,
					   std::uint8_t &palette) {
	if (s.entries.empty()) {
		return 0;
	}
	const formats::g2d::ScreenEntry &e = s.at(x / kTile, y / kTile);
	palette = e.palette;
	const unsigned px = x % kTile, py = y % kTile;
	return t.pixel(e.tile, e.flipX ? kTile - 1 - px : px, e.flipY ? kTile - 1 - py : py);
}

std::uint16_t blend(std::uint16_t top, std::uint16_t under) {
	std::uint16_t out = 0;
	for (unsigned shift = 0; shift < 3 * kChannelBits; shift += kChannelBits) {
		const unsigned a = (top >> shift) & kChannelMask, b = (under >> shift) & kChannelMask;
		out |= static_cast<std::uint16_t>(std::min<unsigned>(kChannelMask, (a * kBlendFullShare + b * kLightShare) /
																			   kBlendFullShare) << shift);
	}
	return out;
}

std::vector<TradeStreak> streaksAt(std::uint32_t frame) {
	struct Pair {
		TradeStreak at;
		bool armed = false, shown = false;
	};
	std::vector<Pair> pairs(kStreakPairs);
	sim::Twister twister(kStreakSeed);
	for (Pair &p : pairs) {
		p.at.x = static_cast<std::int32_t>(twister.next() % kStreakXRange) + kStreakLeft;
		p.at.y = static_cast<std::int32_t>(twister.next() % kStreakWrap) - kStreakAbove;
	}
	const std::uint32_t last = std::min(frame, kPathEnd - 1);
	const std::uint32_t steps = last < kStreakFirst ? 0 : (last - kStreakFirst) / kStepFrames + 1;
	std::size_t armed = 0;
	for (std::uint32_t n = 1; n <= steps; ++n) {
		if (n % kArmSteps == 0 && armed < pairs.size()) {
			pairs[armed++].armed = true;
		}
		for (Pair &p : pairs) {
			p.at.y += kStreakFall;
			if (p.at.y >= kStreakBottom) {
				p.at.y -= static_cast<std::int32_t>(kStreakWrap);
				p.shown = p.shown || p.armed;
			}
		}
	}
	std::vector<TradeStreak> out;
	for (const Pair &p : pairs) {
		if (p.shown) {
			out.push_back(p.at);
		}
	}
	return out;
}

}  // namespace

TradePathView tradePathView(std::uint32_t frame) {
	TradePathView v;
	v.zoom = zoomAt(frame);
	v.mapY = mapRowAt(frame);
	if (frame < kPathSwap) {
		v.lit = litAt(frame);
	}
	v.streaks = streaksAt(frame);
	return v;
}

TradePathView tradeFinaleView(std::uint32_t frame) {
	// The rise (trade.md, Phase 5's backdrop): run n of the scroll shows on kRiseFirst + n, for kRiseRuns runs; the map's
	// first row is kRiseFrom + n x kRiseStep in 4096ths, rounded down, and run kRiseRuns + 1 sets it to 0.
	constexpr std::uint32_t kRiseFirst = 1819, kRiseRuns = 40;
	constexpr std::int64_t kRiseFrom = std::int64_t{-384} << kFixedBits, kRiseStep = 0x9999;
	TradePathView v;
	v.finale = true;
	v.zoom = shrinkAt(frame);
	v.centreY = kShrinkCentreY;
	const std::int64_t runs = frame <= kRiseFirst ? 0 : frame - kRiseFirst;
	const std::int64_t row = runs > kRiseRuns ? 0 : kRiseFrom + runs * kRiseStep;
	v.mapY = static_cast<std::int32_t>(row >= 0 ? row >> kFixedBits : -((-row + (1 << kFixedBits) - 1) >> kFixedBits));
	v.lit = finaleLitAt(frame);
	v.lightY = kFinaleLightY;
	return v;
}

render::Picture tradePathPicture(const TradePathArt &art, const TradePathView &view, std::uint8_t timeOfDay) {
	render::Picture out = blackScreen();
	const std::vector<std::uint16_t> colors = mapColors(art.colors, timeOfDay);
	// The affine map: screen (x, y) reads the map at the centre plus (x, y) from the centre times the zoom, in the
	// hardware's 256ths. The origin is worked out from the zoom before it is cut to 256ths (the four frames of
	// trade_check.py match only that way).
	constexpr unsigned kCut = kFixedBits - kAffineBits;
	const std::int64_t step = view.zoom >> kCut;
	const std::int64_t centreY = view.centreY;
	const std::int64_t originX = (std::int64_t{kCentreX} << kAffineBits) - ((std::int64_t{view.zoom} * kCentreX) >> kCut);
	const std::int64_t originY =
		((centreY + view.mapY) << kAffineBits) - ((std::int64_t{view.zoom} * centreY) >> kCut);
	for (unsigned y = 0; y < out.extent.height; ++y) {
		for (unsigned x = 0; x < out.extent.width; ++x) {
			const auto mx = static_cast<unsigned>(((originX + step * x) >> kAffineBits) & (kMapSize - 1));
			const auto my = static_cast<unsigned>(((originY + step * y) >> kAffineBits) & (kMapSize - 1));
			std::uint8_t palette = 0, lightPalette = 0;
			const std::uint8_t m = tilePixel(view.finale ? art.finale : art.map, art.mapTiles, mx, my, palette);
			const std::uint8_t l = view.lit ? tilePixel(art.light, art.lightTiles, x % kLightSize,
																	   static_cast<unsigned>(static_cast<std::int32_t>(y) + view.lightY) % kLightSize, lightPalette) : 0;
			const std::uint16_t light =
				view.lit && lightPalette == 0 && l < kWaveColors && (*view.lit)[l] ? kLit : kUnlit;
			std::uint16_t c = colors.empty() ? 0 : colors[0];
			if (m != 0 && m < colors.size()) {
				c = l != 0 ? blend(colors[m], light) : colors[m];
			} else if (l != 0) {
				c = light;
			}
			putPixel15(out, x, y, c);
		}
	}
	for (const TradeStreak &s : view.streaks) {
		drawCellAt(out, art.streakCells, kStreakUpper, art.streakTiles, art.streakColors, s.x, s.y);
		drawCellAt(out, art.streakCells, kStreakLower, art.streakTiles, art.streakColors, s.x, s.y + kStreakGap);
	}
	return out;
}

rom::Result<TradePathArt> readTradePathArt(const fs::Tree &tree) {
	namespace g2d = formats::g2d;
	auto mapTiles = readTradeMember<g2d::Tiles>(tree, kMapTiles, g2d::readTiles);
	auto map = mapTiles ? readTradeMember<g2d::Screen>(tree, kMapScreen, g2d::readScreen) : std::unexpected(mapTiles.error());
	auto finale = map ? readTradeMember<g2d::Screen>(tree, kFinaleScreen, g2d::readScreen) : std::unexpected(map.error());
	auto lightTiles = finale ? readTradeMember<g2d::Tiles>(tree, kLightTiles, g2d::readTiles) : std::unexpected(finale.error());
	auto light = lightTiles ? readTradeMember<g2d::Screen>(tree, kLightScreen, g2d::readScreen)
							: std::unexpected(lightTiles.error());
	auto colors = light ? readTradeMember<g2d::Palettes>(tree, kPathColors, g2d::readPalettes) : std::unexpected(light.error());
	auto cells = colors ? readTradeMember<g2d::Cells>(tree, kStreakCells, g2d::readCells) : std::unexpected(colors.error());
	auto streakTiles = cells ? readTradeMember<g2d::Tiles>(tree, kStreakTiles, g2d::readTiles) : std::unexpected(cells.error());
	auto streakColors = streakTiles ? readTradeMember<g2d::Palettes>(tree, kStreakColors, g2d::readPalettes)
									: std::unexpected(streakTiles.error());
	if (!streakColors) {
		return std::unexpected(streakColors.error());
	}
	if (map->width != kMapSize || map->height != kMapSize || finale->width != kMapSize || finale->height != kMapSize ||
		light->width != kLightSize || light->height != kLightSize) {
		return std::unexpected(Error{std::string(kTradeArchive) + ": phase 1's screens are not 1024 and 256 square"});
	}
	return TradePathArt{std::move(*mapTiles), std::move(*map),   std::move(*finale), std::move(*lightTiles),  std::move(*light),
						std::move(*colors),   std::move(*cells), std::move(*streakTiles), std::move(*streakColors)};
}

}  // namespace pt::apps
