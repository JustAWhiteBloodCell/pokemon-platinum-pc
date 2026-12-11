#include "apps/phrase_screen.h"

#include <algorithm>
#include <string>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// graphic/pmsi.narc's members (field-menus.md, The phrase screen).
constexpr const char *kArchive = "graphic/pmsi.narc";
constexpr std::size_t kFrameScreen = 0, kFrameTiles = 1, kListScreen = 2, kListTiles = 3, kBackdropScreen = 4,
					  kBackdropTiles = 5, kColors = 6, kModeScreen = 11, kGroupModeChosen = 15, kAbcModeNot = 16,
					  kModeTiles = 20, kModeColors = 21;
// The message banks: the groups' names, the plates' words and the screen's lines.
constexpr std::uint16_t kGroupBank = 436, kLineBank = 437, kPlateBank = 438;
constexpr std::size_t kLocked = 12, kChoose = 0, kConfirm = 0, kCancel = 1;
constexpr std::uint32_t kWidth = 256, kHeight = 192;
constexpr std::int64_t kTile = kTileSize;

// The bottom screen's buttons, in tiles.
constexpr std::array<std::array<std::int64_t, 2>, 2> kButtonAt{{{3, 3}, {3, 14}}};

// A window of text: its place and size in pixels, its palette row and the colours in it.
struct Window {
	std::int64_t x, y, w, h;
	std::size_t row;
	std::uint8_t fill, ink, shadow;
};
// The groups' windows: 3 columns 80 pixels apart, 4 rows 24 apart, on the list's layer.
// BG1 stands 4 pixels right of and 2 above its screen's place (read off the game's screen).
constexpr std::int64_t kListRight = 4, kListUp = 2;
constexpr Window kGroupWindow{8, 72, 72, 16, 11, 15, 1, 2};
constexpr std::int64_t kGroupColumnStep = 80, kGroupRowStep = 24, kGroupColumns = 3;
// A locked group's ??? (field-menus.md, The phrase screen).
constexpr std::uint8_t kLockedInk = 3, kLockedShadow = 4;
constexpr std::array<Window, 2> kPlateWindows{{{24, 48, 80, 16, 13, 14, 1, 2}, {152, 48, 80, 16, 13, 14, 1, 2}}};
constexpr Window kMessageWindow{16, 168, 216, 16, 11, 9, 1, 2};
constexpr Window kPhraseWindow{24, 8, 216, 32, 0, 13, 1, 2};
// The text's top in its window.
constexpr std::int64_t kGroupTextY = 0, kPlateTextY = 0, kMessageTextY = 0;
// BG1, the list, shows only inside window 0, x 0 to 254 and y 0 to 159 (WIN0H 0xFF, WIN0V 0xA0, WINOUT 0x3D), and is
// darkened there by 10 sixteenths (BLDCNT 0xC2, BLDY 10) while the phrase has the cursor.
constexpr std::int64_t kWindowRight = 255, kWindowBottom = 160;
constexpr unsigned kDarken = 10, kSixteenths = 16;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, const formats::Font &font,
										   std::size_t least) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto lines = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(Error{file.error().message});
	if (lines && lines->size() < least) {
		return std::unexpected(Error{"bank " + std::to_string(n) + " is short"});
	}
	if (!lines) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": " + lines.error().message});
	}
	return lines;
}

render::Picture clear() {
	return {{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * render::kRgbaBytes, 0)};
}

std::uint16_t colorAt(const std::vector<std::uint16_t> &colors, std::size_t row, std::uint8_t index) {
	const std::size_t at = row * kRowColors + index;
	return at < colors.size() ? colors[at] : 0;
}

// The window filled, and `text` in it from `x` (centred when x is negative) and `ty` down.
void writeWindow(render::Picture &out, const PhraseArt &art, const Window &w, const formats::Message &text,
				 std::int64_t x, std::int64_t ty, std::uint8_t ink, std::uint8_t shadow) {
	const std::uint16_t fill = colorAt(art.colors, w.row, w.fill);
	for (std::int64_t y = w.y; y < w.y + w.h; ++y) {
		for (std::int64_t px = w.x; px < w.x + w.w; ++px) {
			putPixel15(out, px, y, fill);
		}
	}
	const std::vector<std::uint16_t> codes = characters(text);
	const std::int64_t left = x >= 0 ? x : (w.w - lettersWidth(art.font, codes)) / 2;
	writeLetters(out, art.font, codes, w.x + left, w.y + ty, colorAt(art.colors, w.row, ink),
				 colorAt(art.colors, w.row, shadow));
}

// `over`'s drawn pixels onto `out`.
void place(render::Picture &out, const render::Picture &over) {
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		if (over.rgba[i + render::kAlpha] != 0) {
			std::copy_n(&over.rgba[i], render::kRgbaBytes, &out.rgba[i]);
		}
	}
}

// The screen's view of a layer as wide as `p` scrolled `right` pixels right and `up` up, wrapping across its width.
render::Picture shifted(const render::Picture &p, std::int64_t right, std::int64_t up) {
	render::Picture out = clear();
	const auto wide = static_cast<std::int64_t>(p.extent.width);
	for (std::int64_t y = 0; y + up < static_cast<std::int64_t>(p.extent.height) && y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			const auto from = static_cast<std::size_t>((y + up) * wide + (x - right + wide) % wide) * render::kRgbaBytes;
			const auto to = static_cast<std::size_t>(y * kWidth + x) * render::kRgbaBytes;
			std::copy_n(&p.rgba[from], render::kRgbaBytes, &out.rgba[to]);
		}
	}
	return out;
}

