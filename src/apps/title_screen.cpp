#include "apps/title_screen.h"

#include <algorithm>
#include <array>
#include <utility>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "apps/menu_draw.h"
#include "apps/naming_screen.h"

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

constexpr char kFrames[] = "graphic/pl_winframe.narc";
constexpr std::size_t kFrameTiles = 0, kCursorFrameTiles = 1, kFrameColors = 24, kTextColorsMember = 6;
// Colours the menu sets over the files' (title-screen.md, Main menu): the backdrop, the fill of a row without the
// cursor, and the cursor frame's colour 6 but for its red.
constexpr std::uint16_t kBackdrop = 0x7D8C, kDimFill = 0x6B5A, kCursorGreenBlue = 0x5380;
// A row's frame spans tiles 2-29; its text starts at the window's inside, 8 pixels further.
constexpr unsigned kFrameLeft = 2, kFrameColumns = 28;
// The save's notice: its window's top and rows, in tiles.
constexpr unsigned kNoticeTop = 18, kNoticeRows = 4;
constexpr std::array<std::string_view, 2> kDamagedSaveWords{"A newer save in the file is damaged",
															 "The last good save will be loaded"};
constexpr std::uint16_t kLineBreak = 0xE000;  // text.md, Characters
constexpr std::int64_t kLabelX = 32, kValueRight = 176, kLineStep = 16;

template <class T>
Result<T> frameMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kFrames, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kFrames) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// An entry's letters with its buffer commands filled.
std::vector<std::uint16_t> filled(const formats::Message &message, const std::array<std::vector<std::uint16_t>, 2> &buffers) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			out.insert(out.end(), buffers[t.params[0]].begin(), buffers[t.params[0]].end());
		}
	}
	return out;
}

std::vector<std::uint16_t> digits(std::uint32_t n, std::size_t width) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(0x121 + n % 10));
		n /= 10;
	} while (n != 0);
	while (out.size() < width) {
		out.insert(out.begin(), std::uint16_t{0x121});
	}
	return out;
}

void fillRect(render::Picture &out, std::int64_t x, std::int64_t y, std::int64_t w, std::int64_t h, std::uint16_t color) {
	for (std::int64_t py = y; py < y + h; ++py) {
		for (std::int64_t px = x; px < x + w; ++px) {
			putPixel15(out, px, py, color);
		}
	}
}

// Tile `n` of a frame's nine at (x, y), colour 0 clear.
void frameTile(render::Picture &out, const formats::g2d::Tiles &tiles, std::size_t n, const std::vector<std::uint16_t> &colors,
			   std::int64_t x, std::int64_t y) {
	for (unsigned py = 0; py < 8; ++py) {
		for (unsigned px = 0; px < 8; ++px) {
			const std::uint8_t v = tiles.pixel(n, px, py);
			if (v != 0 && v < colors.size()) {
				putPixel15(out, x + px, y + py, colors[v]);
			}
		}
	}
}

