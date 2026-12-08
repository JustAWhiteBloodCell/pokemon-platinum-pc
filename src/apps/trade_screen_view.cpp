#include "apps/trade_screen_view.h"

#include "apps/menu_draw.h"
#include "apps/play.h"

#include <string>
#include <utility>

namespace pt::apps {

namespace {

using formats::g2d::Error;

// Archive members (trade.md, The demo).
constexpr std::size_t kStageScreen = 21, kStageTiles = 22, kStageColors = 23;
constexpr std::size_t kObjectCells = 7, kObjectAnimations = 8, kObjectTiles = 9, kObjectColors = 10;

template <typename T, typename Reader>
rom::Result<T> readMember(const fs::Tree &tree, std::size_t n, Reader reader) {
	auto bytes = tree.member(kTradeArchive, n);
	if (!bytes) {
		return std::unexpected(Error{std::string(kTradeArchive) + ": " + bytes.error().message});
	}
	auto got = reader(*bytes);
	if (!got) {
		return std::unexpected(Error{std::string(kTradeArchive) + " member " + std::to_string(n) + ": " +
									 got.error().message});
	}
	return std::move(*got);
}

// The Pokémon's front sprite: its 80 x 80 picture centred on x kSpriteX, with its top kSpriteTop + its blank rows
// below (trade.md, The demo: the same for three species of different heights and rises; the rise is not used). The
// given one shows in phase 0 until the ball takes it, the received one in phase 6 from its cry.
constexpr std::int64_t kSpriteX = 128, kSpriteTop = 41;
// The platform: the objects' cell kPlatformCell centred at kPlatformAt, under the sprite.
constexpr std::size_t kPlatformCell = 7;
constexpr std::int32_t kPlatformX = 128, kPlatformY = 100;
constexpr std::uint8_t kGivenPhase = 0, kReceivedPhase = 6;
constexpr std::uint32_t kGivenGone = 353, kReceivedShown = 2281;

void drawSprite(render::Picture &out, const assets::PokemonSprite &s) {
	const auto half = static_cast<std::int64_t>(assets::kSpriteSize / 2);
	pasteOpaque(out, s.picture.rgba, s.picture.width, s.picture.height, kSpriteX - half, kSpriteTop + std::int64_t{s.height});
}

// The DS's master brightness: each 5-bit channel `level` sixteenths of the way to black or to white, rounded down.
void brighten(render::Picture &out, TradeBrightness b) {
	if (b.level == 0) {
		return;
	}
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned five = narrow8(out.rgba[i + c]);
			const unsigned moved = b.toward == TradeFade::Black ? five - five * b.level / kBlendFull
																: five + (kChannelMask - five) * b.level / kBlendFull;
			out.rgba[i + c] = widen5(moved);
		}
	}
}

}  // namespace

render::Picture tradePicture(const TradeArt &art, const TradeScreen &screen, const assets::PokemonSprite &given,
							 const assets::PokemonSprite &received, const render::Picture *message) {
	render::Picture out = blackScreen();
	if (screen.phase != kGivenPhase && screen.phase != kReceivedPhase) {
		brighten(out, tradeBrightness(screen.frame));
		return out;
	}
	drawLayer(out, art.stage.screen, art.stage.tiles, art.stage.colors.colors);
	drawCellAt(out, art.objects.cells, kPlatformCell, art.objects.tiles, art.objects.colors, kPlatformX, kPlatformY);
	if (screen.phase == kGivenPhase && screen.frame < kGivenGone) {
		drawSprite(out, given);
	}
	if (screen.phase == kReceivedPhase && screen.frame >= kReceivedShown) {
		drawSprite(out, received);
	}
	if (message != nullptr) {
		pasteOpaque(out, *message, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	brighten(out, tradeBrightness(screen.frame));
	return out;
}

rom::Result<TradeArt> readTradeArt(const fs::Tree &tree) {
	namespace g2d = formats::g2d;
	TradeArt art;
	auto tiles = readMember<g2d::Tiles>(tree, kStageTiles, g2d::readTiles);
	auto screen = tiles ? readMember<g2d::Screen>(tree, kStageScreen, g2d::readScreen) : std::unexpected(tiles.error());
	auto colors = screen ? readMember<g2d::Palettes>(tree, kStageColors, g2d::readPalettes) : std::unexpected(screen.error());
	auto cells = colors ? readMember<g2d::Cells>(tree, kObjectCells, g2d::readCells) : std::unexpected(colors.error());
	auto animations = cells ? readMember<g2d::Animations>(tree, kObjectAnimations, g2d::readAnimations)
							: std::unexpected(cells.error());
	auto objectTiles = animations ? readMember<g2d::Tiles>(tree, kObjectTiles, g2d::readTiles)
								  : std::unexpected(animations.error());
	auto objectColors = objectTiles ? readMember<g2d::Palettes>(tree, kObjectColors, g2d::readPalettes)
									: std::unexpected(objectTiles.error());
	if (!objectColors) {
		return std::unexpected(objectColors.error());
	}
	art.stage = {std::move(*tiles), std::move(*screen), std::move(*colors)};
	art.objects = {std::move(*cells), std::move(*animations), std::move(*objectTiles), std::move(*objectColors)};
	return art;
}

}  // namespace pt::apps