// Nothing of `p` left at or right of x `right`, or at or below y `bottom`.
void inside(render::Picture &p, std::int64_t right, std::int64_t bottom) {
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			if (x >= right || y >= bottom) {
				p.rgba[static_cast<std::size_t>(y * kWidth + x) * render::kRgbaBytes + render::kAlpha] = 0;
			}
		}
	}
}

// Each colour of the rows above `rows` darkened as the DS's brightness decrease does it, at 5 bits a channel.
void darken(render::Picture &p, std::int64_t rows, unsigned evy) {
	for (std::size_t i = 0; i < std::size_t{kWidth} * static_cast<std::size_t>(rows) * render::kRgbaBytes;
		 i += render::kRgbaBytes) {
		for (std::size_t k = 0; k < render::kColorChannels; ++k) {
			const unsigned five = p.rgba[i + k] >> 3;
			const unsigned dark = five - (five * evy) / kSixteenths;
			p.rgba[i + k] = static_cast<std::uint8_t>(dark << 3 | dark >> 2);
		}
	}
}

}  // namespace

Result<PhraseArt> readPhraseArt(const fs::Tree &tree) {
	PhraseArt art;
	const std::array<std::pair<formats::g2d::Screen *, std::size_t>, 6> screens{
		{{&art.frame, kFrameScreen},
		 {&art.list, kListScreen},
		 {&art.backdrop, kBackdropScreen},
		 {&art.modes, kModeScreen},
		 {&art.buttons[0], kGroupModeChosen},
		 {&art.buttons[1], kAbcModeNot}}};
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
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the phrase screen's font: " + font.error().message});
	}
	art.font = std::move(*font);
	auto groups = bank(tree, kGroupBank, art.font, kLocked + 1);
	auto plates = groups ? bank(tree, kPlateBank, art.font, kCancel + 1) : std::unexpected(groups.error());
	auto lines = plates ? bank(tree, kLineBank, art.font, kChoose + 1) : std::unexpected(plates.error());
	if (!lines) {
		return std::unexpected(lines.error());
	}
	art.groups = std::move(*groups);
	art.plates = std::move(*plates);
	art.lines = std::move(*lines);
	return art;
}

render::Picture phraseTop(const PhraseArt &art, const PhraseView &view) {
	render::Picture out = clear();
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			putPixel15(out, x, y, art.colors[0]);  // the backdrop colour
		}
	}
	render::Picture backdrop = clear(), frame = clear();
	render::Picture list{{art.list.width, art.list.height},
						 std::vector<std::uint8_t>(std::size_t{art.list.width} * art.list.height * render::kRgbaBytes, 0)};
	drawLayer(backdrop, art.backdrop, art.backdropTiles, art.colors);
	for (std::size_t i = 0; i < kPlateWindows.size(); ++i) {
		const Window &w = kPlateWindows[i];
		writeWindow(backdrop, art, w, art.plates[i == 0 ? kConfirm : kCancel], -1, kPlateTextY, w.ink, w.shadow);
	}
	drawLayer(list, art.list, art.listTiles, art.colors);
	for (std::size_t g = 0; g < kPhraseGroups; ++g) {
		Window w = kGroupWindow;
		w.x += kGroupColumnStep * static_cast<std::int64_t>(g % kGroupColumns);
		w.y += kGroupRowStep * static_cast<std::int64_t>(g / kGroupColumns);
		const bool open = view.groups[g];
		writeWindow(list, art, w, art.groups[open ? g : kLocked], -1, kGroupTextY, open ? w.ink : kLockedInk,
					open ? w.shadow : kLockedShadow);
	}
	list = shifted(list, kListRight, kListUp);
	darken(list, kWindowBottom, kDarken);
	inside(list, kWindowRight, kWindowBottom);
	drawLayer(frame, art.frame, art.frameTiles, art.colors);
	writeWindow(frame, art, kMessageWindow, art.lines[kChoose], 0, kMessageTextY, kMessageWindow.ink,
				kMessageWindow.shadow);
	const formats::Message none;
	writeWindow(frame, art, kPhraseWindow, none, 0, 0, kPhraseWindow.ink, kPhraseWindow.shadow);
	place(out, backdrop);
	place(out, list);
	place(out, frame);
	return out;
}

render::Picture phraseBottom(const PhraseArt &art) {
	render::Picture out = clear();
	for (std::int64_t y = 0; y < kHeight; ++y) {
		for (std::int64_t x = 0; x < kWidth; ++x) {
			putPixel15(out, x, y, art.modeColors[0]);
		}
	}
	formats::g2d::Screen modes = art.modes;
	for (std::size_t b = 0; b < art.buttons.size(); ++b) {
		const formats::g2d::Screen &button = art.buttons[b];
		for (unsigned y = 0; y < button.height / kTileSize; ++y) {
			for (unsigned x = 0; x < button.width / kTileSize; ++x) {
				const auto tx = static_cast<unsigned>(kButtonAt[b][0]) + x, ty = static_cast<unsigned>(kButtonAt[b][1]) + y;
				if (tx < modes.width / kTileSize && ty < modes.height / kTileSize) {
					modes.entries[static_cast<std::size_t>(&modes.at(tx, ty) - modes.entries.data())] = button.at(x, y);
				}
			}
		}
	}
	drawLayer(out, modes, art.modeTiles, art.modeColors);
	return out;
}

}  // namespace pt::apps
