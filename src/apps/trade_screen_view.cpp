#include "apps/trade_screen_view.h"

#include "apps/menu_draw.h"
#include "apps/play.h"

#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>

namespace pt::apps {

namespace {

using formats::g2d::Error;

// Archive members (trade.md, The demo).
constexpr std::size_t kStageScreen = 21, kStageTiles = 22, kStageColors = 23;
constexpr std::size_t kObjectCells = 7, kObjectAnimations = 8, kObjectTiles = 9, kObjectColors = 10;

// The Pokémon's front sprite: its 80 x 80 picture centred on x kSpriteX, with its top kSpriteTop + its blank rows
// below (trade.md, The demo: the same for three species of different heights and rises; the rise is not used). The
// given one shows in phase 0 until the ball takes it, the received one in phase 6 from its cry.
constexpr std::int64_t kSpriteX = 128, kSpriteTop = 41;
// The platform: the objects' cell kPlatformCell centred at kPlatformAt, under the sprite.
constexpr std::size_t kPlatformCell = 7;
constexpr std::int32_t kPlatformX = 128, kPlatformY = 100;
// The burst (trade.md, The glows): the objects' animation kBurstOpens from kBurstOpensAt in phase 0, as the ball
// takes the Pokémon, and kBurstCloses from kBurstClosesAt in phase 6, as the ball opens; both at kBurstAt, one
// animation unit a frame, played once.
constexpr std::size_t kBurstOpens = 0, kBurstCloses = 2;
constexpr std::uint32_t kBurstOpensAt = 367, kBurstClosesAt = 2249;
constexpr std::int32_t kBurstX = 128, kBurstY = 90;
constexpr std::uint8_t kGivenPhase = 0, kPathPhase = 1, kLeavesPhase = 2, kCrossingPhase = 3, kArrivesPhase = 4,
						 kFinalePhase = 5,
						 kReceivedPhase = 6;
// The flash (trade.md, The sky and the crossing): the objects' animation kFlash at kFlashAt, from kFlashLeaves in phase 2
// as the ball is gone and from kFlashArrives in phase 4 before it comes, one animation unit a frame, played once.
constexpr std::size_t kFlash = 3;
constexpr std::uint32_t kFlashLeaves = 1347, kFlashArrives = 1550;
constexpr std::int32_t kFlashX = 128, kFlashY = 96;
// The time of day the demo is given (trade.md, Phase 1's backdrop): not yet read from play; 0 matches the harness.
constexpr std::uint8_t kTimeOfDay = 0;
// The 3D layer, on which the Pokémon is drawn, brightens to white in kRampSteps frames from kGivenWhitens (1704's
// ramp) and the given Pokémon goes on kGivenGone; the received one shows from kReceivedShown, the layer coming back
// from white in kRampSteps frames from kReceivedWhite (trade.md, The glows).
constexpr std::uint32_t kGivenWhitens = 355, kGivenGone = 369, kReceivedWhite = 2271, kReceivedShown = 2273;
constexpr std::uint32_t kRampSteps = 12, kRampStep = (kBlendFull << 12) / kRampSteps;

// The cell `units` into animation `sequence`, played once: its last cell once it has ended, none before it starts or
// if the art has no such animation.
std::optional<std::size_t> cellOnce(const formats::g2d::Animations &a, std::size_t sequence, std::uint32_t frame,
									std::uint32_t start) {
	if (frame < start || sequence >= a.sequences.size() || a.sequences[sequence].frames.empty()) {
		return std::nullopt;
	}
	std::uint32_t units = frame - start;
	for (const formats::g2d::Frame &f : a.sequences[sequence].frames) {
		if (units < f.duration) {
			return f.element.cell;
		}
		units -= f.duration;
	}
	return a.sequences[sequence].frames.back().element.cell;
}

void drawBurst(render::Picture &out, const TradeSprites &objects, const TradeScreen &screen) {
	const bool opens = screen.phase == kGivenPhase;
	const auto cell = cellOnce(objects.animations, opens ? kBurstOpens : kBurstCloses, screen.frame,
							   opens ? kBurstOpensAt : kBurstClosesAt);
	if (cell && *cell < objects.cells.cells.size()) {
		drawCellAt(out, objects.cells, *cell, objects.tiles, objects.colors, kBurstX, kBurstY);
	}
}

// The DS's brightness: each 5-bit channel `level` sixteenths of the way to black or to white, rounded down.
void brighten(std::vector<std::uint8_t> &rgba, TradeBrightness b) {
	if (b.level == 0) {
		return;
	}
	for (std::size_t i = 0; i < rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned five = narrow8(rgba[i + c]);
			const unsigned moved = b.toward == TradeFade::Black ? five - five * b.level / kBlendFull
																: five + (kChannelMask - five) * b.level / kBlendFull;
			rgba[i + c] = widen5(moved);
		}
	}
}

// The 3D layer's brightness ramp `steps` frames in: each step adds kRampStep to a count in 4096ths whose whole part
// is the level, and the last step sets the end.
std::uint8_t rampUp(std::uint32_t steps) {
	return static_cast<std::uint8_t>(steps >= kRampSteps ? kBlendFull : steps * kRampStep >> 12);
}
std::uint8_t rampDown(std::uint32_t steps) {
	return static_cast<std::uint8_t>(steps >= kRampSteps ? 0 : ((kBlendFull << 12) - steps * kRampStep) >> 12);
}

// The Pokémon's front sprite, `white` sixteenths of the way to white.
void drawSprite(render::Picture &out, const assets::PokemonSprite &s, std::uint8_t white) {
	const auto half = static_cast<std::int64_t>(assets::kSpriteSize / 2);
	std::vector<std::uint8_t> rgba = s.picture.rgba;
	brighten(rgba, {TradeFade::White, white});
	pasteOpaque(out, rgba, s.picture.width, s.picture.height, kSpriteX - half, kSpriteTop + std::int64_t{s.height});
}

// A picture turned left to right.
std::vector<std::uint8_t> mirrored(const formats::Image &image) {
	std::vector<std::uint8_t> out(image.rgba.size());
	const std::size_t row = std::size_t{image.width} * render::kRgbaBytes;
	for (std::size_t y = 0; y < image.height; ++y) {
		for (std::size_t x = 0; x < image.width; ++x) {
			std::copy_n(image.rgba.begin() + static_cast<std::ptrdiff_t>(y * row + x * render::kRgbaBytes),
						render::kRgbaBytes,
						out.begin() + static_cast<std::ptrdiff_t>(y * row + (image.width - 1 - x) * render::kRgbaBytes));
		}
	}
	return out;
}

// Engine A's blend (trade_scroll.py: BLDCNT 0x0C44, BLDALPHA 0x0810): BG2 over BG2 and BG3, kBlendOver sixteenths of
// its own colour and kBlendUnder of the one under it, each channel rounded down and at most kChannelMask.
constexpr unsigned kBlendOver = 16, kBlendUnder = 8;

// The opaque pixels of `rgba`, `width` wide, blended over `out` with their top left at (x0, y0).
void blendOver(render::Picture &out, std::span<const std::uint8_t> rgba, std::uint32_t width, std::int64_t x0,
			   std::int64_t y0) {
	const std::size_t pixels = rgba.size() / render::kRgbaBytes;
	for (std::size_t i = 0; i < pixels; ++i) {
		const std::int64_t x = x0 + static_cast<std::int64_t>(i % width), y = y0 + static_cast<std::int64_t>(i / width);
		if (rgba[i * render::kRgbaBytes + render::kAlpha] == 0 || x < 0 || y < 0 || x >= out.extent.width ||
			y >= out.extent.height) {
			continue;
		}
		const std::size_t at = (static_cast<std::size_t>(y) * out.extent.width + static_cast<std::size_t>(x)) *
							   render::kRgbaBytes;
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned mixed = (narrow8(rgba[i * render::kRgbaBytes + c]) * kBlendOver +
									narrow8(out.rgba[at + c]) * kBlendUnder) / kBlendFull;
			out.rgba[at + c] = widen5(std::min<unsigned>(mixed, kChannelMask));
		}
	}
}

