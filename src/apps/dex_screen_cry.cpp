#include "apps/dex_screen.h"

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"

namespace pt::apps {

using namespace dex_parts;

namespace {

constexpr std::size_t kCryBack = 70;
constexpr std::uint16_t kCryTitleWord = 104;
// Layer 1's line across the band at rest: its row, in the page's colours row kLineRow, colour kLineColor.
constexpr std::int64_t kLineY = 151;
constexpr std::size_t kLineRow = 9, kLineColor = 6;

}  // namespace

Result<DexCryArt> readDexCryArt(const fs::Tree &tree) {
	auto back = member<formats::g2d::Screen>(tree, kCryBack, formats::g2d::readScreen);
	if (!back) {
		return std::unexpected(back.error());
	}
	return DexCryArt{std::move(*back)};
}

render::Picture dexCryPicture(const DexArt &art, const DexEntryArt &page, const DexCryArt &cry,
							  const formats::Image *picture) {
	render::Picture out = filled(page.colors[0]);
	drawPart(out, cry.back, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	if (picture != nullptr) {
		pasteOpaque(out, picture->rgba, picture->width, picture->height, kDexCryPictureX, kDexCryPictureY);
	}
	drawPart(out, page.bars, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	const std::size_t line = kLineRow * kRowColors + kLineColor;
	if (line < page.colors.size()) {
		for (std::int64_t x = 0; x < std::int64_t{kScreenWidth}; ++x) {
			putPixel15(out, x, kLineY, page.colors[line]);
		}
	}
	writeOutlined(out, art.rowFont, characters(art.words[kCryTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * kRowColors, kRowColors));
	return out;
}

}  // namespace pt::apps