// A row's frame around `rows` rows of tiles, its top at tile row `top`.
void rowFrame(render::Picture &out, const formats::g2d::Tiles &tiles, const std::vector<std::uint16_t> &colors,
			  unsigned top, unsigned rows) {
	for (unsigned ty = 0; ty < rows + 2; ++ty) {
		const std::size_t band = ty == 0 ? 0 : ty == rows + 1 ? 2 : 1;
		for (unsigned tx = 0; tx < kFrameColumns; ++tx) {
			const std::size_t column = tx == 0 ? 0 : tx == kFrameColumns - 1 ? 2 : 1;
			if (band == 1 && column == 1) {
				continue;
			}
			frameTile(out, tiles, band * 3 + column, colors, (kFrameLeft + tx) * 8, std::int64_t{top + ty} * 8);
		}
	}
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

namespace pt::apps {

Result<MainMenuArt> readMainMenuArt(const fs::Tree &tree) {
	auto frame = frameMember<formats::g2d::Tiles>(tree, kFrameTiles, formats::g2d::readTiles);
	auto cursorFrame = frameMember<formats::g2d::Tiles>(tree, kCursorFrameTiles, formats::g2d::readTiles);
	auto colors = frameMember<formats::g2d::Palettes>(tree, kFrameColors, formats::g2d::readPalettes);
	if (!frame || !cursorFrame || !colors) {
		return std::unexpected(!frame ? frame.error() : !cursorFrame ? cursorFrame.error() : colors.error());
	}
	if (frame->count() < 9 || cursorFrame->count() < 9 || colors->colors.size() < 16) {
		return std::unexpected(Error{std::string(kFrames) + ": a frame of fewer than nine tiles, or too few colours"});
	}
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto textFile = tree.member("graphic/pl_font.narc", kTextColorsMember);
	auto text = textFile ? formats::g2d::readPalettes(*textFile) : std::unexpected(Error{textFile.error().message});
	if (!font || !text || text->colors.size() < 16) {
		return std::unexpected(Error{"the main menu's font: " + (!font ? font.error().message : !text ? text.error().message
																					   : std::string("too few colours"))});
	}
	auto bankFile = tree.member("msgdata/pl_msg.narc", kMainMenuBank);
	auto lines = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(Error{bankFile.error().message});
	if (!lines || lines->size() <= kBadgesValue) {
		return std::unexpected(Error{"bank " + std::to_string(kMainMenuBank) + ": " +
									 (lines ? std::string("too few lines") : lines.error().message)});
	}
	auto noticeFile = tree.member("msgdata/pl_msg.narc", kSaveNoticeBank);
	auto notices = noticeFile ? formats::readBank(*noticeFile, font->glyphs.size())
							  : std::unexpected(Error{noticeFile.error().message});
	if (!notices || notices->size() <= kOlderSaveEntry) {
		return std::unexpected(Error{"bank " + std::to_string(kSaveNoticeBank) + ": " +
									 (notices ? std::string("no notice of an older save") : notices.error().message)});
	}
	colors->colors.resize(16);
	text->colors.resize(16);
	return MainMenuArt{std::move(*frame), std::move(*cursorFrame), std::move(colors->colors), std::move(text->colors),
					   std::move(*font), std::move(*lines), std::move((*notices)[kOlderSaveEntry])};
}

NoticeLines saveNoticeLines(const MainMenuArt &art, formats::SaveFallback fallback) {
	NoticeLines lines;
	if (fallback == formats::SaveFallback::Older) {
		lines.emplace_back();
		for (const formats::Token &t : art.olderSave.tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				lines.back().push_back(t.code);
			} else if (t.kind == formats::Token::Kind::Layout && t.code == kLineBreak) {
				lines.emplace_back();
			}
		}
	} else if (fallback == formats::SaveFallback::Damaged) {
		for (const std::string_view words : kDamagedSaveWords) {
			auto &line = lines.emplace_back();
			for (const char c : words) {
				if (const auto code = typedCode(static_cast<unsigned char>(c))) {
					line.push_back(*code);
				}
			}
		}
	}
	return lines;
}

MainMenuChoice stepMainMenu(MainMenu &menu, input::Actions pressed) {
	++menu.frame;
	const std::uint8_t rows = menu.save ? 2 : 1;
	using input::Action;
	if (pressed.test(static_cast<std::size_t>(Action::Confirm))) {
		return menu.save && menu.cursor == 0 ? MainMenuChoice::Continue : MainMenuChoice::NewGame;
	}
	if (pressed.test(static_cast<std::size_t>(Action::Cancel))) {
		return MainMenuChoice::Back;
	}
	if (pressed.test(static_cast<std::size_t>(Action::Up)) && menu.cursor > 0) {
		--menu.cursor;
	} else if (pressed.test(static_cast<std::size_t>(Action::Down)) && menu.cursor + 1 < rows) {
		++menu.cursor;
	}
	return MainMenuChoice::None;
}

std::uint8_t cursorRed(std::uint32_t frame) {
	const std::uint32_t t = frame % 60;
	return static_cast<std::uint8_t>(t < 30 ? 1 + t / 2 * 2 : 31 - (t - 30) / 2 * 2);
}

render::Picture saveNoticePicture(const MainMenuArt &art, const NoticeLines &lines) {
	render::Picture out{{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * 4)};
	fillRect(out, 0, 0, kWidth, kHeight, kBackdrop);
	rowFrame(out, art.frame, art.frameColors, kNoticeTop, kNoticeRows);
	const std::int64_t left = (kFrameLeft + 1) * 8, top = std::int64_t{kNoticeTop + 1} * 8;
	fillRect(out, left, top, (kFrameColumns - 2) * 8, kNoticeRows * 8, art.textColors[15]);
	std::int64_t y = top;
	for (const auto &line : lines) {
		writeLetters(out, art.font, line, left, y, art.textColors[1], art.textColors[2]);
		y += kLineStep;
	}
	return out;
}

render::Picture mainMenuPicture(const MainMenuArt &art, const MainMenu &menu) {
	render::Picture out{{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * 4)};
	fillRect(out, 0, 0, kWidth, kHeight, kBackdrop);
	unsigned top = 0;
	const auto row = [&](std::uint8_t index, unsigned rows, std::uint16_t title) {
		const bool chosen = menu.cursor == index;
		std::vector<std::uint16_t> colors = art.frameColors;
		if (chosen) {
			colors[6] = static_cast<std::uint16_t>(kCursorGreenBlue | cursorRed(menu.frame));
		} else {
			colors[1] = kDimFill;
		}
		rowFrame(out, chosen ? art.cursorFrame : art.frame, colors, top, rows);
		const std::int64_t left = (kFrameLeft + 1) * 8, inside = std::int64_t{top + 1} * 8;
		fillRect(out, left, inside, (kFrameColumns - 2) * 8, rows * 8, chosen ? art.textColors[15] : kDimFill);
		writeLetters(out, art.font, characters(art.lines[title]), left, inside, art.textColors[1], art.textColors[2]);
		const unsigned used = top + 1;
		top += rows + 2;
		return std::pair{left, std::int64_t{used} * 8};
	};
	std::uint8_t index = 0;
	if (menu.save) {
		const auto [left, inside] = row(index++, 10, kContinueLine);
		const std::size_t ink = menu.save->girl ? 3 : 7;
		std::int64_t y = inside + kLineStep;
		const auto line = [&](std::uint16_t label, std::uint16_t value, const std::array<std::vector<std::uint16_t>, 2> &buffers) {
			writeLetters(out, art.font, characters(art.lines[label]), left + kLabelX, y, art.textColors[ink], art.textColors[ink + 1]);
			const auto codes = filled(art.lines[value], buffers);
			writeLetters(out, art.font, codes, left + kValueRight - lettersWidth(art.font, codes), y, art.textColors[ink],
						 art.textColors[ink + 1]);
			y += kLineStep;
		};
		line(kPlayerLabel, kNameValue, {menu.save->player, {}});
		line(kTimeLabel, kTimeValue, {digits(menu.save->hours, 1), digits(menu.save->minutes, 2)});
		line(kBadgesLabel, kBadgesValue, {digits(menu.save->badges, 1), {}});
	}
	row(index, 2, kNewGameLine);
	return out;
}

MainMenuChoice stepTitleFlow(TitleFlow &flow, input::Actions pressed) {
	++flow.frames;
	flow.cue = {};
	if (!flow.inMenu) {
		++flow.titleFrame;
		if (!pressed.test(static_cast<std::size_t>(input::Action::Confirm))) {
			flow.cue.music = kTitleMusic;
			return MainMenuChoice::None;
		}
		flow.cue.fadeOut = kTitleMusicFade;
		flow.cue.cries = {kTitleSpecies};
		if (!flow.menu.save) {
			return MainMenuChoice::NewGame;
		}
		flow.inMenu = true;
		flow.menu.cursor = 0;
		flow.menu.frame = 0;
		return MainMenuChoice::None;
	}
	if (!flow.notice.empty()) {
		if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)) {
			flow.notice.clear();
		}
		return MainMenuChoice::None;
	}
	const std::uint8_t row = flow.menu.cursor;
	const MainMenuChoice choice = stepMainMenu(flow.menu, pressed);
	if (choice != MainMenuChoice::None || flow.menu.cursor != row) {
		flow.cue.sounds = {kMainMenuSound};
	}
	if (choice == MainMenuChoice::Back) {
		flow.inMenu = false;
		flow.titleFrame = 0;
		return MainMenuChoice::None;
	}
	return choice;
}

render::Picture titleFlowPicture(const TitleArt &title, const MainMenuArt &menu, const TitleFlow &flow) {
	if (!flow.inMenu) {
		return titlePicture(title, flow.titleFrame);
	}
	return flow.notice.empty() ? mainMenuPicture(menu, flow.menu) : saveNoticePicture(menu, flow.notice);
}

}  // namespace pt::apps