// Phase 3's two Pokémon, each where its layer's scroll puts it: the received one turned left to right and blended
// over the backdrop, the sent one over it.
void drawCrossing(render::Picture &out, std::uint32_t frame, const assets::PokemonSprite &given,
				  const assets::PokemonSprite &received) {
	const CrossingTops tops = tradeCrossingTops(frame);
	const std::vector<std::uint8_t> turned = mirrored(received.picture);
	for (const std::int64_t wrap : {std::int64_t{0}, kCrossingWrap}) {
		blendOver(out, turned, received.picture.width, kReceivedX, tops.received - wrap);
	}
	for (const std::int64_t wrap : {std::int64_t{0}, kCrossingWrap}) {
		pasteOpaque(out, given.picture.rgba, given.picture.width, given.picture.height, kSentX, tops.sent - wrap);
	}
}

}  // namespace

render::Picture tradePicture(const TradeArt &art, const TradeScreen &screen, const assets::PokemonSprite &given,
							 const assets::PokemonSprite &received, const render::Picture *message) {
	render::Picture out = blackScreen();
	if (screen.phase == kPathPhase) {
		out = tradePathPicture(art.path, tradePathView(screen.frame), kTimeOfDay);
	} else if (screen.phase == kFinalePhase) {
		out = tradePathPicture(art.path, tradeFinaleView(screen.frame), kTimeOfDay);
	} else if (screen.phase == kCrossingPhase) {
		out = tradeCrossingPicture(art.sky);
		drawCrossing(out, screen.frame, given, received);
	} else if (screen.phase == kLeavesPhase || screen.phase == kArrivesPhase) {
		out = tradeSkyPicture(art.sky, tradeOnTop(screen.frame));
		const auto cell = cellOnce(art.objects.animations, kFlash, screen.frame,
								   screen.phase == kLeavesPhase ? kFlashLeaves : kFlashArrives);
		if (cell && *cell < art.objects.cells.cells.size()) {
			drawCellAt(out, art.objects.cells, *cell, art.objects.tiles, art.objects.colors, kFlashX, kFlashY);
		}
	}
	if (screen.phase != kGivenPhase && screen.phase != kReceivedPhase) {
		brighten(out.rgba, tradeBrightness(screen.frame));
		return out;
	}
	drawLayer(out, art.stage.screen, art.stage.tiles, art.stage.colors.colors);
	drawCellAt(out, art.objects.cells, kPlatformCell, art.objects.tiles, art.objects.colors, kPlatformX, kPlatformY);
	drawBurst(out, art.objects, screen);  // under the 3D layer
	if (screen.phase == kGivenPhase && screen.frame < kGivenGone) {
		drawSprite(out, given, screen.frame > kGivenWhitens ? rampUp(screen.frame - kGivenWhitens) : 0);
	}
	if (screen.phase == kReceivedPhase && screen.frame >= kReceivedShown) {
		drawSprite(out, received, rampDown(screen.frame - kReceivedWhite));
	}
	if (message != nullptr) {
		pasteOpaque(out, *message, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	brighten(out.rgba, tradeBrightness(screen.frame));
	return out;
}

rom::Result<TradeArt> readTradeArt(const fs::Tree &tree) {
	namespace g2d = formats::g2d;
	TradeArt art;
	auto tiles = readTradeMember<g2d::Tiles>(tree, kStageTiles, g2d::readTiles);
	auto screen = tiles ? readTradeMember<g2d::Screen>(tree, kStageScreen, g2d::readScreen) : std::unexpected(tiles.error());
	auto colors = screen ? readTradeMember<g2d::Palettes>(tree, kStageColors, g2d::readPalettes) : std::unexpected(screen.error());
	auto cells = colors ? readTradeMember<g2d::Cells>(tree, kObjectCells, g2d::readCells) : std::unexpected(colors.error());
	auto animations = cells ? readTradeMember<g2d::Animations>(tree, kObjectAnimations, g2d::readAnimations)
							: std::unexpected(cells.error());
	auto objectTiles = animations ? readTradeMember<g2d::Tiles>(tree, kObjectTiles, g2d::readTiles)
								  : std::unexpected(animations.error());
	auto objectColors = objectTiles ? readTradeMember<g2d::Palettes>(tree, kObjectColors, g2d::readPalettes)
									: std::unexpected(objectTiles.error());
	if (!objectColors) {
		return std::unexpected(objectColors.error());
	}
	auto path = readTradePathArt(tree);
	if (!path) {
		return std::unexpected(path.error());
	}
	auto sky = readTradeSkyArt(tree);
	if (!sky) {
		return std::unexpected(sky.error());
	}
	art.path = std::move(*path);
	art.sky = std::move(*sky);
	art.stage = {std::move(*tiles), std::move(*screen), std::move(*colors)};
	art.objects = {std::move(*cells), std::move(*animations), std::move(*objectTiles), std::move(*objectColors)};
	return art;
}

}  // namespace pt::apps
