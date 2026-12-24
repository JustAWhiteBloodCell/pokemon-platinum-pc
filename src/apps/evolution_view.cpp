#include "apps/evolution_view.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;

// The backdrop's members (evolution.md, The scene).
constexpr const char *kBackArchive = "demo/egg/data/egg_data.narc";
constexpr std::size_t kBackTiles = 0, kBackScreen = 1, kBackColors = 8;
// The middle of both Pokémon, the rows the bars close over, and where the questions' windows end on the right, over
// the message box.
constexpr std::int32_t kMiddleX = 128, kMiddleY = 80;
constexpr std::uint32_t kBarredRows = 160;
constexpr std::int32_t kWindowRight = 248, kWindowBottom = 144;
constexpr std::uint32_t kAnswerColumns = 7;
constexpr std::uint8_t kLevels = 16;  // of white and of black

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kBackArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(Error{std::string(kBackArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// Each colour of `row`s [from, to) toward `target` (a 5-bit channel) by `level` 16ths.
void shade(render::Picture &picture, std::uint32_t from, std::uint32_t to, unsigned target, std::uint8_t level) {
	const std::size_t rowBytes = std::size_t{picture.extent.width} * render::kRgbaBytes;
	for (std::size_t i = from * rowBytes; level > 0 && i < to * rowBytes; i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(picture.rgba[i + c]);
			picture.rgba[i + c] = widen5((v * (kLevels - level) + target * level) / kLevels);
		}
	}
}

// `sprite` with its middle at the scene's, `size` 256ths of its own size, `white` 16ths white.
void pasteSized(render::Picture &out, const assets::PokemonSprite *sprite, std::uint16_t size, std::uint8_t white) {
	if (sprite == nullptr || size == 0) {
		return;
	}
	render::Picture in{{sprite->picture.width, sprite->picture.height}, sprite->picture.rgba};
	shade(in, 0, in.extent.height, kChannelMask, white);
	const std::uint32_t width = in.extent.width * size / kFullSize, height = in.extent.height * size / kFullSize;
	render::Picture sized{{width, height}, std::vector<std::uint8_t>(std::size_t{width} * height * render::kRgbaBytes)};
	for (std::uint32_t y = 0; y < height; ++y) {
		for (std::uint32_t x = 0; x < width; ++x) {
			const std::size_t from = std::size_t{y * kFullSize / size} * in.extent.width + x * kFullSize / size;
			std::copy_n(&in.rgba[from * render::kRgbaBytes], render::kRgbaBytes,
						&sized.rgba[(std::size_t{y} * width + x) * render::kRgbaBytes]);
		}
	}
	pasteOpaque(out, sized, kMiddleX - static_cast<std::int32_t>(width / 2), kMiddleY - static_cast<std::int32_t>(height / 2));
}

void pasteWindow(render::Picture &out, const render::Picture &window) {
	pasteOpaque(out, window, kWindowRight - static_cast<std::int32_t>(window.extent.width),
				kWindowBottom - static_cast<std::int32_t>(window.extent.height));
}

}  // namespace

Result<EvolutionArt> readEvolutionArt(const fs::Tree &tree) {
	auto tiles = member<g2d::Tiles>(tree, kBackTiles, g2d::readTiles);
	auto screen = member<g2d::Screen>(tree, kBackScreen, g2d::readScreen);
	auto colors = member<g2d::Palettes>(tree, kBackColors, g2d::readPalettes);
	auto fontFile = tree.member(kFontArchive, kMessageFont);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto menu = readMenuArt(tree);
	if (!tiles || !screen || !colors || !font || !menu) {
		return std::unexpected(!tiles	 ? tiles.error()
							   : !screen ? screen.error()
							   : !colors ? colors.error()
							   : !font	 ? font.error()
										 : menu.error());
	}
	auto wordsFile = tree.member(kBankArchive, kYesNoBank);
	auto words = wordsFile ? formats::readBank(*wordsFile, font->glyphs.size()) : std::unexpected(wordsFile.error());
	if (!words || words->size() <= kNoEntry) {
		return std::unexpected(!words ? words.error() : Error{"bank 361 has no YES and NO"});
	}
	return EvolutionArt{std::move(*tiles),
						std::move(*screen),
						std::move(*colors),
						std::move(*font),
						std::move(*menu),
						characters((*words)[kYesEntry]),
						characters((*words)[kNoEntry])};
}

render::Picture evolutionPicture(const EvolutionLook &look, const EvolutionScreen &screen) {
	const EvolutionArt &art = *look.art;
	const EvolutionShot shot = screen.shot();
	render::Picture out = blackScreen();
	drawLayer(out, art.backScreen, art.backTiles, art.backColors.colors);
	shade(out, 0, kScreenHeight, kChannelMask, shot.backWhite);
	pasteSized(out, look.from, shot.oldSize, shot.white);
	pasteSized(out, look.to, shot.newSize, shot.white);
	shade(out, 0, shot.bars, 0, kLevels);
	shade(out, kBarredRows - shot.bars, kScreenHeight, 0, kLevels);
	pasteOpaque(out,
				messagePicture(screen.text(), screen.box().page, art.font, *look.box, screen.box().buffers, {},
							   screen.box().letters, screen.box().scroll),
				kMessageBoxAt[0], kMessageBoxAt[1]);
	if (screen.answer()) {
		pasteWindow(out, yesNoPicture(art.menu, art.font, art.yes, art.no, *screen.answer(), kAnswerColumns));
	}
	if (screen.row() && screen.move()) {
		std::vector<std::vector<std::uint16_t>> rows(screen.move()->known.begin(), screen.move()->known.end());
		rows.push_back(screen.move()->name);
		pasteWindow(out, scriptMenuPicture(art.menu, art.font, rows, {.cursor = *screen.row()}));
	}
	shade(out, 0, kScreenHeight, 0, shot.black);
	return out;
}

}  // namespace pt::apps
