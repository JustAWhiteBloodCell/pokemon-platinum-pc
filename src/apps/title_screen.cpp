#include "apps/title_screen.h"

#include <algorithm>
#include <optional>
#include <span>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr char kArchive[] = "demo/title/titledemo.narc";
constexpr std::size_t kBandTiles = 23, kBandColors = 7, kBandScreen = 24, kGradientScreen = 25;
constexpr std::size_t kLogoTiles = 12, kLogoColors = 11, kLogoScreen = 22;
constexpr std::uint16_t kInk = 0x0015;
// The text window PRESS START is centred in: x and width, and the y of its letters (title-screen.md, Layers).
constexpr std::int64_t kTextLeft = 16, kTextWidth = 224, kTextTop = 152, kLetterGap = 1;
// The blend of the gradient over the bands, in sixteenths of each.
constexpr unsigned kGradientShare = 10, kBandShare = 10;
constexpr unsigned kWidth = 256, kHeight = 192;

template <class T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// A layer's colour at (x, y), none where it is clear. 8-bit tiles index `colors` whole, 4-bit ones by row.
std::optional<std::uint16_t> colorAt(const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
									 const std::vector<std::uint16_t> &colors, unsigned x, unsigned y) {
	if (x >= screen.width || y >= screen.height) {
		return std::nullopt;
	}
	const formats::g2d::ScreenEntry &e = screen.at(x / 8, y / 8);
	if (e.tile >= tiles.count()) {
		return std::nullopt;
	}
	const unsigned px = e.flipX ? 7 - x % 8 : x % 8, py = e.flipY ? 7 - y % 8 : y % 8;
	const std::uint8_t v = tiles.pixel(e.tile, px, py);
	const std::size_t c = tiles.bits == 8 ? v : std::size_t{e.palette} * 16 + v;
	if (v == 0 || c >= colors.size()) {
		return std::nullopt;
	}
	return colors[c];
}

std::uint16_t blend(std::uint16_t top, std::uint16_t under) {
	std::uint16_t out = 0;
	for (unsigned shift = 0; shift < 15; shift += 5) {
		const unsigned a = (top >> shift) & 31, b = (under >> shift) & 31;
		out = static_cast<std::uint16_t>(out | std::min(31u, (a * kGradientShare + b * kBandShare) / 16) << shift);
	}
	return out;
}

}  // namespace

Result<TitleArt> readTitleArt(const fs::Tree &tree) {
	auto bandTiles = member<formats::g2d::Tiles>(tree, kBandTiles, formats::g2d::readTiles);
	auto logoTiles = member<formats::g2d::Tiles>(tree, kLogoTiles, formats::g2d::readTiles);
	auto bands = member<formats::g2d::Screen>(tree, kBandScreen, formats::g2d::readScreen);
	auto gradient = member<formats::g2d::Screen>(tree, kGradientScreen, formats::g2d::readScreen);
	auto logo = member<formats::g2d::Screen>(tree, kLogoScreen, formats::g2d::readScreen);
	auto colors = member<formats::g2d::Palettes>(tree, kBandColors, formats::g2d::readPalettes);
	auto logoColors = member<formats::g2d::Palettes>(tree, kLogoColors, formats::g2d::readPalettes);
	if (!bandTiles || !logoTiles || !bands || !gradient || !logo || !colors || !logoColors) {
		return std::unexpected(!bandTiles ? bandTiles.error() : !logoTiles ? logoTiles.error() : !bands ? bands.error()
							   : !gradient ? gradient.error() : !logo ? logo.error() : !colors ? colors.error()
							   : logoColors.error());
	}
	if (colors->colors.empty() || logoTiles->bits != 8) {
		return std::unexpected(Error{std::string(kArchive) + ": no colours in member 7, or member 12 not 8-bit tiles"});
	}
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the title's font: " + font.error().message});
	}
	auto bankFile = tree.member("msgdata/pl_msg.narc", kTitleBank);
	auto bank = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(Error{bankFile.error().message});
	if (!bank || bank->size() <= kPressStart) {
		return std::unexpected(Error{"bank " + std::to_string(kTitleBank) + ": " + (bank ? std::string("no PRESS START") : bank.error().message)});
	}
	return TitleArt{std::move(*bandTiles), std::move(*logoTiles), std::move(*bands), std::move(*gradient), std::move(*logo),
					std::move(colors->colors), std::move(logoColors->colors), std::move(*font),
					characters((*bank)[kPressStart])};
}

bool pressStartShown(std::uint32_t frame) {
	return frame >= kTitleFirstShown && (frame - kTitleFirstShown) % (2 * kTitleBlink) < kTitleBlink;
}

render::Picture titlePicture(const TitleArt &art, std::uint32_t frame) {
	render::Picture out{{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * 4)};
	const std::uint16_t backdrop = art.colors.front();
	for (unsigned y = 0; y < kHeight; ++y) {
		for (unsigned x = 0; x < kWidth; ++x) {
			// Front to back: the logo, the gradient (blended over the bands only), the bands, the backdrop.
			const auto band = colorAt(art.bands, art.bandTiles, art.colors, x, y);
			const auto shade = colorAt(art.gradient, art.bandTiles, art.colors, x, y);
			std::uint16_t c = band.value_or(backdrop);
			if (shade) {
				c = band ? blend(*shade, *band) : *shade;
			}
			if (const auto mark = colorAt(art.logo, art.logoTiles, art.logoColors, x, y)) {
				c = *mark;
			}
			putPixel15(out, x, y, c);
		}
	}
	if (pressStartShown(frame)) {
		const auto count = static_cast<std::int64_t>(art.pressStart.size());
		const std::int64_t width = lettersWidth(art.font, art.pressStart) + kLetterGap * std::max<std::int64_t>(count - 1, 0);
		std::int64_t x = kTextLeft + (kTextWidth - width) / 2;
		for (const std::uint16_t code : art.pressStart) {
			x = writeLetters(out, art.font, std::span(&code, 1), x, kTextTop, kInk, kInk) + kLetterGap;
		}
	}
	return out;
}

}  // namespace pt::apps
